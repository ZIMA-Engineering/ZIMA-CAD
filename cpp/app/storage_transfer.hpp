#pragma once

#include "application_settings.hpp"
#include "file_manager_tab.hpp"
#include "resource_icon.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QTimer>
#include <QToolTip>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace zima::app {

inline QString storage_client_path() {
    QString name=QStringLiteral("zima-storage");
#ifdef Q_OS_WIN
    name+=QStringLiteral(".exe");
#endif
    return QDir(QCoreApplication::applicationDirPath()).filePath(name);
}

inline void copy_storage_link(QWidget* owner, QJsonObject request) {
    // A slow response must not overwrite a subsequent copy operation.
    auto* clipboard=QApplication::clipboard();
    auto* job=new QProcess(owner);
    auto* app=QCoreApplication::instance();
    const auto serial=app->property("storageLinkRequest").toULongLong()+1;
    app->setProperty("storageLinkRequest",serial);
    QObject::connect(clipboard,&QClipboard::dataChanged,job,[job]{job->setProperty("superseded",true);});
    request.insert("LinkOnly",true);
    QObject::connect(job,&QProcess::started,job,[job,request]{
        job->write(QJsonDocument(request).toJson(QJsonDocument::Compact));
        job->closeWriteChannel();
    });
    const auto finish=[job,app,serial,clipboard](bool success){
        job->deleteLater();
        if(job->property("superseded").toBool() || app->property("storageLinkRequest").toULongLong()!=serial)return;
        const auto error=job->readAllStandardError().trimmed();
        const auto text=QJsonDocument::fromJson(job->readAllStandardOutput()).object()["Link"].toString();
        const QUrl url(text,QUrl::StrictMode);
        QString message;
        if(success && url.isValid() && !url.host().isEmpty() && url.userInfo().isEmpty()
           && (url.scheme()=="https" || (url.scheme()=="http" && url.host()=="127.0.0.1"))
           && url.fragment().startsWith("item=")){
            clipboard->setText(text);
            message=QObject::tr("STORAGE link copied.");
        }else if(error=="http 404" || error=="folder"){
            message=QObject::tr("Item unavailable on STORAGE. Check the folder upload.");
        }else if(error=="pair"){
            message=QObject::tr("Pair this source using Upload to STORAGE first.");
        }else if(error=="credentials"){
            message=QObject::tr("Cannot access the system credential store.");
        }else if(job->error()==QProcess::FailedToStart){
            message=QObject::tr("Cannot start the STORAGE client.");
        }else{
            message=QObject::tr("Could not copy the STORAGE link.");
        }
        QToolTip::showText(QCursor::pos(),message);
    };
    QObject::connect(job,&QProcess::errorOccurred,job,[finish](auto error){
        if(error==QProcess::FailedToStart)finish(false);
    });
    QObject::connect(job,&QProcess::finished,job,[finish](int code,QProcess::ExitStatus status){
        finish(code==0 && status==QProcess::NormalExit);
    });
    QTimer::singleShot(20000,job,[job]{if(job->state()!=QProcess::NotRunning)job->kill();});
    job->start(storage_client_path(),{"client"});
}

class StorageSkippedList final : public QWidget {
    QPushButton* toggle_;
    QLineEdit* filter_;
    QTreeWidget* list_;
    QJsonArray entries_;

    // Enter while inspecting exclusions must never invoke the dialog's default upload.
    bool eventFilter(QObject* object,QEvent* event) override {
        if(event->type()==QEvent::KeyPress){
            const auto key=static_cast<QKeyEvent*>(event)->key();
            if(key==Qt::Key_Return||key==Qt::Key_Enter){
                if(object==toggle_)toggle_->click();
                return true;
            }
        }
        return QWidget::eventFilter(object,event);
    }

