#include "../browser/browser.hpp"
#include "../browser/credentials.hpp"
#include "../app/resource_icon.hpp"
#include "../app/application_settings.hpp"
#include <qtkeychain/keychain.h>
#include <QAction>
#include "../app/pdf_preview_tab.hpp"
#include <QPdfDocument>
#include <QPdfWriter>
#include <QBuffer>
#include <QDesktopServices>
#include <QPainter>
#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QScopeGuard>
#include <QJsonObject>
#include <QMainWindow>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPalette>
#include <QPointer>
#include <QSettings>
#include <QPushButton>
#include <QTableWidget>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QUuid>
#include <QWebEnginePage>
#include <QWebEngineScript>
#include <QWebEngineView>
#include <QWebEngineSettings>
#include <QOpenGLWidget>
#include <QQuickWindow>
#include <QSurfaceFormat>
#include <iostream>
#include <stdexcept>

class ExternalPageProbe final : public QObject {
    Q_OBJECT
public:
    QUrl address;
public slots:
    void opened(const QUrl& url){address=url;}
};
#include "browser_ui_tests.moc"

namespace {
void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
template<class Predicate> void wait(Predicate predicate, const char* message) {
    QElapsedTimer timer; timer.start();
    while (!predicate() && timer.elapsed() < 15000) {
        QApplication::processEvents(); QThread::msleep(5);
    }
    check(predicate(), message);
}
QByteArray pixels(const QIcon& icon) {
    const auto image=icon.pixmap(24,24).toImage().convertToFormat(QImage::Format_ARGB32);
    return {reinterpret_cast<const char*>(image.constBits()),image.sizeInBytes()};
}
}

