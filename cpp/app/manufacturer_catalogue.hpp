#pragma once

#include <QJsonObject>
#include <QMap>
#include <QStringList>
#include <QVector>
#include <functional>

class QWidget;

namespace zima::app::manufacturers {

enum class Action { Add, UpdateFolder, CheckAll };
struct Entry {
    QString id, parent, directory, url;
    QJsonObject labels;
    QByteArray icon;
    QJsonObject package;
    QString packageRoot;
    bool fullPackage = false;
    QJsonObject record() const;
};
QMap<QString,QByteArray> packageFiles(const Entry& entry);
using Catalogue = QVector<Entry>;
using Writable = std::function<bool(const QString&)>;
inline constexpr auto recordPath = "0000-index/catalogue.json";
Catalogue verifiedCatalogue(QByteArray data);
QStringList importFolder(const QString& root, const QString& destination,
                         const Catalogue& catalogue, const QString& id, const Writable& writable);
bool updateFolder(const QString& root, const QString& path, const Entry& entry, const Writable& writable);
QStringList installedFolders(const QString& root, bool refresh = false);
void openBrowser(QWidget* owner, QWidget* tab, const QString& root, const QString& directory,
                 const QString& language, Action action, Writable writable, std::function<void()> changed);

} // namespace zima::app::manufacturers