    static QString reason(const QString& code) {
        if(code=="newer")return tr("Local file is newer or has the same date");
        if(code=="source")return tr("Separate data source");
        if(code=="special")return tr("Link or non-regular file");
        if(code=="path")return tr("Invalid or overly long path");
        if(code=="trailing")return tr("Name ends in a space or period");
        if(code=="hidden")return tr("Name starts with a dot");
        if(code=="temporary")return tr("Temporary file");
        if(code=="index")return tr("Unsupported item in 0000-index");
        return tr("Protected or system file");
    }
    void populate() {
        for(const auto& entry:entries_){
            const auto item=entry.toObject();
            const auto path=QDir::toNativeSeparators(item["Path"].toString());
            const auto why=reason(item["Reason"].toString());
            auto* row=new QTreeWidgetItem(list_,{path,item["Directory"].toBool()?tr("Entire folder: %1").arg(why):why});
            row->setToolTip(0,QStringLiteral("<qt>%1</qt>").arg(path.toHtmlEscaped()));
            row->setToolTip(1,row->text(1));
        }
        entries_={};
    }
public:
    explicit StorageSkippedList(QWidget* parent):QWidget(parent) {
        auto* layout=new QVBoxLayout(this);
        layout->setContentsMargins(0,0,0,0);
        toggle_=new QPushButton(tr("Show skipped items"),this);
        toggle_->setCheckable(true);
        toggle_->setAutoDefault(false);
        layout->addWidget(toggle_,0,Qt::AlignLeft);
        filter_=new QLineEdit(this);
        filter_->setPlaceholderText(tr("Filtrovat…"));
        filter_->setClearButtonEnabled(true);
        layout->addWidget(filter_);
        list_=new QTreeWidget(this);
        list_->setHeaderLabels({tr("Cesta"),tr("Reason")});
        list_->setRootIsDecorated(false);
        list_->setUniformRowHeights(true);
        list_->setAlternatingRowColors(true);
        list_->setTextElideMode(Qt::ElideLeft);
        list_->header()->setStretchLastSection(false);
        list_->header()->setSectionResizeMode(0,QHeaderView::Stretch);
        list_->header()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
        layout->addWidget(list_,1);
        toggle_->installEventFilter(this);
        filter_->installEventFilter(this);
        list_->installEventFilter(this);
        connect(toggle_,&QPushButton::toggled,this,[this](bool show){
            if(show&&!entries_.isEmpty())populate();
            toggle_->setText(show?tr("Hide skipped items"):tr("Show skipped items"));
            filter_->setVisible(show);
            list_->setVisible(show);
            if(show)filter_->setFocus();
        });
        connect(filter_,&QLineEdit::textChanged,this,[this](const QString& text){
            for(int i=0;i<list_->topLevelItemCount();++i){
                auto* item=list_->topLevelItem(i);
                item->setHidden(!item->text(0).contains(text,Qt::CaseInsensitive)&&
                                !item->text(1).contains(text,Qt::CaseInsensitive));
            }
        });
        filter_->hide();
        list_->hide();
        hide();
    }
    void reset(const QJsonArray& entries) {
        toggle_->setChecked(false);
        list_->clear();
        filter_->clear();
        entries_=entries;
        setVisible(!entries_.isEmpty());
    }
};

