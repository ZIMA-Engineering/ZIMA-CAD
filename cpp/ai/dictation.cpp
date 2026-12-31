// SPDX-License-Identifier: GPL-3.0-or-later
#include "dictation.h"
#include <QAudioSource>
#include <QAudioDevice>
#include <QMediaDevices>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QThread>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
#include <QtEndian>
#include <algorithm>
#include <cmath>

namespace CadAi {
namespace {
QString localSpeechFile(const QString& name) {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
        .absoluteFilePath("ai/speech/" + name);
}
bool configured(const Preferences& settings) {
    const QFileInfo program(speechExecutable(settings));
#ifdef Q_OS_WIN
    if (program.suffix().compare("exe", Qt::CaseInsensitive) != 0) return false;
#endif
    const QFileInfo model(speechModel(settings));
    return program.isAbsolute() && program.isFile() && program.isExecutable()
        && model.isAbsolute() && model.isFile() && model.isReadable();
}
constexpr int maximumSeconds = 90;
}
QString speechExecutable(const Preferences& settings) {
    if (!settings.speechExecutable.isEmpty()) return settings.speechExecutable;
#ifdef Q_OS_WIN
    return localSpeechFile("whisper-cli.exe");
#else
    return localSpeechFile("whisper-cli");
#endif
}
QString speechModel(const Preferences& settings) {
    return settings.speechModel.isEmpty() ? localSpeechFile("ggml-large-v3-turbo-q5_0.bin") : settings.speechModel;
}

Dictation::Dictation(QObject* parent) : QObject(parent) {
    connect(&poll_, &QTimer::timeout, this, [this] {
        read();
        if (!recording()) return;
        if (elapsed() >= maximumSeconds * 1000) stop();
        else if (elapsed() / 1000 != lastSecond_) {
            lastSecond_ = elapsed() / 1000;
            emit changed();
        }
    });
    timeout_.setSingleShot(true);
    connect(&timeout_, &QTimer::timeout, this, [this] { fail(tr("Transcription timed out.")); });
}
Dictation::~Dictation() {
    releaseMicrophone();
    releaseProcess();
}
void Dictation::releaseMicrophone() {
    poll_.stop();
    input_ = nullptr;
    if (source_) {
        source_->stop();
        delete source_;
        source_ = nullptr;
    }
}
void Dictation::releaseProcess() {
    timeout_.stop();
    if (!process_) return;
    process_->disconnect(this);
    if (process_->state() != QProcess::NotRunning) process_->kill();
    process_->deleteLater();
    process_ = nullptr;
}
void Dictation::cancel() {
    releaseMicrophone();
    releaseProcess();
    samples_.clear();
    emit changed();
}
void Dictation::fail(const QString& reason) {
    cancel();
    emit failed(reason);
}
void Dictation::start(const Preferences& settings, const QString& language) {
    if (busy()) return;
    if (!configured(settings)) {
        fail(tr("Set up whisper-cli and a speech model in AI settings."));
        return;
    }
    auto device = QMediaDevices::defaultAudioInput();
    if (!settings.microphone.isEmpty()) {
        device = {};
        for (const auto& candidate : QMediaDevices::audioInputs())
            if (candidate.id().toBase64() == settings.microphone.toLatin1()) { device = candidate; break; }
    }
    QAudioFormat format;
    format.setChannelCount(1);
    format.setSampleRate(16000);
    format.setSampleFormat(QAudioFormat::Int16);
    if (!device.isNull() && !device.isFormatSupported(format)) format = device.preferredFormat();
    if (device.isNull() || !format.isValid() || format.bytesForDuration(maximumSeconds * 1000000LL) > 64000000) {
        fail(tr("Microphone unavailable. Check AI settings and microphone access."));
        return;
    }
    settings_ = settings;
    language_ = language;
    source_ = new QAudioSource(device, format, this);
    source_->setBufferSize(format.bytesForDuration(500000));
    input_ = source_->start();
    if (!input_) { fail(tr("Microphone unavailable. Check AI settings and microphone access.")); return; }
    lastSecond_ = 0;
    clock_.start();
    poll_.start(80);
    emit changed();
}
void Dictation::read() {
    if (!source_ || source_->error() != QAudio::NoError || source_->state() == QAudio::StoppedState) {
        fail(tr("Microphone unavailable. Check AI settings and microphone access."));
        return;
    }
    const auto limit = source_->format().bytesForDuration(maximumSeconds * 1000000LL);
    samples_ += input_->readAll().left(limit - samples_.size());
}
void Dictation::stop() {
    if (!recording()) return;
    read();
    if (!recording()) return;
    const auto format = source_->format();
    releaseMicrophone();
    transcribe(settings_, language_, format, samples_);
    samples_.clear();
}

// The CLI resamples the WAV stream to its model rate. Mix the selected
// device's native channels at their original rate before encoding PCM16.
QByteArray Dictation::wave(const QAudioFormat& format, const QByteArray& pcm) {
    if (!format.isValid() || !format.bytesPerFrame()) return {};
    const auto frames = pcm.size() / format.bytesPerFrame();
    if (frames < format.sampleRate() / 4 || frames > maximumSeconds * format.sampleRate()) return {};
    QByteArray data(44 + 2 * frames, Qt::Uninitialized);
    data.replace(0, 4, "RIFF");
    data.replace(8, 8, "WAVEfmt ");
    data.replace(36, 4, "data");
    auto* out = data.data();
    qToLittleEndian<quint32>(data.size() - 8, out + 4);
    qToLittleEndian<quint32>(16, out + 16);
    qToLittleEndian<quint16>(1, out + 20);
    qToLittleEndian<quint16>(1, out + 22);
    qToLittleEndian<quint32>(format.sampleRate(), out + 24);
    qToLittleEndian<quint32>(format.sampleRate() * 2, out + 28);
    qToLittleEndian<quint16>(2, out + 32);
    qToLittleEndian<quint16>(16, out + 34);
    qToLittleEndian<quint32>(frames * 2, out + 40);
    const auto* in = pcm.constData();
    int peak = 0;
    for (qsizetype i = 0; i < frames; ++i) {
        double sum = 0;
        for (int c = 0; c < format.channelCount(); ++c, in += format.bytesPerSample())
            sum += format.normalizedSampleValue(in);
        if (!std::isfinite(sum)) return {};
        const int value = qRound(std::clamp(sum / format.channelCount(), -1., 1.) * 32767);
        peak = std::max(peak, std::abs(value));
        qToLittleEndian<qint16>(value, out + 44 + 2 * i);
    }
    return peak < 16 ? QByteArray{} : data;
}
void Dictation::transcribe(const Preferences& settings, const QString& language,
                           const QAudioFormat& format, const QByteArray& pcm) {
    if (busy()) return;
    const auto audio = wave(format, pcm);
    if (audio.isEmpty()) { fail(tr("No audible recording. Try again.")); return; }
    if (!configured(settings)) { fail(tr("Set up whisper-cli and a speech model in AI settings.")); return; }
    process_ = new QProcess(this);
    process_->setStandardErrorFile(QProcess::nullDevice());
#ifdef Q_OS_WIN
    process_->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
        args->flags |= CREATE_NO_WINDOW;
    });
