#include "browser.hpp"
#include "credentials.hpp"
#include "../app/resource_icon.hpp"
#include "../app/file_dialog.hpp"
#include <zima/ui/properties_subwindow.hpp>

#include <QAction>
#include <QComboBox>
#include <QDir>
#include <QDesktopServices>
#include <QFile>
#include <QTemporaryDir>
#include <QUrlQuery>
#include <QWebEngineNewWindowRequest>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QImage>
#include <QJsonObject>
#include <QLineEdit>
#include <QLockFile>
#include <QSet>
#include <QTreeWidgetItemIterator>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QApplication>
#include <QScrollBar>
#include <QKeyEvent>
#include <QSplitter>
#include <QToolBar>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWebEngineCookieStore>
#include <QWebEngineDownloadRequest>
#include <QWebEngineHistory>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineSettings>
#include <QWebEngineView>
#include <QWebEngineUrlRequestInterceptor>
#include <QWebEngineUrlRequestInfo>

namespace zima::browser {
namespace {
bool inside_local_root(const QUrl& url, const QString& root) {
    if(root.isEmpty() || !url.isLocalFile() || (!url.host().isEmpty() && url.host()!="localhost"))return false;
    const auto path=QFileInfo(url.toLocalFile()).canonicalFilePath();
    const auto relative=QDir(root).relativeFilePath(path);
    return !path.isEmpty() && !QDir::isAbsolutePath(relative) && relative!=".." && !relative.startsWith("../");
}
class LocalGuideRequests final : public QWebEngineUrlRequestInterceptor {
public:
    LocalGuideRequests(QString root,QObject* parent):QWebEngineUrlRequestInterceptor(parent),root_(std::move(root)){}
    void interceptRequest(QWebEngineUrlRequestInfo& request) override {
        const auto url=request.requestUrl();
        request.block(!inside_local_root(url,root_) && url.scheme()!="data" && url!=QUrl("about:blank"));
    }
private:
    QString root_;
};
// Storage sends its inline preview to a new window. Use a separate page
// in the same profile to identify this download, without exporting cookies
// or turning an ordinary attachment into a preview.
class StoragePdf final : public QWebEnginePage {
public:
    StoragePdf(Runtime& runtime,QWebEnginePage* origin,const QUrl& target,QString name)
        :QWebEnginePage(runtime.profile(),&runtime),runtime_(runtime),origin_(origin),target_(target),name_(std::move(name)) {
        timeout_.setSingleShot(true);
        connect(&timeout_,&QTimer::timeout,this,[this]{fail();});
        timeout_.start(30000);
        download(target_);
    }
    void receive(QWebEngineDownloadRequest* request) {
        timeout_.stop();
        if(request->url()!=target_ || request->mimeType()!="application/pdf" || !directory_.isValid()) {
            request->cancel();fail();return;
        }
        request->setDownloadDirectory(directory_.path());
        request->setDownloadFileName(name_);
        connect(request,&QWebEngineDownloadRequest::isFinishedChanged,this,[this,request]{
            if(!request->isFinished())return;
            if(request->state()!=QWebEngineDownloadRequest::DownloadCompleted){fail();return;}
            // Finish outside WebEngine's download callback.
            QTimer::singleShot(0,this,[this]{
                QFile file(directory_.filePath(name_));
                if(!file.open(QIODevice::ReadOnly)||file.read(5)!="%PDF-"){fail();return;}
                file.close();
                if(auto* tab=origin_&&runtime_.open_pdf?runtime_.open_pdf(file.fileName(),origin_):nullptr) {
                    // Destroy after the native PDF document releases its file.
                    auto* cleanup=new QObject(tab);
                    connect(cleanup,&QObject::destroyed,[dir=std::move(directory_)]{});
                }
                deleteLater();
            });
        });
        request->accept();
    }
private:
    void fail(){emit runtime_.status(tr("PDF nelze otevřít: %1").arg(name_));deleteLater();}
    Runtime& runtime_;
    QPointer<QWebEnginePage> origin_;
    QUrl target_;
    QString name_;
    QTemporaryDir directory_;
    QTimer timeout_;
};

class Page final : public QWebEnginePage {
public:
    Page(Runtime& runtime, QObject* parent, const QString& local_root) : QWebEnginePage(runtime.profile(), parent), runtime_(runtime),local_root_(QFileInfo(local_root).canonicalFilePath()) {
        connect(this,&QWebEnginePage::newWindowRequested,this,[this](QWebEngineNewWindowRequest& request){
            const auto target=request.requestedUrl();
            const auto origin=[](const QUrl& u){return u.adjusted(QUrl::RemovePath|QUrl::RemoveQuery|QUrl::RemoveFragment);};
            if(request.isUserInitiated() && runtime_.open_pdf && local_root_.isEmpty() && Bookmarks::allowed_url(target)
               && target.path()=="/pdf" && origin(target)==origin(url())) {
                const auto name=QFileInfo(QUrlQuery(target).queryItemValue("p",QUrl::FullyDecoded)).fileName();
                if(name.endsWith(".pdf",Qt::CaseInsensitive) && !name.contains(QChar::Null)
                   && !name.contains(':') && !name.contains('\\')) {
                    new StoragePdf(runtime_,this,target,name);
                    return;
                }
            }
            if(runtime_.new_page)if(auto* page=runtime_.new_page())request.openIn(page);
        });
        if(local_root.isEmpty())local_root_.clear();
        if(local_root_.isEmpty())runtime.credentials()->attach(this);
        else {
            settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls,true);
            setUrlRequestInterceptor(new LocalGuideRequests(local_root_,this));
        }
    }
    bool allows_local(const QUrl& url) const {return inside_local_root(url,local_root_);}
    bool open_external(const QUrl& url) {
        if(local_root_.isEmpty()||!Bookmarks::allowed_url(url))return false;
        QTimer::singleShot(0,this,[this,url]{if(runtime_.new_page)if(auto* page=runtime_.new_page())page->setUrl(url);});
        return true;
    }
protected:
    bool acceptNavigationRequest(const QUrl& url, NavigationType type, bool main) override {
        if(!local_root_.isEmpty()) {
            if(main && open_external(url))return false;
            if(!allows_local(url) && url!=QUrl("about:blank"))return false;
        }
        // Web content cannot navigate to local files or CAD command schemes.
        else if (main && !Bookmarks::allowed_url(url) && url != QUrl("about:blank")) return false;
        return QWebEnginePage::acceptNavigationRequest(url,type,main);
    }
private:
    Runtime& runtime_;
    QString local_root_;
};
class BookmarkDialog final : public ui::PropertiesSubWindow {
public:
    BookmarkDialog(Bookmarks& store, QJsonObject original, QString folderId,
        QString name, QString url, bool folder, QWidget* owner)
        : PropertiesSubWindow(folder?(original.isEmpty()?tr("Create folder"):tr("Folder")):tr("Bookmark"),owner), store_(store), original_(std::move(original)), folder_(folder) {
        setObjectName("browserBookmarkDialog");
        set_initial_size({480,260});
        auto* form = new QFormLayout;
        name_ = new QLineEdit(name,this); name_->setObjectName("browserBookmarkName");
        url_ = new QLineEdit(url,this); url_->setObjectName("browserBookmarkUrl");
        folders_ = new QComboBox(this); folders_->setObjectName("browserBookmarkFolder");
        folders_->addItem(tr("Bookmarks"),QString{});
        for(const auto& value:store.items()) {
            const auto item=value.toObject();
            if(item.value("folder").toBool() && item.value("id")!=original_.value("id"))
                folders_->addItem(item.value("name").toString(),item.value("id").toString());
        }
        folders_->setCurrentIndex(std::max(0,folders_->findData(folderId)));
        form->addRow(tr("Name"),name_);
        if(!folder_)form->addRow(tr("Address"),url_);
        form->addRow(tr("Folder"),folders_);
        content_layout()->addLayout(form);content_layout()->addStretch();
    }
protected:
    bool submit() override {
        QString error;
        const auto url=QUrl::fromUserInput(url_->text().trimmed());
        bool ok;
        if(original_.isEmpty())ok=!store_.add(name_->text(),url,folders_->currentData().toString(),folder_,&error).isEmpty();
        else ok=store_.update(original_.value("id").toString(),name_->text(),url,folders_->currentData().toString(),&error);
        if(!ok)QMessageBox::warning(this,tr("Bookmarks"),error);
        return ok;
    }
private:
    Bookmarks& store_;QJsonObject original_;bool folder_;
    QLineEdit* name_{};QLineEdit* url_{};QComboBox* folders_{};
};
class BookmarkTree final : public QTreeWidget {
public:
    explicit BookmarkTree(QWidget* parent):QTreeWidget(parent){
        scroll_.setInterval(80);
        connect(&scroll_,&QTimer::timeout,this,[this]{
            const auto pt=viewport()->mapFromGlobal(QCursor::pos());
            if(!viewport()->rect().contains(pt))return;
            const int delta=pt.y()<16?-1:pt.y()+16>viewport()->height()?1:0;
            if(!delta)return;
            auto* bar=verticalScrollBar();
            bar->setValue(bar->value()+delta*bar->singleStep());aim(pt);
        });
    }
    std::function<void(QTreeWidgetItem*)> middle_click;
    std::function<void(const Bookmarks::Move&)> relocate;
private:
    QPoint start_;
    QString source_,parent_;
    bool dragging_{},cancelled_{};
    Bookmarks::Move pending_;
    QRect marker_;
    QTimer scroll_{this};
    static QString identity(QTreeWidgetItem* item){
        return item?item->data(0,Qt::UserRole).toString():QString{};
    }
    void reset_drag(){
        source_.clear();pending_={};marker_={};dragging_=false;
        scroll_.stop();viewport()->unsetCursor();viewport()->update();
    }
    void aim(QPoint at){
        pending_={};marker_={};
        if(viewport()->rect().contains(at)){
            auto* item=itemAt(at);
            auto* parent=item?item->parent():nullptr;
            const QRect bounds=item?visualItemRect(item):QRect{};
            const int edge=bounds.height()/4;
            const bool inside=item&&item->data(0,Qt::UserRole+1).toBool()&&
                at.y()>=bounds.top()+edge&&at.y()<=bounds.bottom()-edge;
            if(inside)parent=item;
            bool valid=identity(item)!=source_;
            for(auto* p=parent;p;p=p->parent())if(identity(p)==source_)valid=false;
            if(valid){
                const bool after=item&&at.y()>bounds.center().y();
                pending_={source_,parent_,identity(parent),inside?QString{}:identity(item),after};
                if(inside)marker_=bounds;
                else {
                    if(!item&&topLevelItemCount())item=topLevelItem(topLevelItemCount()-1);
                    const bool below=after||pending_.anchor.isEmpty();
                    if(below)while(item&&item->isExpanded()&&item->childCount())item=item->child(item->childCount()-1);
                    const int y=below?visualItemRect(item).bottom():bounds.top();
                    marker_=QRect(bounds.left(),y,viewport()->width()-bounds.left(),2);
                }
            }
        }
        viewport()->setCursor(pending_.id.isEmpty()?Qt::ForbiddenCursor:Qt::ClosedHandCursor);
        viewport()->update();
    }
protected:
    void paintEvent(QPaintEvent* event)override{
        QTreeWidget::paintEvent(event);
        if(!dragging_||marker_.isEmpty())return;
        QPainter painter(viewport());
        painter.setPen(QPen(palette().highlight().color(),2));
        if(marker_.height()==2)painter.fillRect(marker_,palette().highlight());
        else painter.drawRect(marker_.adjusted(1,1,-1,-1));
    }
    void mousePressEvent(QMouseEvent* event)override{
        reset_drag();cancelled_=false;
        if(event->button()==Qt::LeftButton){
            start_=event->position().toPoint();
            if(auto* item=itemAt(start_);item&&visualItemRect(item).contains(start_)){
                source_=identity(item);parent_=identity(item->parent());
            }
        }
        QTreeWidget::mousePressEvent(event);
    }
    void mouseMoveEvent(QMouseEvent* event)override{
        const auto at=event->position().toPoint();
        if(!source_.isEmpty()&&(event->buttons()&Qt::LeftButton)&&
           (dragging_||(at-start_).manhattanLength()>=QApplication::startDragDistance())){
            if(!dragging_){
                dragging_=true;
                scroll_.start();
            }
            aim(at);event->accept();return;
        }
        QTreeWidget::mouseMoveEvent(event);
    }
    void keyPressEvent(QKeyEvent* event)override{
        if(dragging_&&event->key()==Qt::Key_Escape){reset_drag();cancelled_=true;event->accept();return;}
        QTreeWidget::keyPressEvent(event);
    }
    void hideEvent(QHideEvent* event)override{reset_drag();QTreeWidget::hideEvent(event);}

