#pragma once

#include "application_settings.hpp"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

namespace zima::app {

// Per-user session preferences, independent of project configuration and of
// versioned portable runtimes. They never belong to a native CAD document.
inline QString workspace_preferences_path(const ApplicationSettings& settings) {
    QString root = qEnvironmentVariable("ZIMA_VERIFY_WORKSPACE_STATE_DIRECTORY");
    if (root.isEmpty()) {
        // Automated windows must not replace the user's remembered project.
        const auto arguments = QCoreApplication::arguments();
        for (const auto& argument : arguments)
            if (argument == "--verify-startup" || argument.startsWith("--capture-")) return {};
        root = QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation))
            .filePath("ZIMA-CAD/workspace");
    }
    QString scope = settings.installation_root.isEmpty()
        ? settings.base_config_path : settings.installation_root;
    const QFileInfo info(scope);
    scope = info.canonicalFilePath().isEmpty() ? info.absoluteFilePath() : info.canonicalFilePath();
#ifdef Q_OS_WIN
    scope = scope.toCaseFolded();
#endif
    const auto key = QCryptographicHash::hash(scope.toUtf8(), QCryptographicHash::Sha256).toHex();
    return QDir(root).filePath(QString::fromLatin1(key) + ".ini");
}

inline QString remembered_working_directory(const QString& state_path) {
    if (state_path.isEmpty()) return {};
    QSettings state(state_path, QSettings::IniFormat);
    const QString path = state.value("FileManager/WorkingDirectory").toString();
    if (path.isEmpty() || !QDir::isAbsolutePath(path)) return {};
    const QFileInfo directory(path);
    return directory.isDir() && directory.isReadable() ? directory.absoluteFilePath() : QString{};
}

inline void remember_working_directory(const QString& state_path, const QString& directory) {
    if (state_path.isEmpty() || !QFileInfo(directory).isDir()) return;
    const QString path = QFileInfo(directory).absoluteFilePath();
    QSettings state(state_path, QSettings::IniFormat);
    if (state.value("FileManager/WorkingDirectory").toString() == path) return;
    state.setAtomicSyncRequired(true);
    state.setValue("FileManager/WorkingDirectory", path);
    state.sync();
    if (state.status() != QSettings::NoError)
        qWarning() << "Cannot remember the working directory in" << state_path;
}

} // namespace zima::app