#endif
    process_->setWorkingDirectory(QFileInfo(speechExecutable(settings)).absolutePath());
    connect(process_, &QProcess::errorOccurred, this, [this] {
        fail(tr("Local transcription failed. Check the program and model in AI settings."));
    });
    connect(process_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (code || status != QProcess::NormalExit) {
            fail(tr("Local transcription failed. Check the program and model in AI settings."));
            return;
        }
        const auto text = QString::fromUtf8(process_->readAllStandardOutput()).simplified();
        releaseProcess();
        emit changed();
        if (text.isEmpty()) emit failed(tr("No speech recognized."));
        else emit draft(text);
    });
    // Pipe the recording directly into whisper.cpp. No shell, temporary
    // audio files, or credentials from the AI provider are needed.
    const auto locale = QStringList{"cs","en","de","fr","ru","pl","it","es","pt","zh","ja","ar","fa","he","tr","hi"}.contains(language) ? language : QStringLiteral("auto");
    timeout_.start(180000);
    const auto threads = QString::number(std::clamp(QThread::idealThreadCount()/2, 1, 12));
    process_->start(speechExecutable(settings), {"-m", speechModel(settings), "-l", locale,
        "-t", threads, "-np", "-nt", "-otxt", "-of", "-", "-f", "-"});
    if (process_) {
        process_->write(audio);
        if (process_) process_->closeWriteChannel();
    }
    emit changed();
}
}