int main(int argc,char** argv) {
    QSurfaceFormat format;format.setRenderableType(QSurfaceFormat::OpenGL);
    format.setVersion(3,3);format.setProfile(QSurfaceFormat::CoreProfile);
    format.setDepthBufferSize(24);format.setSamples(4);QSurfaceFormat::setDefaultFormat(format);
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    // The alternate mode is a diagnostic negative control for the former
    // mixed-API startup, never a product configuration.
    bool default_api=false;for(int i=1;i<argc;++i)if(QByteArray(argv[i])=="--default-graphics-api")default_api=true;
    if(!default_api)QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    QApplication application(argc,argv);
    try {
        QTemporaryDir directory;check(directory.isValid(),"No browser test directory");
        QString downloads=directory.filePath("first");QDir().mkpath(downloads);
        QMainWindow owner;owner.resize(1200,800);
        auto* cad_context=new QOpenGLWidget(&owner);cad_context->resize(100,100);owner.show();cad_context->show();
        wait([&]{return cad_context->isValid();},"CAD OpenGL context did not initialize");cad_context->hide();
        QByteArray pdf;
        {
            QBuffer buffer(&pdf);buffer.open(QIODevice::WriteOnly);
            QPdfWriter writer(&buffer);QPainter painter(&writer);painter.drawText(100,300,"Storage preview");
        }
        QTcpServer server;check(server.listen(QHostAddress::LocalHost),"Cannot start HTTP fixture");
        QObject::connect(&server,&QTcpServer::newConnection,&server,[&] {
            while(auto* socket=server.nextPendingConnection()) {
                QObject::connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);
                QObject::connect(socket,&QTcpSocket::readyRead,socket,[socket,&pdf] {
                    auto bytes=socket->property("request").toByteArray()+socket->readAll();
                    socket->setProperty("request",bytes);
                    if(!bytes.contains("\r\n\r\n"))return;
                    const auto path=bytes.split(' ').value(1);
                    QByteArray body="<html><head><title>Browser fixture</title></head><body style='margin:0;background:#1d9a53'>Fixture<div style='position:fixed;left:50%;top:0;right:0;bottom:0;background:#a32acf'></div></body></html>";
                    QByteArray extra="Content-Type: text/html\r\n";
                    if(path=="/second")body="<html><head><title>Second fixture</title></head><body>Second</body></html>";
                    if(path=="/login"||path=="/accounts"){
                        body="<html><head><title>Login fixture</title></head><body><form action='/login'><input name='username' autocomplete='username'><input name='password' type='password' autocomplete='current-password'></form></body></html>";
                        if(path=="/accounts"){
                            body.replace("Login fixture","Account fixture");
                            extra+="Content-Security-Policy: default-src 'self'\r\n";
                        }
                    }
                    if(path=="/home")extra+="Set-Cookie: storage=fixture; Path=/; HttpOnly; SameSite=Strict\r\n";
                    if(path.startsWith("/pdf?p=")&&bytes.contains("storage=fixture")) {
                        extra="Content-Type: application/pdf\r\nContent-Disposition: inline; filename=sample.pdf\r\n";
                        body=path.contains("bad")?QByteArray("not a PDF"):pdf;
                    }
                    if(path=="/download") {
                        body="zima-browser-download";
                        extra="Content-Type: application/octet-stream\r\nContent-Disposition: attachment; filename=fixture.txt\r\n";
                    }
                    socket->write("HTTP/1.1 200 OK\r\n"+extra+"Content-Length: "+QByteArray::number(body.size())+"\r\nConnection: close\r\n\r\n"+body);
                    socket->disconnectFromHost();
                });
            }
        });
        const auto base=QString("http://127.0.0.1:%1").arg(server.serverPort());
        zima::browser::Runtime runtime(directory.filePath("www"),[&]{return downloads;},&owner);
        const auto pages_cleanup=qScopeGuard([&]{delete owner.takeCentralWidget();});
        zima::browser::Preferences preferences;preferences.home=base+"/home";runtime.configure(preferences);
        QString error;check(runtime.bookmarks.reload(&error),"Cannot initialize GUI bookmarks");
        auto* tab=new zima::browser::Tab(runtime,&owner);owner.setCentralWidget(tab);owner.show();
        auto* toolbar=tab->findChild<QToolBar*>("browserNavigation");
        check(toolbar && toolbar->actions().front()->objectName()=="browserHome","Home is not the first navigation action");
        tab->navigate(QUrl(base+"/home"));
        wait([&]{return tab->title()=="Browser fixture";},"HTTP page did not load");
        auto* rendered_view=tab->findChild<QWebEngineView*>("browserView");
        wait([&]{
            const auto image=rendered_view->grab().toImage();const auto scale=image.devicePixelRatio();
            return !image.isNull()&&image.pixelColor(int(rendered_view->width()*.25*scale),int(rendered_view->height()*.5*scale))==QColor("#1d9a53")
                &&image.pixelColor(int(rendered_view->width()*.75*scale),int(rendered_view->height()*.5*scale))==QColor("#a32acf");
        },"Browser HTTP content did not render beside the CAD OpenGL context");
        auto* tree=tab->findChild<QTreeWidget*>("browserBookmarks");
        check(tree && tree->topLevelItemCount()==1,"Bookmark Tree missing");
        const auto bookmark=runtime.bookmarks.add("Fixture",tab->url(),{},false,&error);
        check(!bookmark.isEmpty()&&tree->topLevelItemCount()==2,"GUI bookmark did not update");
        check(tab->findChild<QAction*>("browserPin")->isChecked(),"Saved-page pin is not checked");
        bool bookmark_dialog_seen=false;
        QTimer::singleShot(0,&owner,[&]{
            if(auto* dialog=owner.findChild<QDialog*>("browserBookmarkDialog")) {
                bookmark_dialog_seen=true;dialog->findChild<QLineEdit*>("browserBookmarkName")->setText("Cancelled edit");dialog->reject();
            }
        });
        tab->findChild<QAction*>("browserPin")->trigger();
        wait([&]{return bookmark_dialog_seen;},"Bookmark dialog did not open");
        check(bookmark_dialog_seen&&runtime.bookmarks.items().last().toObject().value("name")=="Fixture","Bookmark Cancel changed persisted data");
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        QTimer::singleShot(0,&owner,[&]{
            if(auto* dialog=owner.findChild<QDialog*>("browserBookmarkDialog")) {
                dialog->findChild<QLineEdit*>("browserBookmarkName")->setText("Edited fixture");
                auto* view=tab->findChild<QWebEngineView*>("browserView");
                QMouseEvent confirm(QEvent::MouseButtonDblClick,QPointF(20,20),QPointF(view->mapToGlobal(QPoint(20,20))),Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
                QApplication::sendEvent(view,&confirm);
            }
        });
        tab->findChild<QAction*>("browserPin")->trigger();
        wait([&]{return runtime.bookmarks.items().last().toObject().value("name")=="Edited fixture";},"Bookmark MMB confirmation over web view did not save");
        check(runtime.bookmarks.items().last().toObject().value("name")=="Edited fixture","Bookmark MMB confirmation over web view did not save");
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        tab->navigate(QUrl(base+"/second"));
        wait([&]{return tab->title()=="Second fixture";},"Second page did not load");
        wait([&]{return tab->findChild<QAction*>("browserBack")->isEnabled();},"Back did not become available");
        tab->findChild<QAction*>("browserBack")->trigger();
        wait([&]{return tab->url().path()=="/home";},"Back failed");
        wait([&]{return tab->findChild<QAction*>("browserForward")->isEnabled();},"Forward did not become available");
        tab->findChild<QAction*>("browserForward")->trigger();
        wait([&]{return tab->url().path()=="/second";},"Forward failed");
        bool home_loaded=false;
        const auto home_connection=QObject::connect(tab->page(),&QWebEnginePage::loadFinished,&application,[&](bool ok){home_loaded=ok;});
        tab->findChild<QAction*>("browserHome")->trigger();
        wait([&]{return tab->url().path()=="/home";},"Home failed");
        wait([&]{return home_loaded;},"Home did not finish loading");
        QObject::disconnect(home_connection);
        downloads=directory.filePath("second");QDir().mkpath(downloads);
        tab->page()->runJavaScript("var a=document.createElement('a');a.href='/download';document.body.appendChild(a);a.click();");
        wait([&]{return QFile::exists(downloads+"/fixture.txt");},"Download ignored changed Working Directory");
        QFile download(downloads+"/fixture.txt");check(download.open(QIODevice::ReadOnly),"Cannot read downloaded file");
        wait([&]{return download.size()==21;},"Download did not finish");
        check(download.readAll()=="zima-browser-download","Download contents changed");
        check(!QFile::exists(directory.filePath("first/fixture.txt")),"Download used previous Working Directory");
        std::unique_ptr<zima::browser::Tab> additional_tab;
        runtime.new_page=[&]() -> QWebEnginePage* {additional_tab=std::make_unique<zima::browser::Tab>(runtime);return additional_tab->page();};
        QString codecs;
        tab->page()->runJavaScript(R"JS((()=>{
            const video=document.createElement('video');
            return ['video/mp4; codecs="avc1.42E01E"','audio/mp4; codecs="mp4a.40.2"','video/webm; codecs="vp9,opus"']
                .map(type=>type+' '+(video.canPlayType(type)||'unsupported')+' MSE='+MediaSource.isTypeSupported(type)).join('\n');
        })())JS",[&](const QVariant& v){codecs=v.toString();});
        wait([&]{return !codecs.isEmpty();},"Missing browser codec report");
        std::cout<<codecs.toStdString()<<std::endl;
        check(tab->findChild<QAction*>("browserExternal")->isEnabled(),"No external browser action for HTTP");
        {
            ExternalPageProbe probe;
            QDesktopServices::setUrlHandler("http",&probe,"opened");
            const auto restore=qScopeGuard([]{QDesktopServices::unsetUrlHandler("http");});
            tab->findChild<QAction*>("browserExternal")->trigger();
            check(probe.address==QUrl(base+"/home"),"Default browser received the wrong page");
        }
        QString preview_path;
        std::unique_ptr<zima::app::PdfPreviewTab> preview;
        runtime.open_pdf=[&](const QString& path,QWebEnginePage* source)->QWidget*{
            if(source!=tab->page())return nullptr;
            preview_path=path;
            preview=std::make_unique<zima::app::PdfPreviewTab>(path);
            return preview.get();
        };
        auto click_pdf=[&](const QString& path) {
            bool painted=false;
            tab->page()->runJavaScript("var link=document.createElement('a');link.href='/pdf?p="+path+"';"
                "link.target='_blank';link.rel='noopener noreferrer';link.textContent='PDF';"
                "link.style='position:fixed;inset:0;z-index:10';document.body.replaceChildren(link);link.offsetHeight;",
                [&](const QVariant& v){painted=v.toInt()>0;});
            wait([&]{return painted;},"Storage link not displayed");
            auto* target=rendered_view->focusProxy();
            check(target,"No web content widget");
            const QPointF pos(50,50);
            for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,pos,target->mapToGlobal(pos),Qt::LeftButton,
                    type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(target,&event);
            }
        };
        click_pdf("folder%2Fsample%20A.PDF");
        wait([&]{return preview!=nullptr;},"Storage PDF did not reach the native viewer");
        check(preview->document()->pageCount()==1&&!additional_tab&&tab->url()==QUrl(base+"/home")
              &&QFileInfo(preview_path).fileName()=="sample A.PDF"&&QDir(downloads).entryList(QDir::Files).size()==1,
              "Storage preview changed the original tab, download directory or filename");
        preview.reset();
        check(!QFileInfo::exists(preview_path),"Temporary PDF survived closing the viewer");
        bool invalid_rejected=false;
        const auto failure=QObject::connect(&runtime,&zima::browser::Runtime::status,&owner,[&](const QString& msg){
            if(msg.contains("bad.pdf"))invalid_rejected=true;
        });
        click_pdf("bad.pdf");
        wait([&]{return invalid_rejected;},"Invalid PDF did not report failure");
        QObject::disconnect(failure);
        check(!preview&&!additional_tab,"Invalid PDF created a tab");
        runtime.open_pdf={};
        tab->page()->runJavaScript("window.open('/second','_blank');");
        wait([&]{return additional_tab&&additional_tab->title()=="Second fixture";},"Website popup did not create another web tab");
        check(additional_tab->page()->profile()==tab->page()->profile(),"Web tabs do not share the browser profile");
        additional_tab.reset();runtime.new_page={};
        // Local guides are an explicitly scoped tab; ordinary web tabs retain
        // their file-access restrictions, including for local linked assets.
        const auto guide_root=directory.filePath("guides");QDir().mkpath(guide_root);
        const auto write_fixture=[](const QString& path,const QByteArray& data){QFile file(path);check(file.open(QIODevice::WriteOnly),"Cannot write local guide fixture");file.write(data);};
        write_fixture(guide_root+"/index.html","<title>Local guide</title><link rel='stylesheet' href='style.css'><body>Guide</body>");
        write_fixture(guide_root+"/style.css","body{color:rgb(12,34,56)}");
        write_fixture(directory.filePath("outside.html"),"<title>Outside</title>private");
        {
            zima::browser::Tab local(runtime,nullptr,guide_root);
            local.navigate(QUrl::fromLocalFile(guide_root+"/index.html"));
            wait([&]{return local.title()=="Local guide";},"Offline guide did not load");
            bool querying=false;QString color;
            wait([&]{
                if(!querying){querying=true;local.page()->runJavaScript("document.body ? getComputedStyle(document.body).color : ''",[&](const QVariant& value){color=value.toString();querying=false;});}
                return color=="rgb(12, 34, 56)";
            },"Offline guide stylesheet did not load");
            check(!tab->page()->settings()->testAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls),"Guide weakened ordinary web tab restrictions");
            bool blocked=false;
            const auto rejected=QObject::connect(local.page(),&QWebEnginePage::loadFinished,&application,[&](bool ok){blocked=!ok;});
            local.page()->setUrl(QUrl::fromLocalFile(directory.filePath("outside.html")));
            wait([&]{return blocked;},"Guide could navigate outside its root");
            QObject::disconnect(rejected);
            check(local.title()!="Outside","Outside file was displayed by guide");
            runtime.new_page=[&]() -> QWebEnginePage* {additional_tab=std::make_unique<zima::browser::Tab>(runtime);return additional_tab->page();};
            check(!local.findChild<QAction*>("browserExternal")->isEnabled(),"External browser exposed a local file");
            local.navigate(QUrl(base+"/second"));
            wait([&]{return additional_tab&&additional_tab->title()=="Second fixture";},"Guide external link did not open an ordinary web tab");
            check(!additional_tab->page()->settings()->testAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls),"External link inherited local guide access");
            additional_tab.reset();runtime.new_page={};
        }
        auto light=application.palette();light.setColor(QPalette::WindowText,Qt::black);light.setColor(QPalette::Window,Qt::white);
        application.setPalette(light);application.processEvents();
        const auto icon=zima::app::resource_icon("web-home");const auto light_pixels=pixels(icon);
        auto dark=light;dark.setColor(QPalette::WindowText,Qt::white);dark.setColor(QPalette::Window,Qt::black);
        application.setPalette(dark);application.processEvents();
        check(pixels(icon)!=light_pixels,"Existing browser icon ignored live dark theme");
        application.setPalette(light);application.processEvents();
        check(pixels(icon)==light_pixels,"Browser icon failed Light/Dark/Light round-trip");
        QVariantMap request{{"origin",base},{"actionOrigin",base},{"actionPath","/login"},{"requestId","fixture"}};
        check(zima::browser::Credentials::valid_request(QUrl(base+"/home"),request),"Same-origin localhost credential request rejected");
        request["actionOrigin"]="https://example.org";
        check(!zima::browser::Credentials::valid_request(QUrl(base+"/home"),request),"Cross-origin credential request accepted");
        request["origin"]=request["actionOrigin"]="http://example.org";
        check(!zima::browser::Credentials::valid_request(QUrl("http://example.org/login"),request),"Plain HTTP credential request accepted");
        check(zima::browser::Credentials::origin(QUrl("https://EXAMPLE.org:443/a"))=="https://example.org","Origin normalization failed");
        {
            bool picker_done=false,picker_ok=false;
            tab->page()->runJavaScript(R"JS((()=>{
                const node=document.createElement('div');
                node.innerHTML='<select><option value="cs">Čeština</option><option value="en">English</option></select>'+
                    '<select name="lang" multiple></select><select name="billing[region_id]" class="validate-select region_id"></select>'+
                    '<select size="4"></select><select name="country" size="1"></select><select size="0"></select>';
                document.body.appendChild(node);
                const region=node.children[2];
                region.add(new Option('Zvolte kraj / region prosím.', ''));
                region.add(new Option('Pardubický kraj', 'PCE'));
                const modes=Array.from(node.children,el=>getComputedStyle(el).appearance);
                region.size=2;
                const list=getComputedStyle(region).appearance;
                region.size=1;
                const restored=getComputedStyle(region).appearance;
                node.remove();
                return !CSS.supports("appearance","base-select")||!CSS.supports("selector(select::picker(select))")||
                    (modes[0]==="base-select"&&modes[1]!=="base-select"&&modes[2]==="base-select"&&
                     modes[3]!=="base-select"&&modes[4]==="base-select"&&modes[5]==="base-select"&&
                     list!=="base-select"&&restored==="base-select");
            })())JS",[&](QVariant result){picker_ok=result.toBool();picker_done=true;});
            wait([&]{return picker_done;},"Picker style probe did not finish");
            check(picker_ok,"Single-choice dropdowns must stay on the page without changing list boxes");
        }
        const auto account_id=QUuid::createUuid().toString(QUuid::WithoutBraces);
        const auto key="browser/credential/"+account_id;
        const auto second_id=QUuid::createUuid().toString(QUuid::WithoutBraces);
        const auto second_key="browser/credential/"+second_id;
        const auto remove_fixture=[](const QString& item){
            QKeychain::DeletePasswordJob job("ZIMA-CAD");job.setAutoDelete(false);
            job.setInsecureFallback(false);job.setKey(item);
            QEventLoop loop;
            bool done=false;
            QObject::connect(&job,&QKeychain::Job::finished,&loop,[&]{done=true;loop.quit();});
            QTimer::singleShot(5000,&loop,&QEventLoop::quit);
            job.start();
            if(!done)loop.exec();
            return done&&job.error()==QKeychain::NoError;
        };
        auto cleanup=qScopeGuard([&]{remove_fixture(key);remove_fixture(second_key);});
        QKeychain::WritePasswordJob write("ZIMA-CAD");write.setAutoDelete(false);write.setInsecureFallback(false);
        write.setKey(key);write.setTextData("fixture-secret");bool finished=false;
        QObject::connect(&write,&QKeychain::Job::finished,&application,[&]{finished=true;});write.start();
        wait([&]{return finished;},"System credential write timed out");check(write.error()==QKeychain::NoError,"System credential store unavailable");
        QKeychain::ReadPasswordJob read("ZIMA-CAD");read.setAutoDelete(false);read.setInsecureFallback(false);read.setKey(key);finished=false;
        QObject::connect(&read,&QKeychain::Job::finished,&application,[&]{finished=true;});read.start();
        wait([&]{return finished;},"System credential read timed out");const bool secret_matches=read.error()==QKeychain::NoError&&read.textData()=="fixture-secret";
        QSettings metadata(directory.filePath("www/credentials.ini"),QSettings::IniFormat);
        metadata.beginGroup("Accounts/"+account_id);
        metadata.setValue("type","form");metadata.setValue("origin",base);
        metadata.setValue("actionOrigin",base);metadata.setValue("actionPath","/login");metadata.setValue("username","fixture-user");
        metadata.endGroup();metadata.sync();
        request={{"origin",base},{"actionOrigin",base},{"actionPath","/login"},{"requestId","fixture"},{"username","fixture-user"}};
        bool autofilled=false;QVariantMap autofill;
        runtime.credentials()->autofill(tab->page(),request,[&](QVariantMap result){autofill=result;autofilled=true;});
        wait([&]{return autofilled;},"Credential autofill timed out");
        const bool autofill_matches=autofill.value("username")=="fixture-user"&&autofill.value("password")=="fixture-secret";
        tab->navigate(QUrl(base+"/login"));
        wait([&]{return tab->title()=="Login fixture";},"Login form did not load");
        auto* saved=tab->findChild<QAction*>("browserSavedLogin");
        check(saved&&saved->isVisible()&&!saved->icon().isNull(),"Saved website has no login indicator");
        {
            // The manufacturer overview has a different profile and shares
            // only the native credential service with ordinary browser tabs.
            QWebEnginePage overview;
            QLineEdit field;
            auto* service=runtime.credentials();
            service->attach(&overview);
            service->watch_address(&overview,&field);
            auto* indicator=field.findChild<QAction*>("browserSavedLogin");
            check(indicator&&!indicator->isVisible()&&overview.profile()!=tab->page()->profile(),
                  "Unexpected saved login on a blank or shared overview");
            const QUrl login(base+"/login");
            field.setText(login.toString());
            check(!indicator->isVisible(),"Uncommitted address advertised a saved login");
            overview.load(login);
            wait([&]{return overview.title()=="Login fixture"&&indicator->isVisible();},
                 "Overview did not share the saved account indicator");
            bool filled=false,pending=false;
            wait([&]{
                if(!pending&&!filled){
                    pending=true;
                    overview.runJavaScript("document.querySelector('[name=password]')?.value==='fixture-secret'",
                        [&](const QVariant& value){filled=value.toBool();pending=false;});
                }
                return filled;
            },"Overview did not reuse the saved login");
            QUrl other=login;
            other.setPort(login.port()==443?444:443);
            field.setText(other.toString());
            check(!indicator->isVisible()&&!service->has_saved_login(other)&&
                  !service->has_saved_login(QUrl("file:///local/index.html"))&&
                  !service->has_saved_login(QUrl("https://127.0.0.1:"+QString::number(login.port()))),
                  "Saved login crossed a port, protocol or local boundary");
            field.setText(login.toString());
            metadata.setValue("Accounts/"+account_id+"/origin",other.toString());metadata.sync();
            service->accounts_changed();
            check(!indicator->isVisible()&&!saved->isVisible(),"Deleted login left a stale indicator");
            metadata.setValue("Accounts/"+account_id+"/origin",base);metadata.sync();
            service->accounts_changed();
            check(indicator->isVisible()&&saved->isVisible(),"Restored login indicator missing");
        }
        bool form_filled=false,query_pending=false;
        wait([&]{
            if(!query_pending&&!form_filled){query_pending=true;
                tab->page()->runJavaScript("document.querySelector('[name=password]')?.value || ''",[&](const QVariant& value){form_filled=value.toString()=="fixture-secret";query_pending=false;});
            }
            return form_filled;
        },"Isolated-world password bridge did not fill the login form");
        // A single saved login can be filled without passing its name to
        // the keychain. A second one requires the exact selected username.
        QKeychain::WritePasswordJob second("ZIMA-CAD");second.setAutoDelete(false);second.setInsecureFallback(false);
        second.setKey(second_key);second.setTextData("other-fixture");finished=false;
        QObject::connect(&second,&QKeychain::Job::finished,&application,[&]{finished=true;});second.start();
        wait([&]{return finished;},"Second credential write timed out");
        check(second.error()==QKeychain::NoError,"Cannot store second test credential");
        metadata.beginGroup("Accounts/"+second_id);
        metadata.setValue("type","form");metadata.setValue("origin",base);
        metadata.setValue("actionOrigin",base);metadata.setValue("actionPath","/login");metadata.setValue("username","other-user");
        metadata.endGroup();metadata.sync();
        // Store an alphabetically earlier login last in account ID order.
        metadata.beginGroup("Accounts/zz-chooser-test");
        metadata.setValue("type","form");metadata.setValue("origin",base);
        metadata.setValue("actionOrigin",base);metadata.setValue("actionPath","/login");metadata.setValue("username","admin");
        metadata.endGroup();metadata.sync();
        metadata.beginGroup("Accounts/zz-chooser-fourth");
        metadata.setValue("type","form");metadata.setValue("origin",base);
        metadata.setValue("actionOrigin",base);metadata.setValue("actionPath","/login");
        metadata.setValue("username","test.engineer@example-engineering.invalid");
        metadata.endGroup();metadata.sync();
        tab->navigate(QUrl(base+"/accounts"));
        wait([&]{return tab->title()=="Account fixture";},"Multiple-account form did not load");
        const auto evaluate=[&](const QString& js){
            bool done=false;QVariant result;
            tab->page()->runJavaScript(js,QWebEngineScript::ApplicationWorld,[&](const QVariant& value){result=value;done=true;});
            wait([&]{return done;},"Account chooser script timed out");
            return result.toBool();
        };
        wait([&]{return evaluate("document.forms[0]?.__zimaState?.availableUsernames.length===4");},"Four accounts were not offered");
        check(evaluate(R"JS((()=>{
            const list=document.forms[0].__zimaState.chooserList;
            const buttons=Array.from(list.children);
            const rows=buttons.map(button=>button.getBoundingClientRect());
            return buttons.map(b=>b.textContent).join(',')==='admin,fixture-user,other-user,test.engineer@example-engineering.invalid' &&
                   (innerHeight<600 || list.scrollHeight<=list.clientHeight) &&
                   rows.every((r,i)=>r.width>0 && r.height>0 && (!i || r.top>=rows[i-1].bottom) &&
                       r.left===rows[0].left && r.right===rows[0].right) && list.scrollWidth<=list.clientWidth;
        })())JS"),"Saved accounts must occupy separate aligned rows in alphabetical order");
        // STORAGE reuses the same form after sign-out and clears both fields
        // programmatically, without input events or a page navigation.
        check(evaluate(R"JS((()=>{
            const f=document.forms[0];
            f.elements.username.value='added-user';
            f.elements.password.value='manual';
            f.elements.password.dispatchEvent(new Event('input'));
            f.parentElement.hidden=true;
            return true;
        })())JS"),"Could not hide the sign-in form");
        metadata.beginGroup("Accounts/zz-chooser-new");
        metadata.setValue("type","form");metadata.setValue("origin",base);
        metadata.setValue("actionOrigin",base);metadata.setValue("actionPath","/login");
        metadata.setValue("username","added-user");metadata.endGroup();metadata.sync();
        evaluate("document.forms[0].reset();document.forms[0].parentElement.hidden=false");
        wait([&]{return evaluate(R"JS((()=>{
            const s=document.forms[0].__zimaState;
            return !s.passwordEditedByUser && !s.passwordInput.value &&
                s.chooserList.children.length===5 && s.chooserList.firstChild.textContent==='added-user';
        })())JS");},"Saved account missing on return to the same login form");
        evaluate("document.forms[0].hidden=true");
        metadata.remove("Accounts/zz-chooser-new");
        metadata.remove("Accounts/zz-chooser-test");metadata.remove("Accounts/zz-chooser-fourth");metadata.sync();
        evaluate("document.forms[0].hidden=false");
        wait([&]{return evaluate("document.forms[0].__zimaState.chooserList.children.length===2");},
             "Removed accounts are still offered after sign-out");
        check(evaluate("!document.forms[0].elements.password.value"),"A multiple-account form chose an arbitrary password");
        evaluate("const field=document.forms[0].elements.username;field.value='other-user';field.dispatchEvent(new Event('input'))");
        wait([&]{return evaluate("document.forms[0].elements.password.value==='other-fixture'");},"Typed username did not select its saved password");
        for(const auto* name:{"fixture-user","other-user","other-user"}){
            const auto click=QStringLiteral(R"JS((()=>{
                const state=document.forms[0].__zimaState;
                const choices=Array.from(state.chooserList.querySelectorAll('button'));
                if (choices.length!==2 || state.chooserList.querySelector('select')) return false;
                if(state.usernameInput.value==='%1'){
                    state.passwordInput.value='';
                    state.passwordInput.dispatchEvent(new Event('input'));
                }
                choices.find(el=>el.textContent==='%1').click();
                return state.usernameInput.value==='%1' && !state.passwordInput.value;
            })())JS").arg(name);
            check(evaluate(click),"Saved account button did not select the login");
            const auto expected=QString(name)=="fixture-user"?"fixture-secret":"other-fixture";
            wait([&]{return evaluate(QString("document.forms[0].elements.password.value==='%1'").arg(expected));},
                 "Changing or reselecting a saved account did not refill the correct password");
        }
        check(evaluate(R"JS((()=>{
            const state=document.forms[0].__zimaState;
            Array.from(state.chooserList.children).find(el=>el.textContent==='fixture-user').click();
            state.passwordInput.value='manual';
            state.passwordInput.dispatchEvent(new Event('input'));
            return !!state.requestId;
        })())JS"),"No pending credential request after switching accounts");
        wait([&]{return evaluate("!document.forms[0].__zimaState.requestId");},"Credential reply did not arrive");
        check(evaluate("document.forms[0].elements.password.value==='manual'"),"Late credential reply replaced a manual password");
        check(secret_matches&&autofill_matches,"System credential and autofill round-trip failed");
        metadata.setValue("NeverSaveOrigins",QStringList{base});metadata.sync();
        owner.resize(1200,1000);
        runtime.show_passwords();application.processEvents();
        auto* manager=owner.findChild<QDialog*>("browserPasswordsDialog");
        check(manager && (manager->windowFlags()&Qt::WindowType_Mask)==Qt::SubWindow,"Password manager is not an internal Properties window");
        auto* rows=manager->findChild<QTableWidget*>("browserPasswordAccounts");
        check(rows&&rows->rowCount()==3,"Missing account or site exception");
        const auto row_action=[](QTableWidget* table,int row,const char* name){
            auto* cell=table->cellWidget(row,0);
            auto* action=cell?cell->findChild<QPushButton*>(name):nullptr;
            check(action&&action->isVisible(),"Missing visible per-row action");
            return action;
        };
        const int other=rows->item(0,2)->text()=="other-user"?0:1;
        const int height=rows->height(),window_height=manager->height(),row_height=rows->rowHeight(0);
        check(window_height==780&&rows->viewport()->height()>=12*row_height,
              "Password manager did not open with a tall account list");
        manager->resize(manager->width()+60,window_height+100);application.processEvents();
        check(manager->height()>window_height&&rows->height()-height==manager->height()-window_height
              &&rows->rowHeight(0)==row_height,"Additional height did not go to the password list");
        auto* filter=manager->findChild<QLineEdit*>();
        filter->setText("other-user");
        check(!rows->isRowHidden(other)&&rows->isRowHidden(1-other)&&rows->isRowHidden(2),"Incorrect account filter");
        row_action(rows,other,"browserPasswordRemove")->click();
        filter->clear();
        check(rows->item(other,2)->font().strikeOut()&&!rows->item(1-other,2)->font().strikeOut(),"Wrong account marked");
        row_action(rows,other,"browserPasswordAllow")->click();
        check(!rows->item(other,2)->font().strikeOut(),"Keeping a saved password did not reverse the pending action");
        row_action(rows,other,"browserPasswordRemove")->click();
        row_action(rows,2,"browserPasswordAllow")->click();
        manager->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        metadata.sync();
        check(metadata.contains("Accounts/"+second_id+"/username")&&metadata.value("NeverSaveOrigins").toStringList().contains(base),
              "Cancel removed an account or site exception");
        const auto key_status=[&](const QString& item){
            QKeychain::ReadPasswordJob job("ZIMA-CAD");job.setAutoDelete(false);job.setInsecureFallback(false);
            job.setKey(item);finished=false;
            QObject::connect(&job,&QKeychain::Job::finished,&application,[&]{finished=true;});job.start();
            wait([&]{return finished;},"System credential query timed out");
            return job.error();
        };
        check(key_status(second_key)==QKeychain::NoError,"Cancel removed a system credential");
        owner.resize(1200,600);
        runtime.show_passwords();application.processEvents();
        QPointer<QDialog> edit=owner.findChild<QDialog*>("browserPasswordsDialog");
        check(edit&&owner.rect().contains(edit->geometry())&&edit->height()==owner.height(),
              "Password manager does not fit the smaller workspace");
        rows=edit->findChild<QTableWidget*>("browserPasswordAccounts");
        row_action(rows,other,"browserPasswordRemove")->click();
        edit->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        wait([&]{return !edit||!edit->isVisible();},"Password removal did not finish");
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        metadata.sync();
        check(!metadata.contains("Accounts/"+second_id+"/username")&&metadata.contains("Accounts/"+account_id+"/username")
              &&metadata.value("NeverSaveOrigins").toStringList().contains(base),"Removal affected the wrong record");
        check(key_status(second_key)==QKeychain::EntryNotFound&&key_status(key)==QKeychain::NoError,"Wrong system credential removed");
        QMap<int,QString> actionLabels;
        for(int i=0;i<int(QWebEnginePage::WebActionCount);++i)
            if(auto* action=tab->page()->action(QWebEnginePage::WebAction(i)))actionLabels[i]=action->text();
        const auto catalogs=QDir(QFileInfo(QString::fromUtf8(__FILE__)).absolutePath()).absoluteFilePath("../../config/localization");
        for(const auto& language:QStringList{"cs","en","de","fr","ru","it","pl"}) {
            QSettings configuration(directory.filePath("config.ini"),QSettings::IniFormat);
            configuration.setValue("Application/Language",language);configuration.setValue("Paths/Localization",catalogs);
            configuration.setValue("Browser/HomePage",QString{});configuration.sync();
            const auto settings=zima::app::ApplicationSettings::load(directory.path());
            check(settings.browser.home.isEmpty(),"Blank browser home did not survive settings load");
            zima::app::apply_application_translations(application,settings);
            zima::browser::Tab localized(runtime);
            check(localized.findChild<QAction*>("browserSavedLogin")->text()==settings.qt_translations.value("Saved login for this website"),"Saved login language mismatch");
            for(int i=0;i<int(QWebEnginePage::WebActionCount);++i) {
                const auto action=QWebEnginePage::WebAction(i);
                const auto source=actionLabels.value(i);
                const auto* translated=localized.page()->action(action);
                if(source.isEmpty())continue;
                if(!translated||translated->text()!=settings.qt_translations.value(source))
                    throw std::runtime_error(("Web menu translation missing: "+language+" / "+source).toStdString());
            }
            check(localized.findChild<QAction*>("browserHome")->text()==settings.qt_translations.value("Home"),"Browser navigation language mismatch");
            check(localized.findChild<QAction*>("browserPin")->text()==settings.qt_translations.value("Save bookmark"),"Bookmark pin language mismatch");
            metadata.setValue("NeverSaveOrigins",QStringList{base});metadata.sync();
            runtime.show_passwords();application.processEvents();
            auto* localized_manager=owner.findChild<QDialog*>("browserPasswordsDialog");
            check(localized_manager->windowTitle()==settings.qt_translations.value("Saved passwords"),"Password manager language mismatch");
            rows=localized_manager->findChild<QTableWidget*>("browserPasswordAccounts");
            auto* remove_choice=row_action(rows,0,"browserPasswordRemove");
            check(remove_choice->toolTip()==settings.qt_translations.value("Remove saved password"),"Removal action has wrong language");
            auto* allow=row_action(rows,1,"browserPasswordAllow");
            check(allow->toolTip()==settings.qt_translations.value("Allow password saving for this website"),"Never-save action has wrong language or meaning");
            allow->click();
            check(row_action(rows,1,"browserPasswordRemove")->toolTip()==settings.qt_translations.value("Keep"),"Pending action has wrong language");
            localized_manager->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
            metadata.sync();
            check(metadata.value("NeverSaveOrigins").toStringList().isEmpty(),"Never-save choice was not removed");
            QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        }
        check(remove_fixture(key),"System credential deletion failed");
        cleanup.dismiss();
        metadata.remove("Accounts/"+account_id);metadata.sync();
        delete owner.takeCentralWidget();
        std::cout<<"Browser navigation, bookmarks, downloads, themes, credential origin and system storage contracts passed\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';return 1;
    }
}