    void mouseReleaseEvent(QMouseEvent* event) override {
        if(event->button()==Qt::LeftButton&&cancelled_){cancelled_=false;event->accept();return;}
        if(event->button()==Qt::LeftButton&&dragging_){
            aim(event->position().toPoint());
            const auto move=pending_;
            reset_drag();event->accept();
            if(!move.id.isEmpty()&&relocate)relocate(move);
            return;
        }
        source_.clear();
        if(event->button()==Qt::MiddleButton) {
            if(auto* item=itemAt(event->position().toPoint());item&&middle_click)middle_click(item);
            event->accept();return;
        }
        QTreeWidget::mouseReleaseEvent(event);
    }
};
}
Runtime::Runtime(QString directory,std::function<QString()> workingDirectory,QWidget* owner)
    :QObject(owner),bookmarks(directory,this),directory_(std::move(directory)),
    working_directory_(std::move(workingDirectory)),owner_(owner) {}
Runtime::~Runtime() {
    // File Manager widgets outlive this runtime. Retire only their web pages.
    emit closing_profile();
    // Outstanding preview pages must release their profile first.
    for(auto* child:children())if(auto* pdf=dynamic_cast<StoragePdf*>(child))delete pdf;
    delete credentials_;delete profile_;
}
Credentials* Runtime::credentials(){
    if(!credentials_)credentials_=new Credentials(directory_,preferences,owner_);
    return credentials_;
}
QWebEngineProfile* Runtime::profile() {
    if(profile_)return profile_;
    QDir().mkpath(directory_);
    // Chromium profiles must not be opened simultaneously by two processes.
    // Instance ownership is established before opening the persistent profile.
    profile_lock_=std::make_unique<QLockFile>(QDir(directory_).filePath("profile.lock"));
    if(profile_lock_->tryLock(0)) {
        profile_=new QWebEngineProfile(QStringLiteral("ZIMA-CAD"),this);
        profile_->setPersistentStoragePath(QDir(directory_).filePath("profile"));
        profile_->setCachePath(QDir(directory_).filePath("cache"));
        profile_->setPersistentCookiesPolicy(QWebEngineProfile::AllowPersistentCookies);
    } else {
        profile_=new QWebEngineProfile(this);
        emit status(tr("Another application instance uses the browser profile. This window uses temporary cookies."));
    }
    profile_->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls,false);
    profile_->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls,false);
    profile_->cookieStore()->setCookieFilter([this](const QWebEngineCookieStore::FilterRequest& request) {
        return !block_third_party_.load() || !request.thirdParty;
    });
    connect(profile_,&QWebEngineProfile::downloadRequested,this,[this](QWebEngineDownloadRequest* request) {
        if(auto* pdf=dynamic_cast<StoragePdf*>(request->page())){pdf->receive(request);return;}
        QString target=QDir(working_directory_()).filePath(QFileInfo(request->suggestedFileName()).fileName());
        // Never overwrite a file without the ordinary save chooser.
        if(preferences.ask_download_path||QFileInfo::exists(target)) {
            target=app::save_file(owner_,tr("Download"),target,tr("All files (*)"));
            if(target.isEmpty()){request->cancel();return;}
        }
        const QFileInfo file(target);
        request->setDownloadDirectory(file.absolutePath());request->setDownloadFileName(file.fileName());
        connect(request,&QWebEngineDownloadRequest::stateChanged,this,[this,request] {
            if(request->state()==QWebEngineDownloadRequest::DownloadCompleted)
                emit status(tr("Downloaded: %1").arg(QDir(request->downloadDirectory()).filePath(request->downloadFileName())));
            else if(request->state()==QWebEngineDownloadRequest::DownloadInterrupted)
                emit status(tr("Download failed. Error code: %1.").arg(static_cast<int>(request->interruptReason())));
        });
        request->accept(); emit status(tr("Downloading: %1").arg(file.fileName()));
    });
    return profile_;
}
void Runtime::configure(Preferences value){preferences=std::move(value);block_third_party_=preferences.block_third_party_cookies;emit preferences_changed();}
void Runtime::clear_cookies(){if(profile_)profile_->cookieStore()->deleteAllCookies();}
void Runtime::clear_cache(){if(profile_)profile_->clearHttpCache();}
void Runtime::show_passwords(){credentials()->show_manager();}

