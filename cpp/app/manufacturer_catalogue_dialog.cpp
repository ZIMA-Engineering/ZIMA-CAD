#include "manufacturer_catalogue.hpp"
#include "resource_icon.hpp"
#include <zima/ui/background_task.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QHeaderView>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QPushButton>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace zima::app::manufacturers {
namespace {
constexpr int maxSize = 2 * 1024 * 1024;
const QUrl endpoint("https://raw.githubusercontent.com/ZIMA-Engineering/ZIMA-CAD/main/catalogues/manufacturers.json");

QByteArray readSmall(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size()>maxSize) return {};
    return f.read(maxSize);
}

class Browser final : public ui::PropertiesSubWindow {
    QString root_, dir_, language_;
    Action action_;
    Writable writable_;
    std::function<void()> changed_;
    Catalogue catalogue_;
    QTreeWidget* tree_;
    QLabel* status_;
    QLineEdit* search_;
    QPushButton* ok_;
    QString cache_;
    QByteArray cached_;
    bool online_{};
    QNetworkAccessManager network_;
    void load() {
        cache_ = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/manufacturer-catalogue/index";
        cached_ = readSmall(cache_);
        QNetworkRequest request(endpoint);
        request.setTransferTimeout(12000);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
        const auto etag=readSmall(cache_+".etag");
        if (!cached_.isEmpty() && etag.size()<200 && etag.startsWith('"') && etag.endsWith('"') &&
            !etag.contains('\n') && !etag.contains('\r'))
            request.setRawHeader("If-None-Match",etag);
        auto* reply = network_.get(request);
        reply->setReadBufferSize(maxSize+1);
        connect(reply,&QNetworkReply::readyRead,reply,[reply]{
            if (reply->bytesAvailable()>maxSize) reply->abort();
        });
        connect(reply,&QNetworkReply::finished,this,[this,reply]{
            reply->deleteLater();
            if (!isVisible()) return;
            const auto code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const auto data = code==304 ? cached_ : reply->read(maxSize+1);
            bool online = false;
            if (reply->error()==QNetworkReply::NoError && (code==200 || code==304)) {
                try {
                    catalogue_ = verifiedCatalogue(data);
                    online = true;
                } catch (const std::exception&) {
                    status_->setText(tr("The catalogue or folder is invalid or has changed."));
                    return;
                }
                if (code==200 && QDir().mkpath(QFileInfo(cache_).absolutePath())) {
                    const auto store = [](const QString& name,const QByteArray& value){
                        QSaveFile f(name);
                        return f.open(QIODevice::WriteOnly) && f.write(value)==value.size() && f.commit();
                    };
                    if (store(cache_,data)) store(cache_+".etag",reply->rawHeader("ETag"));
                }
            }
            if (!online) {
                if (action_!=Action::Add) {status_->setText(tr("Cannot check for updates. Try again online."));return;}
                try {catalogue_=verifiedCatalogue(cached_);}
                catch (const std::exception&) {
                    try {catalogue_=verifiedCatalogue(readSmall(":/zima/manufacturers.json"));}
                    catch (const std::exception&) {status_->setText(tr("The catalogue or folder is invalid or has changed."));return;}
                }
            }
            present(online);
        });
    }

