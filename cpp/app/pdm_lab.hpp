#pragma once
#include "pdm_preview.hpp"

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
    QUrl endpoint{QStringLiteral("http://127.0.0.1:18786/")};
private:
    bool acceptNavigationRequest(const QUrl& url, NavigationType kind, bool main) override {
        if (!main || url.adjusted(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment)
                != endpoint.adjusted(QUrl::RemovePath)) return false;
        if (url.path()=="/work" && kind==NavigationTypeLinkClicked && browse) {
            browse(QUrlQuery(url).queryItemValue("dir", QUrl::FullyDecoded));
            return false;
        }
        return url.path()=="/";
    }
};

// The optional external trial and the bundled local preview both use
// nonpersistent browser profiles. Component selection never starts PDM.
inline void add_pdm_lab(QTabWidget* tabs, const QString& language,
                        std::function<void(const QString&)> navigate,const QString& failure) {
    const bool local=qEnvironmentVariableIsEmpty("ZIMA_PDM_LAB_HOME");
    const auto home=pdm_preview_home();
    if (home.isEmpty() || !QDir::isAbsolutePath(home)) return;
    const auto key=QDir(home).filePath("lab.key");
    if (!QFileInfo(local?PdmPreview::executable():key).isFile()) return;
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
    const auto load=[web,page,language](int port,const QByteArray& secret){
        if(!port||secret.size()!=64||web->property("pdmStarted").toBool())return;
        page->endpoint.setPort(port);
        auto url=page->endpoint;
        QUrlQuery q;
        q.addQueryItem("lang",language);
        url.setQuery(q);
        QWebEngineHttpRequest request(url);
        request.setHeader("X-Zima-Lab",secret);
        web->setProperty("pdmStarted",true);
        web->load(request);
    };
    const auto failed=[web,failure]{
        web->setProperty("pdmStarted",false);
        web->setProperty("pdmReady",false);
        web->setHtml("<p>PDM · "+failure.toHtmlEscaped()+"</p>");
    };
    if(local){
        auto* helper=PdmPreview::instance();
        QObject::connect(helper,&QProcess::readyReadStandardOutput,web,[helper,load,tabs,web]{
            if(tabs->currentWidget()==web)load(helper->port,helper->secret);
        });
        QObject::connect(helper,&QProcess::finished,web,failed);
        QObject::connect(helper,&QProcess::errorOccurred,web,[failed](auto error){
            if(error==QProcess::FailedToStart)failed();
        });
    }
    QObject::connect(tabs,&QTabWidget::currentChanged,web,[tabs,web,key,local,load,failed](int){
        if(tabs->currentWidget()!=web||web->property("pdmStarted").toBool())return;
        if(local){
            auto* helper=PdmPreview::instance();
            if(!helper->ensureRunning()){failed();return;}
            load(helper->port,helper->secret);
        }else{
            QFile file(key);
            if(file.open(QIODevice::ReadOnly))load(18786,file.read(65).trimmed());
        }
    });
}
}
