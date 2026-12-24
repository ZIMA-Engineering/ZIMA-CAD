#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTabWidget>
#include <QUrlQuery>
#include <QWebEngineHttpRequest>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineView>
#include <functional>

namespace zima::app {
class PdmLabPage final : public QWebEnginePage {
public:
    using QWebEnginePage::QWebEnginePage;
    std::function<void(const QString&)> browse;
    static QUrl endpoint() { return QUrl(QStringLiteral("http://127.0.0.1:18786/")); }
private:
    bool acceptNavigationRequest(const QUrl& url, NavigationType kind, bool main) override {
        if (!main || url.adjusted(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment)
                != endpoint().adjusted(QUrl::RemovePath)) return false;
        if (url.path()=="/work" && kind==NavigationTypeLinkClicked && browse) {
            browse(QUrlQuery(url).queryItemValue("dir", QUrl::FullyDecoded));
            return false;
        }
        return url.path()=="/";
    }
};

// The private trial uses a separate, nonpersistent browser profile. Ordinary
// installations and component selection dialogs never connect to the lab.
inline void add_pdm_lab(QTabWidget* tabs, const QString& language,
                        std::function<void(const QString&)> navigate) {
    const auto home=qEnvironmentVariable("ZIMA_PDM_LAB_HOME");
    if (home.isEmpty() || !QDir::isAbsolutePath(home)) return;
    const auto key=QDir(home).filePath("lab.key");
    if (!QFileInfo(key).isFile()) return;
    auto* profile=new QWebEngineProfile(tabs);
    auto* web=new QWebEngineView(profile,tabs);
    web->setObjectName("pdmLab");
    web->setContextMenuPolicy(Qt::NoContextMenu);
    auto* page=new PdmLabPage(profile,web);
    page->browse=[tabs,home,navigate](const QString& path){
        const auto root=QFileInfo(QDir(home).filePath("work")).canonicalFilePath();
        const auto dir=QFileInfo(path).canonicalFilePath();
        if (root.isEmpty() || !dir.startsWith(root+'/') || !QFileInfo(dir).isDir()) return;
        tabs->setCurrentIndex(1);
        navigate(dir);
    };
    web->setPage(page);
    QObject::connect(web,&QWebEngineView::titleChanged,web,[web](const QString& title){
        web->setProperty("pdmReady",title.startsWith(QStringLiteral("PDM · ")));
    });
    QObject::connect(web,&QWebEngineView::loadFinished,web,[web](bool ok){
        if(!ok)web->setProperty("pdmStarted",false);
    });
    tabs->addTab(web,QStringLiteral("PDM"));
    QObject::connect(tabs,&QTabWidget::currentChanged,web,[tabs,web,key,language](int){
        if (tabs->currentWidget()!=web || web->property("pdmStarted").toBool()) return;
        QFile file(key);
        if (!file.open(QIODevice::ReadOnly)) return;
        const auto secret=file.read(65).trimmed();
        if (secret.size()!=64) return;
        auto url=PdmLabPage::endpoint();
        QUrlQuery q;
        q.addQueryItem("lang",language);
        url.setQuery(q);
        QWebEngineHttpRequest request(url);
        request.setHeader("X-Zima-Lab",secret);
        web->setProperty("pdmStarted",true);
        web->load(request);
    });
}
}
