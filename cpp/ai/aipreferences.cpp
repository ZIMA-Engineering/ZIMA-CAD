#include "aipreferences.h"
#include <QSettings>
#include <QObject>
namespace {
QString config;
QString deviceKey(const char* setting) {
#ifdef Q_OS_WIN
    return QStringLiteral("AI/Windows/") + QLatin1String(setting);
#else
    return QStringLiteral("AI/Linux/") + QLatin1String(setting);
#endif
}
const char* executableKey() {
#ifdef Q_OS_WIN
    return "AI/CodexExecutableWindows";
#else
    return "AI/CodexExecutableLinux";
#endif
}
}
QString CadAi::accessKey(Access access) {
    switch (access) {
    case Access::ReadOnly: return QStringLiteral("read-only");
    case Access::WorkingDirectory: return QStringLiteral("working-directory");
    default: return QStringLiteral("review");
    }
}
QString CadAi::accessLabel(Access access) {
    switch (access) {
    case Access::ReadOnly: return QObject::tr("Read only");
    case Access::WorkingDirectory: return QObject::tr("Write without confirmation");
    default: return QObject::tr("Confirm each change");
    }
}
void CadAi::configurePreferences(const QString& path) { config = path; }
QString CadAi::preferencesPath() { return config; }
CadAi::Preferences CadAi::preferences(const QString& path) {
    if (path.isEmpty() && config.isEmpty()) return {};
    QSettings settings(path.isEmpty() ? config : path, QSettings::IniFormat);
    const auto key = settings.value("AI/Access").toString();
    const auto access = key == accessKey(Access::WorkingDirectory) ? Access::WorkingDirectory
        : key == accessKey(Access::ReadOnly) ? Access::ReadOnly : Access::Review;
    return {settings.value(executableKey()).toString(), settings.value("AI/Model").toString(),
        settings.value(deviceKey("Microphone")).toString(),
        settings.value(deviceKey("SpeechExecutable")).toString(),
        settings.value(deviceKey("SpeechModel")).toString(),
        settings.value("AI/ShowPointer", true).toBool(), access};
}
bool CadAi::savePreferences(const Preferences& value, const QString& path, QString* error) {
    if (path.isEmpty()) { if (error) *error = QObject::tr("AI preferences are unavailable."); return false; }
    const auto old = preferences(path);
    if (old == value) return true;
    QSettings settings(path, QSettings::IniFormat);
    settings.setAtomicSyncRequired(true);
    settings.setValue(executableKey(), value.executable);
    settings.setValue("AI/Model", value.model);
    settings.setValue(deviceKey("Microphone"), value.microphone);
    settings.setValue(deviceKey("SpeechExecutable"), value.speechExecutable);
    settings.setValue(deviceKey("SpeechModel"), value.speechModel);
    settings.setValue("AI/ShowPointer", value.showPointer);
    settings.setValue("AI/Access", accessKey(value.access));
    settings.sync();
    if (settings.status() == QSettings::NoError) return true;
    if (error) *error = QObject::tr("Could not save AI preferences.");
    return false;
}
