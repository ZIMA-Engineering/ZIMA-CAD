#pragma once
#include <QString>
namespace CadAi {
struct Preferences {
    QString executable, model;
    QString microphone, speechExecutable, speechModel;
    bool showPointer = true;
    bool operator==(const Preferences&) const = default;
};
void configurePreferences(const QString& path);
QString preferencesPath();
Preferences preferences(const QString& path = {});
bool savePreferences(const Preferences& value, const QString& path, QString* error);
}
