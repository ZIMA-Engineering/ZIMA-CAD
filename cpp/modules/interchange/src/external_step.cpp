#include <zima/interchange/external_step.hpp>
#include "blender_script.hpp"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>

namespace zima::interchange::blender {
bool sceneToStep(const QString&, const QString&);
}
namespace zima::interchange::external_step {
QString executable(const QString& suffix) {
    const auto product = application(suffix);
    if (product.isEmpty())
        return {};
    const bool mc = product == "MitCad";
    const bool blend = product == "Blender";
    const auto overridePath = qEnvironmentVariable(blend ? "ZIMA_BLENDER" : mc ? "ZIMA_MITCAD_CLI" : "ZIMA_SOLIDCRAFT_CLI");
    QStringList candidates;
    if (!overridePath.isEmpty())
        candidates << overridePath;
    else {
#ifdef Q_OS_WIN
        const auto install = qEnvironmentVariable("ProgramFiles");
        const auto local = qEnvironmentVariable("LOCALAPPDATA");
        if (mc && !local.isEmpty())
            candidates << local + "/Programs/Mitcad/bin/mitcad-cli.exe";
        if (blend && !install.isEmpty()) {
            QDir foundation(install + "/Blender Foundation");
            for (const auto& dir : foundation.entryList({"Blender *"}, QDir::Dirs, QDir::Name | QDir::Reversed))
                candidates << foundation.filePath(dir + "/blender.exe");
        } else if (!install.isEmpty())
            candidates << install + (mc ? "/Mitcad/bin/mitcad-cli.exe" : "/SolidCraft/solidcraft-cli.exe");
#else
        const auto name = blend ? QStringLiteral("blender") : mc ? QStringLiteral("mitcad-cli") : QStringLiteral("solidcraft-cli");
        candidates << "/usr/local/bin/" + name << "/usr/bin/" + name;
#endif
    }
    for (const auto& path : candidates) {
        QFileInfo info(path);
        if (info.isAbsolute() && info.isFile() && info.isExecutable())
            return info.canonicalFilePath();
    }
    return {};
}

QString convert(const QString& program, const QString& source, const QTemporaryDir& staging) {
    const QFileInfo original(source);
    const auto product = application(original.suffix());
    const bool mc = product == "MitCad";
    const qint64 inputLimit = (mc ? 32LL : 256LL) * 1024 * 1024;
    constexpr qint64 outputLimit = 512LL * 1024 * 1024;
    if (product.isEmpty() || !QFileInfo(program).isAbsolute() || !staging.isValid() || !original.isFile() ||
        original.size() <= 0 || original.size() > inputLimit)
        return {};
    const bool blend = product == "Blender";
    const QString name = blend ? "input.blend" : mc ? "input.mitcad" : "input.sc";
    QFile input(staging.filePath(name));
    if (!QFile::copy(source, input.fileName()) || !input.open(QIODevice::ReadOnly) ||
        input.size() > inputLimit)
        return {};
    // The SolidCraft CLI can also run JSON scripts. Accept only the binary
    // design container and always supply it as a design, never as a script.
    if (blend) {
        QFile script(staging.filePath("export.py"));
        if (!script.open(QIODevice::NewOnly | QIODevice::WriteOnly) ||
            script.write(blender::script) != sizeof(blender::script) - 1 || !script.flush())
            return {};
    } else if (mc) {
        const auto doc = QJsonDocument::fromJson(input.readAll()).object();
        if (doc["format"].toString() != "mitcad" || !doc["features"].isArray())
            return {};
    } else if (input.read(4) != QByteArrayLiteral("PK\x03\x04"))
        return {};
    input.close();
    const QString result = "exchange.step";
    QFile output(staging.filePath(result));
    if (output.exists())
        return {};
    const auto args = blend ? QStringList{"--background", "--factory-startup", "--disable-autoexec",
                                "--python-exit-code", "1", "--python", staging.filePath("export.py"), "--",
                                "--scene", input.fileName(), staging.filePath("scene.json")}
                         : mc ? QStringList{"export", name, result, "--unit", "mm", "--schema", "ap214"}
                         : QStringList{"run", "--in", name, "--out", result, "--quiet"};
    QProcess process;
    process.setWorkingDirectory(staging.path());
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(program, args);
    if (!process.waitForStarted(10000))
        return {};
    QElapsedTimer timer;
    timer.start();
    while (!process.waitForFinished(200)) {
        if (process.state() == QProcess::NotRunning)
            break;
        if (timer.elapsed() > 120000 || QFileInfo(output).size() > outputLimit) {
            process.kill();
            process.waitForFinished();
            return {};
        }
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        return {};
    if (blend) {
        QFile rig(staging.filePath("scene.glb"));
        if (rig.exists()) {
            const QFileInfo info(rig);
            if (!info.isFile() || info.isSymLink() || info.size() > 128LL*1024*1024 ||
                !rig.open(QIODevice::ReadOnly) || rig.read(4) != QByteArrayLiteral("glTF"))
                return {};
            rig.close();
            const auto target=staging.filePath(original.completeBaseName()+".glb");
            if (QFileInfo(target).canonicalFilePath()==info.canonicalFilePath())return rig.fileName();
            return rig.rename(target)?target:QString{};
        }
        if (!blender::sceneToStep(staging.filePath("scene.json"), output.fileName()))return {};
    }
    const QFileInfo written(output);
    if (written.isSymLink() ||
        !written.isFile() || written.size() > outputLimit || !output.open(QIODevice::ReadOnly) ||
        !output.read(64).trimmed().startsWith("ISO-10303-21;"))
        return {};
    output.close();
    const auto target = staging.filePath(original.completeBaseName() + ".step");
    if (QFileInfo(target).canonicalFilePath() == written.canonicalFilePath())
        return output.fileName();
    return output.rename(target) ? target : QString{};
}
} // namespace zima::interchange::external_step