// Keep only the recent local activity. Coalesce UI updates on large plans
// without delaying error handling, cancellation or the confirmation step.
class StorageActivity final : public QPlainTextEdit {
    static constexpr int limit=160;
    QStringList pending_;
    QTimer timer_;
    QString last_path_;
    QString phase_;
public:
    explicit StorageActivity(QWidget* parent):QPlainTextEdit(parent) {
        setReadOnly(true);
        setMaximumBlockCount(limit);
        setLineWrapMode(QPlainTextEdit::NoWrap);
        setTabChangesFocus(true);
        timer_.setSingleShot(true);
        connect(&timer_,&QTimer::timeout,this,&StorageActivity::flush);
        hide();
    }
    QSize sizeHint() const override {
        return {320,6*fontMetrics().lineSpacing()+16};
    }
    void reset() {
        timer_.stop();
        pending_.clear();last_path_.clear();phase_.clear();
        clear();hide();
    }
    void flush() {
        timer_.stop();
        if(pending_.isEmpty())return;
        show();
        appendPlainText(pending_.join('\n'));
        pending_.clear();
    }
    void record(const QJsonObject& item) {
        const auto phase=item["Phase"].toString();
        const auto path=QDir::toNativeSeparators(item["Path"].toString());
        const int index=item["Index"].toInt(),total=item["Total"].toInt();
        if(path.isEmpty()||index<1||total<0||(total&&index>total))return;
        QString action;
        if(phase=="check")action=tr("Checking %1");
        else if(phase=="folder")action=tr("Creating folder %1");
        else if(phase=="upload")action=tr("Uploading %1");
        else if(phase=="download")action=tr("Downloading %1");
        else return;
        const auto number=total?QString::number(index)+"/"+QString::number(total):QString::number(index);
        auto line=number+"   "+action.arg(path);
        const auto bytes=item["Offset"].toInteger(),size=item["Size"].toInteger();
        if(size>0&&bytes>0&&bytes<=size)
            line+="   ("+locale().formattedDataSize(bytes)+" / "+locale().formattedDataSize(size)+")";
        if(!pending_.isEmpty()&&phase_==phase&&last_path_==path)pending_.removeLast();
        if(pending_.size()>=limit)pending_.removeFirst();
        pending_.append(line);
        phase_=phase;last_path_=path;
        if(!timer_.isActive())timer_.start(80);
    }
};

class StorageTransfer final : public ui::PropertiesSubWindow {
    QProcess process_;
    QJsonObject request_;
    QLabel* status_;
    QLineEdit* code_;
    StorageSkippedList* skipped_;
    StorageActivity* activity_;
    QByteArray error_;
    bool running_{};
    bool complete_{};
    const bool downloading_;

