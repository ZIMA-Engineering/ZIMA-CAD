#pragma once

#include "application_settings.hpp"
#include "resource_icon.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QProcess>
#include <QPushButton>
#include <QTimer>
#include <QToolTip>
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

class StorageTransfer final : public ui::PropertiesSubWindow {
    QProcess process_;
    QJsonObject request_;
    QLabel* status_;
    QLineEdit* code_;
    bool running_{};
    bool complete_{};

    void ready(const QString& text,bool allow=true) {
        running_=false;
        status_->setText(text);
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(allow);
    }
    void run() {
        running_=true;
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(false);
        status_->setText(request_.contains("Fingerprint")?tr("Publishing to STORAGE…"):tr("Checking files…"));
        process_.start(storage_client_path(),{"client"});
    }
    void finished(int exit,QProcess::ExitStatus result) {
        const auto error=process_.readAllStandardError().trimmed();
        const auto data=QJsonDocument::fromJson(process_.readAllStandardOutput()).object();
        if(result!=QProcess::NormalExit||exit!=0||data["Fingerprint"].toString().isEmpty()){
            request_.remove("Fingerprint");
            if(error=="pair"){
                code_->show();code_->setFocus();
                ready(tr("Enter a new one-time code from STORAGE administration."));
            }else if(error=="credentials"){
                ready(tr("Cannot access the system credential store."),false);
            }else if(error=="http 507")ready(tr("Insufficient space on the STORAGE server."),false);
            else ready(tr("Transfer interrupted. Press OK to check the files again."));
            return;
        }
        code_->hide();
        if(request_.contains("Fingerprint")){
            complete_=true;ready(tr("Upload complete."));return;
        }
        complete_=data["New"].toInt()+data["Changed"].toInt()+data["Folders"].toInt()==0;
        request_.insert("Fingerprint",data["Fingerprint"]);
        ready(tr("New folders: %1").arg(data["Folders"].toInt())+"\n"+tr("Destination: %1 / %2\nPublisher: %3\nNew: %4 · Changed: %5 · Identical: %6 · Skipped: %7\nUpload: %8 bytes")
              .arg(data["Name"].toString(),request_["WholeSource"].toBool()?tr("Entire source"):data["Folder"].toString(),data["Identity"].toString(),
                   QString::number(data["New"].toInt()),QString::number(data["Changed"].toInt()),
                   QString::number(data["Same"].toInt()),QString::number(data["Skipped"].toInt()),
                   QString::number(data["Bytes"].toInteger()))+"\n"+
              (complete_?tr("No files to upload."):tr("Press OK to publish. No files will be deleted.")));
    }
    bool submit() override {
        if(complete_)return true;
        if(!running_&&(!code_->isVisible()||!code_->text().trimmed().isEmpty()))run();
        return false;
    }
public:
    StorageTransfer(QWidget* owner,const FileManagerSource& source,const StorageIdentity& identity,
                    const QString& folder,QJsonArray exclude,bool whole_source)
        :PropertiesSubWindow(tr("Upload to STORAGE…"),owner) {
        setAttribute(Qt::WA_DeleteOnClose);
        const auto root=QFileInfo(source.resolved_path).canonicalFilePath();
        request_={{"Root",root},{"Folder",folder},{"Source",source.id},{"Identity",identity.id},{"Exclude",exclude},{"WholeSource",whole_source}};
        auto* local=new QLabel(this);local->setTextFormat(Qt::PlainText);local->setWordWrap(true);
        local->setText(identity.name+" · "+identity.company+"\n"+(whole_source?tr("Entire source")+" · ":QString{})+
                       source.name+" · "+QDir::toNativeSeparators(folder));
        content_layout()->addWidget(local);
        status_=new QLabel(this);status_->setTextFormat(Qt::PlainText);status_->setWordWrap(true);
        content_layout()->addWidget(status_);
        code_=new QLineEdit(this);code_->setEchoMode(QLineEdit::Password);code_->hide();
        content_layout()->addWidget(code_);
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
        set_initial_size({580,300});run();
    }
    ~StorageTransfer() override {
        process_.disconnect(this);
        if(process_.state()!=QProcess::NotRunning){process_.kill();process_.waitForFinished(2000);}
    }
};

inline void add_storage_action(QMenu& menu,QWidget* owner,const ApplicationSettings& settings,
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