Tab::Tab(Runtime& runtime,QWidget* parent,const QString& local_root):QWidget(parent),runtime_(runtime) {
    setObjectName("browserTab");
    auto* layout=new QHBoxLayout(this);layout->setContentsMargins(0,0,0,0);
    auto* splitter=new QSplitter(Qt::Horizontal,this);layout->addWidget(splitter);
    auto* left=new QWidget(splitter);auto* leftLayout=new QVBoxLayout(left);
    leftLayout->setContentsMargins(0,0,0,0);leftLayout->setSpacing(0);
    auto* header=new QToolBar(left);header->setIconSize({18,18});
    header->addAction(app::resource_icon("settings"),tr("Browser settings"),this,[this]{emit settings_requested();});
    auto* add=header->addAction(app::resource_icon("new"),tr("Add bookmark or folder"));
    leftLayout->addWidget(header);
    auto* tree=new BookmarkTree(left);tree_=tree;tree->setObjectName("browserBookmarks");
    tree->setHeaderLabel(tr("Bookmarks"));tree->setIconSize({18,18});tree->setContextMenuPolicy(Qt::CustomContextMenu);
    leftLayout->addWidget(tree,1);
    auto* right=new QWidget(splitter);auto* rightLayout=new QVBoxLayout(right);
    rightLayout->setContentsMargins(0,0,0,0);rightLayout->setSpacing(0);
    auto* toolbar=new QToolBar(right);toolbar->setObjectName("browserNavigation");toolbar->setIconSize({18,18});
    auto* home=toolbar->addAction(app::resource_icon("web-home"),tr("Home"));home->setObjectName("browserHome");
    auto* back=toolbar->addAction(app::resource_icon("web-back"),tr("Back"));back->setObjectName("browserBack");
    auto* forward=toolbar->addAction(app::resource_icon("web-forward"),tr("Forward"));forward->setObjectName("browserForward");
    auto* refresh=toolbar->addAction(app::resource_icon("web-refresh"),tr("Reload"));refresh->setObjectName("browserReload");
    address_=new QLineEdit(toolbar);address_->setObjectName("browserAddress");address_->setPlaceholderText(tr("Address"));
    address_->setAccessibleName(tr("Address"));address_->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);
    toolbar->addWidget(address_);
    pin_=toolbar->addAction(app::resource_icon("web-pin"),tr("Save bookmark"));pin_->setObjectName("browserPin");pin_->setCheckable(true);
    auto* external=toolbar->addAction(app::resource_icon("export"),tr("Open page in default browser"));
    external->setObjectName("browserExternal");external->setEnabled(false);
    rightLayout->addWidget(toolbar);
    view_=new QWebEngineView(right);view_->setObjectName("browserView");view_->setPage(new Page(runtime_,view_,local_root));rightLayout->addWidget(view_,1);
    if(local_root.isEmpty())runtime_.credentials()->watch_address(view_->page(),address_);
    splitter->setStretchFactor(0,0);splitter->setStretchFactor(1,1);splitter->setSizes({280,920});
    connect(view_,&QWebEngineView::urlChanged,this,[external](const QUrl& url){external->setEnabled(Bookmarks::allowed_url(url));});
    connect(external,&QAction::triggered,this,[this]{
        const auto url=view_->url();
        if(Bookmarks::allowed_url(url)&&!QDesktopServices::openUrl(url))report(tr("Cannot open the default browser."));
    });
    connect(home,&QAction::triggered,this,[this]{navigate(home_url(runtime_.preferences));});
    connect(back,&QAction::triggered,view_,&QWebEngineView::back);
    connect(forward,&QAction::triggered,view_,&QWebEngineView::forward);
    connect(refresh,&QAction::triggered,view_,&QWebEngineView::reload);
    connect(address_,&QLineEdit::returnPressed,this,[this]{navigate(QUrl::fromUserInput(address_->text().trimmed()));});
    connect(pin_,&QAction::triggered,this,[this]{update_pin();edit_bookmark({},false,true);});
    connect(view_,&QWebEngineView::urlChanged,this,[this](const QUrl& url){address_->setText(url.toString());update_pin();});
    connect(view_,&QWebEngineView::titleChanged,this,[this]{emit title_changed();});
    const auto history=[this,back,forward]{back->setEnabled(view_->history()->canGoBack());forward->setEnabled(view_->history()->canGoForward());};
    connect(view_,&QWebEngineView::loadFinished,this,[history](bool){history();});history();
    connect(view_,&QWebEngineView::iconChanged,this,[this](const QIcon& icon){
        for(const auto& v:runtime_.bookmarks.items())if(v.toObject().value("url").toString()==url().toString())
            runtime_.bookmarks.save_icon(v.toObject().value("id").toString(),icon.pixmap(32,32).toImage());
    });
    connect(&runtime_.bookmarks,&Bookmarks::changed,this,&Tab::refresh_tree);
    connect(tree,&QTreeWidget::itemClicked,this,[this](QTreeWidgetItem* item,int){
        if(!item->data(0,Qt::UserRole+1).toBool())navigate(QUrl(item->data(0,Qt::UserRole+2).toString()));
    });
    tree->relocate=[this](const Bookmarks::Move& move){
        QString error;
        if(!runtime_.bookmarks.move(move,&error)){report(error);return;}
        for(QTreeWidgetItemIterator it(tree_);*it;++it)if((*it)->data(0,Qt::UserRole)==move.id){
            for(auto* p=(*it)->parent();p;p=p->parent())p->setExpanded(true);
            tree_->setCurrentItem(*it);tree_->scrollToItem(*it);break;
        }
    };
    tree->middle_click=[this](QTreeWidgetItem* item){
        const bool folder=item->data(0,Qt::UserRole+1).toBool();
        const auto url=QUrl(item->data(0,Qt::UserRole+2).toString());
        if(!folder&&runtime_.new_page)if(auto* page=runtime_.new_page())page->setUrl(url);
    };
    connect(add,&QAction::triggered,this,[this,header]{
        QMenu menu(this);auto* bookmark=menu.addAction(app::resource_icon("web-pin"),tr("Add bookmark"));auto* folder=menu.addAction(app::resource_icon("web-folder"),tr("Add folder"));
        const auto action=menu.exec(header->mapToGlobal(QPoint(0,header->height())));
        if(action)edit_bookmark({},action==folder,action==bookmark);
    });
    connect(tree,&QTreeWidget::customContextMenuRequested,this,[this](const QPoint& position){
        auto* item=tree_->itemAt(position);
        // exec() runs an event loop: icon/bookmark notifications may rebuild
        // either tab's Tree while this menu remains open. Retain model identity,
        // never a QTreeWidgetItem across that boundary.
        const auto id=item?item->data(0,Qt::UserRole).toString():QString{};
        const bool folder=item&&item->data(0,Qt::UserRole+1).toBool();
        QMenu menu(this);
        QAction *open=nullptr,*edit=nullptr,*remove=nullptr,*create=nullptr;
        if(item&&!folder)open=menu.addAction(app::resource_icon("new"),tr("Open in new tab"));
        if(!item||folder)create=menu.addAction(app::resource_icon("web-folder"),tr("Create folder"));
        if(item){
            edit=menu.addAction(app::resource_icon("edit"),tr("Edit bookmark"));
            remove=menu.addAction(app::resource_icon("delete"),tr("Remove"));
        }
        const auto action=menu.exec(tree_->viewport()->mapToGlobal(position));
        if(!action)return;
        if(action==create){
            edit_bookmark({},true,false,folder?id:QStringLiteral(""));
            return;
        }
        QJsonObject current;bool has_children=false;
        for(const auto& value:runtime_.bookmarks.items()) {
            const auto record=value.toObject();if(record.value("id")==id)current=record;
            if(record.value("parent")==id)has_children=true;
        }
        if(current.isEmpty())return;
        const auto current_url=QUrl(current.value("url").toString());
        if(action==open&&open&&runtime_.new_page){if(auto* page=runtime_.new_page())page->setUrl(current_url);}
        else if(action==edit)edit_bookmark(id,current.value("folder").toBool());
        else if(action==remove){
            if(has_children&&QMessageBox::question(this,tr("Remove folder"),tr("Remove this folder and all its bookmarks?"))!=QMessageBox::Yes)return;
            QString error;if(!runtime_.bookmarks.remove(id,&error))report(error);
        }
    });
    refresh_tree();
}
QWebEnginePage* Tab::page()const{return view_->page();}
QString Tab::title()const{return view_->title().isEmpty()?tr("Web browser"):view_->title();}
QIcon Tab::tab_icon()const{
    const auto icon=view_->icon();
    return icon.isNull()?app::resource_icon("web"):icon;
}
QUrl Tab::url()const{return view_->url();}
void Tab::navigate(const QUrl& value){
    auto* page=static_cast<Page*>(view_->page());
    if(page->open_external(value))return;
    if(value==QUrl("about:blank")||Bookmarks::allowed_url(value)||page->allows_local(value))view_->setUrl(value);
    else report(tr("Enter a valid HTTP or HTTPS address."));
}
void Tab::report(const QString& error){QMessageBox::warning(this,tr("Web browser"),error);}
QString Tab::selected_folder()const{
    auto* item=tree_->currentItem();if(!item)return {};
    if(!item->data(0,Qt::UserRole+1).toBool())item=item->parent();
    return item?item->data(0,Qt::UserRole).toString():QString{};
}
void Tab::edit_bookmark(QString id,bool folder,bool currentPage,QString destination){
    QJsonObject original;
    if(!id.isEmpty()) {
        for(const auto& v:runtime_.bookmarks.items())if(v.toObject().value("id")==id)original=v.toObject();
        if(original.isEmpty())return;
    }
    if(id.isEmpty()&&currentPage)for(const auto& v:runtime_.bookmarks.items())
        if(v.toObject().value("url").toString()==url().toString()){original=v.toObject();break;}
    if(!destination.isEmpty()){
        bool exists=false;
        for(const auto& v:runtime_.bookmarks.items())if(v.toObject().value("id")==destination&&v.toObject().value("folder").toBool())exists=true;
        if(!exists)return;
    }
    auto* dialog=new BookmarkDialog(runtime_.bookmarks,original,
        !original.isEmpty()?original.value("parent").toString():destination.isNull()?selected_folder():destination,
        !original.isEmpty()?original.value("name").toString():currentPage?title():QString{},
        !original.isEmpty()?original.value("url").toString():currentPage?url().toString():QString{},folder,window());
    if(currentPage) {
        const auto savedUrl=url().toString();const auto icon=view_->icon().pixmap(32,32).toImage();
        connect(dialog,&QDialog::accepted,this,[this,savedUrl,icon]{
            for(const auto& v:runtime_.bookmarks.items())if(v.toObject().value("url").toString()==savedUrl)
                runtime_.bookmarks.save_icon(v.toObject().value("id").toString(),icon);
        });
    }
    dialog->setAttribute(Qt::WA_DeleteOnClose);dialog->show();
}
void Tab::update_pin(){
    bool saved=false;for(const auto& v:runtime_.bookmarks.items())if(v.toObject().value("url").toString()==url().toString())saved=true;
    pin_->setChecked(saved);pin_->setEnabled(Bookmarks::allowed_url(url()));
}
void Tab::refresh_tree(){
    const auto selected=tree_->currentItem()?tree_->currentItem()->data(0,Qt::UserRole).toString():QString{};
    QSet<QString> expanded;for(QTreeWidgetItemIterator it(tree_);*it;++it)if((*it)->isExpanded())expanded.insert((*it)->data(0,Qt::UserRole).toString());
    tree_->clear();QMap<QString,QTreeWidgetItem*> nodes;
    const auto items=runtime_.bookmarks.items();
    for(const auto& v:items){const auto item=v.toObject();auto* node=new QTreeWidgetItem;const auto id=item.value("id").toString();
        node->setText(0,item.value("name").toString());node->setData(0,Qt::UserRole,id);
        node->setData(0,Qt::UserRole+1,item.value("folder").toBool());node->setData(0,Qt::UserRole+2,item.value("url").toString());
        node->setToolTip(0,item.value("url").toString());
        QIcon icon(QDir(runtime_.bookmarks.directory()).filePath("icons/"+id+".png"));
        node->setIcon(0,item.value("folder").toBool()?app::resource_icon("web-folder"):icon.isNull()?app::resource_icon("web"):icon);
        nodes[id]=node;
    }
    for(const auto& v:items){const auto item=v.toObject();auto* node=nodes.value(item.value("id").toString());
        if(auto* parent=nodes.value(item.value("parent").toString()))parent->addChild(node);else tree_->addTopLevelItem(node);
    }
    // A child may precede its parent in the stored order after a move.
    for(const auto& v:items){const auto item=v.toObject();auto* node=nodes.value(item.value("id").toString());
        node->setExpanded(expanded.contains(item.value("id").toString()));
        if(item.value("id")==selected)tree_->setCurrentItem(node);
    }
    update_pin();
}
} // namespace zima::browser