    void ready(const QString& text,bool allow=true) {
        running_=false;
        status_->setText(text);
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(allow);
    }
    QString progress() const {
        if(!request_.contains("Fingerprint"))return tr("Checking files…");
        return downloading_?tr("Downloading from STORAGE…"):tr("Publishing to STORAGE…");
    }
    void read_status() {
        while(process_.canReadLine()){
            const auto line=process_.readLine().trimmed();
            if(line=="retry")status_->setText(tr("Connection interrupted. Retrying automatically…"));
            else if(line=="resumed")status_->setText(progress());
            else if(line.startsWith("progress ")) {
                const auto item=QJsonDocument::fromJson(line.mid(9)).object();
                if(item["Phase"]!="check")status_->setText(progress());
                activity_->record(item);
            } else error_=line;
        }
    }
    void run() {
        running_=true;
        error_.clear();
        activity_->reset();
        if(!request_.contains("Fingerprint"))skipped_->reset({});
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(false);
        status_->setText(tr("Checking files…"));
        process_.start(storage_client_path(),{"client"});
    }
    void finished(int exit,QProcess::ExitStatus result) {
        read_status();
        activity_->flush();
        const auto error=error_+process_.readAllStandardError().trimmed();
        const auto data=QJsonDocument::fromJson(process_.readAllStandardOutput()).object();
        if(result!=QProcess::NormalExit||exit!=0||data["Fingerprint"].toString().isEmpty()){
            request_.remove("Fingerprint");
            if(downloading_ && error=="download-denied"){
                ready(tr("Downloads are not enabled for this paired device."),false);
            }else if(downloading_ && error=="pair"){
                ready(tr("Pair this source using Upload to STORAGE first."),false);
            }else if(downloading_ && error=="absent"){
                ready(tr("Item unavailable on STORAGE. Check the folder upload."),false);
            }else if(downloading_ && (error=="protected" || error=="write")){
                ready(tr("Cannot write to the local folder. Check protection, permissions and free space."),false);
            }else if(error=="pair"){
                code_->show();code_->setFocus();
                ready(tr("Enter a new one-time code from STORAGE administration."));
            }else if(error=="credentials"){
                ready(tr("Cannot access the system credential store."),false);
            }else if(error=="http 507")ready(tr("Insufficient space on the STORAGE server."),false);
            else if(error=="changed"||error=="http 409")ready(downloading_?tr("Files changed. Press OK to compare again."):tr("Files changed. Press OK to review the new upload plan."));
            else ready(tr("Transfer interrupted. Press OK to check the files again."));
            return;
        }
        code_->hide();
        if(request_.contains("Fingerprint")){
            complete_=true;ready(downloading_?tr("Download complete."):tr("Upload complete."));return;
        }
        complete_=data["New"].toInt()+data["Changed"].toInt()+data["Folders"].toInt()==0;
        skipped_->reset(data["SkippedItems"].toArray());
        const auto resumed=data["ResumedBytes"].toInteger();
        request_.insert("Fingerprint",data["Fingerprint"]);
        if(downloading_){
            ready(tr("New folders: %1").arg(data["Folders"].toInt())+"\n"+
                  tr("Source: %1 / %2\nMissing: %3 · Older local files: %4 · Identical: %5 · Skipped: %6\nDownload: %7 bytes")
                  .arg(data["Name"].toString(),request_["WholeSource"].toBool()?tr("Entire source"):data["Folder"].toString(),
                       QString::number(data["New"].toInt()),QString::number(data["Changed"].toInt()),
                       QString::number(data["Same"].toInt()),QString::number(data["Skipped"].toInt()),
                       QString::number(data["Bytes"].toInteger()))+"\n"+
                  (complete_?tr("No files to download."):tr("Press OK to add missing files and replace older local files. No files will be deleted.")));
            return;
        }
        ready(tr("New folders: %1").arg(data["Folders"].toInt())+"\n"+tr("Destination: %1 / %2\nPublisher: %3\nNew: %4 · Changed: %5 · Identical: %6 · Skipped: %7\nUpload: %8 bytes")
              .arg(data["Name"].toString(),request_["WholeSource"].toBool()?tr("Entire source"):data["Folder"].toString(),data["Identity"].toString(),
                   QString::number(data["New"].toInt()),QString::number(data["Changed"].toInt()),
                   QString::number(data["Same"].toInt()),QString::number(data["Skipped"].toInt()),
                   QString::number(data["Bytes"].toInteger()-resumed))+"\n"+
              (resumed>0?tr("Already transferred: %1 bytes. Upload will resume.").arg(resumed)+"\n":QString{})+
              (complete_?tr("No files to upload."):tr("Press OK to publish. No files will be deleted.")));
    }
    bool submit() override {
        if(complete_)return true;
        if(!running_&&(!code_->isVisible()||!code_->text().trimmed().isEmpty()))run();
        return false;
    }
public:
    StorageTransfer(QWidget* owner,const FileManagerSource& source,const StorageIdentity& identity,
                    const QString& folder,QJsonArray exclude,bool whole_source,bool download=false)
        :PropertiesSubWindow(download?tr("Download from STORAGE…"):tr("Upload to STORAGE…"),owner),downloading_(download) {
        setAttribute(Qt::WA_DeleteOnClose);
        setProperty("expandBottomTable",true);
        const auto root=QFileInfo(source.resolved_path).canonicalFilePath();
        request_={{"Root",root},{"Folder",folder},{"Source",source.id},{"Identity",identity.id},{"Exclude",exclude},{"WholeSource",whole_source},{"Details",true},{"Progress",true},{"Download",download}};
        auto* local=new QLabel(this);local->setTextFormat(Qt::PlainText);local->setWordWrap(true);
        local->setText(identity.name+" · "+identity.company+"\n"+(whole_source?tr("Entire source")+" · ":QString{})+
                       source.name+" · "+QDir::toNativeSeparators(folder));
        local->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);
        content_layout()->addWidget(local);
        status_=new QLabel(this);status_->setTextFormat(Qt::PlainText);status_->setWordWrap(true);
        status_->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);
        content_layout()->addWidget(status_);
        code_=new QLineEdit(this);code_->setEchoMode(QLineEdit::Password);code_->hide();
        content_layout()->addWidget(code_);
        skipped_=new StorageSkippedList(this);
        content_layout()->addWidget(skipped_);
        activity_=new StorageActivity(this);
        content_layout()->addWidget(activity_,1);
        process_.setReadChannel(QProcess::StandardError);
        connect(&process_,&QProcess::readyReadStandardError,this,&StorageTransfer::read_status);
        connect(&process_,&QProcess::errorOccurred,this,[this](auto error){
            if(error==QProcess::FailedToStart)ready(tr("Cannot start the STORAGE client."),false);
        });
        connect(&process_,&QProcess::started,this,[this]{
            auto data=request_;
            if(!code_->text().isEmpty())data.insert("Code",code_->text().trimmed());
            code_->clear();code_->hide();
            process_.write(QJsonDocument(data).toJson(QJsonDocument::Compact));
            process_.closeWriteChannel();
        });
        connect(&process_,&QProcess::finished,this,&StorageTransfer::finished);
        set_initial_size({740,300});run();
    }
    ~StorageTransfer() override {
        process_.disconnect(this);
        if(process_.state()!=QProcess::NotRunning){process_.kill();process_.waitForFinished(2000);}
    }
};

