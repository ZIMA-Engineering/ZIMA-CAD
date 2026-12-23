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
QString CadAi::providerName(const QString& id) {
    if(id=="codex")return QStringLiteral("Codex");
    if(id=="ollama")return QStringLiteral("Ollama");
    if(id=="claude")return QStringLiteral("Claude");
    if(id=="gemini")return QStringLiteral("Gemini");
    if(id=="compatible")return QObject::tr("OpenAI-compatible server");
    return {};
}
QUrl CadAi::chatEndpoint(const Preferences& value) {
    if(value.provider=="ollama")return QUrl("http://127.0.0.1:11434/v1/chat/completions");
    if(value.provider=="claude")return QUrl("https://api.anthropic.com/v1/messages");
    if(value.provider=="gemini")return QUrl("https://generativelanguage.googleapis.com/v1beta/openai/chat/completions");
    if(value.provider!="compatible")return {};
    QUrl url(value.baseUrl.trimmed(),QUrl::StrictMode);
    const auto host=url.host();
    const bool local=host=="localhost"||host=="127.0.0.1"||host=="::1";
    if(!url.isValid()||host.isEmpty()||!url.userInfo().isEmpty()||url.hasQuery()||url.hasFragment()||
        (url.scheme()!="https"&&!(local&&url.scheme()=="http")))return {};
    return QUrl(url.adjusted(QUrl::StripTrailingSlash).toString(QUrl::FullyEncoded)+"/chat/completions");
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
        settings.value("AI/ShowPointer", true).toBool(), access,
        settings.value("AI/Provider","codex").toString(), settings.value("AI/Server").toString(),
        settings.value("AI/ShowModelling",true).toBool()};
}
bool CadAi::savePreferences(const Preferences& value, const QString& path, QString* error) {
    if (path.isEmpty()) { if (error) *error = QObject::tr("AI preferences are unavailable."); return false; }
    if(value.provider!="codex"&&(chatEndpoint(value).isEmpty()||value.model.trimmed().isEmpty())) {
        if(error)*error=QObject::tr("Enter a model and a valid server URL. HTTP is allowed only on localhost.");
        return false;
    }
    const auto old = preferences(path);
    if (old == value) return true;
    QSettings settings(path, QSettings::IniFormat);
    settings.setAtomicSyncRequired(true);
    settings.setValue(executableKey(), value.executable);
    settings.setValue("AI/Model", value.model);
    settings.setValue("AI/Provider",value.provider);
    settings.setValue("AI/Server",value.baseUrl);
    settings.setValue(deviceKey("Microphone"), value.microphone);
    settings.setValue(deviceKey("SpeechExecutable"), value.speechExecutable);
    settings.setValue(deviceKey("SpeechModel"), value.speechModel);
    settings.setValue("AI/ShowPointer", value.showPointer);
    settings.setValue("AI/ShowModelling", value.showModelling);
    settings.setValue("AI/Access", accessKey(value.access));
    settings.sync();
    if (settings.status() == QSettings::NoError) return true;
    if (error) *error = QObject::tr("Could not save AI preferences.");
    return false;
}
