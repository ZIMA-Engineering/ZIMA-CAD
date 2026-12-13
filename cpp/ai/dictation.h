// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "aipreferences.h"
#include <QAudioFormat>
#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
class QAudioSource;
class QIODevice;
class QProcess;

namespace CadAi {
QString speechExecutable(const Preferences&);
QString speechModel(const Preferences&);

// Only the recognized draft crosses into the console. Audio stays in memory.
class Dictation final : public QObject {
    Q_OBJECT
public:
    explicit Dictation(QObject* parent = nullptr);
    ~Dictation() override;
    bool recording() const { return source_ != nullptr; }
    bool busy() const { return recording() || process_; }
    qint64 elapsed() const { return recording() ? clock_.elapsed() : 0; }
    void start(const Preferences&, const QString& language);
    void stop();
    void cancel();
    void transcribe(const Preferences&, const QString& language, const QAudioFormat&, const QByteArray& pcm);
    static QByteArray wave(const QAudioFormat&, const QByteArray& pcm);
signals:
    void changed();
    void draft(const QString&);
    void failed(const QString&);
private:
    void read();
    void releaseMicrophone();
    void releaseProcess();
    void fail(const QString&);
    QTimer poll_, timeout_;
    QElapsedTimer clock_;
    qint64 lastSecond_{};
    QAudioSource* source_{};
    QIODevice* input_{};
    QProcess* process_{};
    QByteArray samples_;
    Preferences settings_;
    QString language_;
};
}