inline void add_storage_action(QMenu& menu,FileManagerTab* owner,const ApplicationSettings& settings,
                               const FileManagerSource* source,const QString& path,bool whole_source=false){
    if(!source||!source->storage||source->storage_identity.isEmpty())return;
    const auto folder=QFileInfo(path).canonicalFilePath();
    const auto root=QFileInfo(source->resolved_path).canonicalFilePath();
    if(root.isEmpty()||folder.isEmpty()||whole_source!=(QDir(root)==QDir(folder)))return;
    for(const auto& id:settings.file_manager.identities){
        if(id.id!=source->storage_identity)continue;
        QJsonArray exclude;
        for(const auto& other:settings.file_manager.sources){
            if(&other==source)continue;
            const auto nested=QFileInfo(other.resolved_path).canonicalFilePath();
            if(nested.isEmpty())continue;
            const auto rel=QDir(root).relativeFilePath(nested);
            if(rel!="."&&rel!=".."&&!rel.startsWith("../")&&!QDir::isAbsolutePath(rel))exclude.append(rel);
        }
        if(QFileInfo(folder).isDir()){
            auto* action=menu.addAction(resource_icon("storage-upload"),QObject::tr("Upload to STORAGE…"));
            action->setObjectName("fileManagerStorageUpload");
            QObject::connect(action,&QAction::triggered,owner,[owner,src=*source,id,folder,exclude,whole_source]{
                (new StorageTransfer(owner->window(),src,id,folder,exclude,whole_source))->show();
            });
            auto* download=menu.addAction(resource_icon("storage-download"),QObject::tr("Download from STORAGE…"));
            download->setObjectName("fileManagerStorageDownload");
            download->setEnabled(!source->read_only && file_manager_can_write(settings,owner->working_directory(),folder,true));
            QObject::connect(download,&QAction::triggered,owner,[owner,src=*source,id,folder,exclude,whole_source]{
                auto* dialog=new StorageTransfer(owner->window(),src,id,folder,exclude,whole_source,true);
                QObject::connect(dialog,&QDialog::finished,owner,[owner]{owner->refresh_contents();});
                dialog->show();
            });
        }
        auto* copy=menu.addAction(resource_icon("storage-link"),QObject::tr("Copy STORAGE link"));
        copy->setObjectName("fileManagerStorageCopyLink");
        const QJsonObject request{{"Root",root},{"Folder",folder},{"Source",source->id},{"Identity",id.id},{"Exclude",exclude},{"WholeSource",whole_source}};
        QObject::connect(copy,&QAction::triggered,owner,[owner,request]{
            copy_storage_link(owner,request);
        });
        return;
    }
}

} // namespace zima::app