    void present(bool online) {
        online_=online;
        const auto root=root_,dir=dir_;
        const auto action=action_;
        const auto entries=catalogue_;
        using Local=QPair<QString,QJsonObject>;
        QVector<Local> installed;
        try {
            installed=ui::run_background_task([root,dir,action]{
                QVector<Local> records;
                const auto folders = action==Action::UpdateFolder ? QStringList{dir} : installedFolders(root);
                for (const auto& path : folders) {
                    const QFileInfo f(QDir(path).filePath(recordPath));
                    if (f.isSymLink() || f.isJunction()) continue;
                    const auto state=QJsonDocument::fromJson(readSmall(f.filePath())).object();
                    if (state["schema"].toInt()==1) records.append({path,state});
                }
                return records;
            });
        } catch (const std::exception& e) {status_->setText(QString::fromUtf8(e.what()));return;}
        QMap<QString,QTreeWidgetItem*> categories;
        for (int i=0;i<entries.size();++i) {
            const auto& entry=entries[i];
            const auto name=entry.labels[language_].toString(entry.labels["en"].toString());
            const auto state=entry.record();
            QStringList matches;
            for (const auto& local:installed)
                if (local.second["id"].toString()==entry.id &&
                        (action==Action::Add || local.second["revision"]!=state["revision"]))
                    matches.append(local.first);
            if (action==Action::Add) {
                auto* item=entry.parent.isEmpty() ? new QTreeWidgetItem(tree_) :
                    new QTreeWidgetItem(categories.value(entry.parent));
                if (entry.parent.isEmpty()) categories.insert(entry.id,item);
                QPixmap pixmap;
                if (!entry.icon.isEmpty()) pixmap.loadFromData(entry.icon,"PNG");
                item->setIcon(0,pixmap.isNull()?resource_icon("web-folder"):QIcon(pixmap));
                item->setText(0,name);
                item->setText(1,entry.url);
                item->setData(0,Qt::UserRole,i);
                item->setToolTip(0,entry.directory);
                if (!matches.isEmpty()) item->setText(2,tr("Already added"));
                if (!entry.package.isEmpty()) {
                    const auto summary=tr("%1 parts · %2 MB").arg(entry.package["parts"].toInt())
                        .arg((entry.package["size"].toInt()+999999)/1000000);
                    item->setText(2,summary);
                    item->setToolTip(2,entry.package["asset"].toString());
                }
            }
            if (action==Action::Add) continue;
            for (const auto& target : matches) {
                auto* update=new QTreeWidgetItem(tree_);
                update->setText(0,name);
                update->setText(1,QDir::toNativeSeparators(target));
                update->setToolTip(1,update->text(1));
                update->setData(0,Qt::UserRole,i);
                update->setData(1,Qt::UserRole,target);
                update->setCheckState(0,Qt::Checked);
            }
        }
        tree_->header()->setSectionResizeMode(2,QHeaderView::ResizeToContents);
        search_->setEnabled(true);
        if (action==Action::Add) {
            status_->setText(online ? tr("Select a folder to add with its contents.") :
                                     tr("Offline. Showing the saved catalogue."));
        } else {
            const bool any=tree_->topLevelItemCount()>0;
            status_->setText(any?tr("Update the checked folders."):
                                 tr("No catalogue updates found."));
            ok_->setEnabled(any);
        }
        if(online && tree_->topLevelItemCount()>0)
            status_->setText(status_->text()+"\n"+tr("Newer catalogue parts overwrite edited originals without a backup. Your own added files are kept."));
    }
public:
    Browser(QWidget* owner,QString root,QString dir,QString language,Action action,
            Writable writable,std::function<void()> changed)
        : PropertiesSubWindow(action==Action::Add?tr("Add from catalogue…"):tr("Check for updates…"),owner),
          root_(std::move(root)), dir_(std::move(dir)), language_(std::move(language)), action_(action),
          writable_(std::move(writable)),changed_(std::move(changed)) {
        setObjectName("manufacturerCatalogue");
        setProperty("expandBottomTable",true);
        auto* location = new QLabel(QDir::toNativeSeparators(dir_),this);
        location->setTextFormat(Qt::PlainText);
        location->setWordWrap(true);
        content_layout()->addWidget(location);
        status_=new QLabel(tr("Loading catalogue…"),this);
        status_->setTextFormat(Qt::PlainText);
        status_->setWordWrap(true);
        content_layout()->addWidget(status_);
        search_=new QLineEdit(this);
        search_->setPlaceholderText(tr("Filter catalogue…"));
        search_->setEnabled(false);
        content_layout()->addWidget(search_);
        tree_=new QTreeWidget(this);
        tree_->setObjectName("manufacturerCatalogueTree");
        tree_->setHeaderLabels({tr("Folder"),action_==Action::Add?tr("Website address"):tr("Local folder"),tr("Status")});
        tree_->header()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
        tree_->header()->setSectionResizeMode(1,QHeaderView::Stretch);
        tree_->setColumnHidden(2,action_!=Action::Add);
        tree_->setMinimumHeight(200);
        content_layout()->addWidget(tree_,1);
        ok_=buttons()->button(QDialogButtonBox::Ok);
        ok_->setEnabled(false);
        connect(tree_,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem* item){
            if (action_==Action::Add) ok_->setEnabled(item && !item->isHidden());
        });
        connect(search_,&QLineEdit::textChanged,this,[this](const QString& filter){
            const auto match=[&](QTreeWidgetItem* item){
                return item->text(0).contains(filter,Qt::CaseInsensitive) || item->text(1).contains(filter,Qt::CaseInsensitive);
            };
            for (int i=0;i<tree_->topLevelItemCount();++i) {
                auto* item=tree_->topLevelItem(i);
                const bool parentMatch=match(item);
                bool visible=parentMatch;
                for (int j=0;j<item->childCount();++j) {
                    auto* child=item->child(j);
                    child->setHidden(!parentMatch && !match(child));
                    visible |= !child->isHidden();
                }
                item->setHidden(!visible);
                if (!filter.isEmpty() && visible) item->setExpanded(true);
            }
            if (action_==Action::Add && tree_->currentItem() && tree_->currentItem()->isHidden())
                tree_->setCurrentItem(nullptr);
        });
        set_initial_size({820,550});
        load();
    }

    bool submit() override {
        try {
            const auto root=root_,dir=dir_;
            const auto canWrite=writable_;
            if (action_==Action::Add) {
                const auto* item=tree_->currentItem();
                if (!item || item->isHidden()) return false;
                const auto entries=catalogue_;
                const auto entry=entries.at(item->data(0,Qt::UserRole).toInt());
                const auto target=QDir(dir).filePath(entry.directory);
                const bool update=!entry.package.isEmpty() && QFileInfo::exists(QDir(target).filePath(recordPath));
                if(update&&!online_) {
                    status_->setText(tr("Cannot check for updates. Try again online."));
                    return false;
                }
                for(const auto& child:entries)
                    if((child.id==entry.id || child.parent==entry.id) && !child.package.isEmpty())
                        status_->setText(tr("Downloading and verifying parts…"));
                ui::run_background_task([=]{
                    if(update)
                        updateFolder(root,target,entry,canWrite);
                    else
                        importFolder(root,dir,entries,entry.id,canWrite);
                });
            } else {
                for (int i=0;i<tree_->topLevelItemCount();++i) {
                    auto* item=tree_->topLevelItem(i);
                    if (item->checkState(0)!=Qt::Checked || item->isHidden()) continue;
                    const auto path=item->data(1,Qt::UserRole).toString();
                    const auto entry=catalogue_.at(item->data(0,Qt::UserRole).toInt());
                    if(!entry.package.isEmpty())status_->setText(tr("Downloading and verifying parts…"));
                    ui::run_background_task([=]{updateFolder(root,path,entry,canWrite);});
                    item->setCheckState(0,Qt::Unchecked);
                }
            }
            changed_();
            return true;
        } catch(const std::exception& e) {
            show_submission_error(QString::fromUtf8(e.what()));
            return false;
        }
    }
};
} // namespace

void openBrowser(QWidget* owner,QWidget* tab,const QString& root,const QString& directory,
                 const QString& language,Action action,Writable writable,std::function<void()> changed) {
    auto* browser = new Browser(owner,root,directory,language,action,std::move(writable),std::move(changed));
    browser->setAttribute(Qt::WA_DeleteOnClose);
    QObject::connect(tab,&QObject::destroyed,browser,&QDialog::reject);
    browser->show();
}
} // namespace zima::app::manufacturers
