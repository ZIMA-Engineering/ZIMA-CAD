#pragma once
#include <QString>
#include <QUrl>
namespace CadAi {
enum class Access { Review, ReadOnly, WorkingDirectory };
QString accessKey(Access access);
QString accessLabel(Access access);
struct Preferences {
    QString executable, model;
    QString microphone, speechExecutable, speechModel;
    bool showPointer = true;
    Access access = Access::Review;
    QString provider = QStringLiteral("codex");
    QString baseUrl;
    bool showModelling = true;
    bool operator==(const Preferences&) const = default;
};
QString providerName(const QString& id);
QUrl chatEndpoint(const Preferences&);
void configurePreferences(const QString& path);
QString preferencesPath();
Preferences preferences(const QString& path = {});
bool savePreferences(const Preferences& value, const QString& path, QString* error);
}
