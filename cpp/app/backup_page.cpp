#include "backup_page.hpp"
#include "application_settings.hpp"
#include "file_dialog.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <zima/ui/reference_cell.hpp>

#include <algorithm>
#include <memory>
#include <QCoreApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QThread>
#include <QUrl>

namespace zima::app {
namespace {
QString helper(const QString& name) {
    auto path = QCoreApplication::applicationDirPath() + "/" + name;
#ifdef Q_OS_WIN
    path += ".exe";
#endif
    return path;
}

bool sftp(const QString& type) { return type == "sftp" || type == "sftp-copy"; }
bool remote(const QString& type) { return sftp(type) || type == "webdav"; }

QString sftp_known_hosts() {
#ifdef Q_OS_WIN
    // Native OpenSSH uses the process profile; Qt may return the login profile
    // of the desktop even when the process runs under an isolated profile.
    const auto profile = qEnvironmentVariable("USERPROFILE");
    if (QDir::isAbsolutePath(profile)) return QDir(profile).filePath(".ssh/known_hosts");
#endif
    return QDir::home().filePath(".ssh/known_hosts");
}

bool valid_target(const QJsonObject& target) {
    const auto type = target["type"].toString();
    const auto path = target["path"].toString().trimmed();
    if (target["name"].toString().trimmed().isEmpty() || path.isEmpty()) return false;
    if (remote(type) && target["user"].toString().trimmed().isEmpty()) return false;
    if (type == "webdav") {
        const QUrl url(path, QUrl::StrictMode);
        return url.isValid() && url.scheme() == "https" && !url.host().isEmpty() &&
               url.userInfo().isEmpty() && !url.hasQuery() && !url.hasFragment();
    }
    if (sftp(type)) {
        const auto key = target["keyFile"].toString();
        if (type=="sftp-copy" && QDir::cleanPath(path)=="/") return false;
        if (type=="sftp-copy" && !key.isEmpty() && !QDir::isAbsolutePath(key)) return false;
        QUrl url;
        url.setHost(target["host"].toString().trimmed());
        return !url.host().isEmpty() && target["port"].toInt() > 0 && target["port"].toInt() <= 65535 &&
               path.startsWith('/') && !path.split('/').contains("..");
    }
    const auto local = QDir::fromNativeSeparators(path);
#ifdef Q_OS_WIN
    if (type == "smb") return local.startsWith("//") && local.split('/',Qt::SkipEmptyParts).size() >= 2 &&
                              !local.startsWith("//?") && !local.startsWith("//.");
    if (!local.startsWith("//") && !(local.size() >= 3 && local[0].isLetter() && local.mid(1,2) == ":/")) return false;
#endif
    return (type == "disk" || type == "smb") && QDir::isAbsolutePath(local) && !local.startsWith(':');
}

// Resolve existing parents too, so a link can't hide a destination inside a source.
QString resolved_destination(QString path) {
    QStringList tail;
    for (;;) {
        const QFileInfo item(path);
        if (item.exists()) {
            auto result = item.canonicalFilePath();
            if (!item.isDir() || result.isEmpty()) return {};
            for (const auto& name : tail) result = QDir(result).filePath(name);
            return result;
        }
        if (item.isSymLink() || item.isRoot() || item.absolutePath() == path) return {};
        tail.prepend(item.fileName());
        path = item.absolutePath();
    }
}

bool nested(QString path, QString root) {
#ifdef Q_OS_WIN
    path = path.toCaseFolded();
    root = root.toCaseFolded();
#endif
    if (path == root) return true;
    if (!root.endsWith('/')) root += '/';
    return path.startsWith(root);
}

struct Job {
    QJsonObject target;
    QStringList paths;
    QString destination;
    QString repository;
    QString error;
    QStringList folders;
    bool file_copy() const { return target["type"].toString()=="sftp-copy"; }
    void validate() {
        const auto local = !remote(target["type"].toString());
        const auto dest = local ? resolved_destination(repository) : QString{};
        if (local && dest.isEmpty()) {
            error = QObject::tr("The backup destination is unavailable.");
            return;
        }
        QStringList roots;
        for (const auto& path : paths) {
            const QFileInfo info(path);
            const auto root = info.canonicalFilePath();
            if (root.isEmpty() || !info.isDir() || !info.isReadable()) {
                error = QObject::tr("Cannot read source folder %1.").arg(path);
                return;
            }
            if (local && (nested(dest,root) || nested(root,dest))) {
                error = QObject::tr("Choose a backup folder outside the sources.");
                return;
            }
            if (roots.contains(root)) continue;
            if (file_copy()) {
                // Use the physical source folder name, independent of its translated display label.
                const auto folder = info.fileName();
                if (folder.isEmpty() || folder=="." || folder==".." || folder.contains('\\') ||
                    folders.contains(folder,Qt::CaseInsensitive)) {
                    error = QObject::tr("Choose sources with distinct folder names.");
                    return;
                }
                folders.append(folder);
            }
            roots.append(root);
        }
        paths = roots;
    }
};

class BackupRun final : public ui::PropertiesSubWindow {
    enum class Step { Check, Obscure, Inspect, Create, Copy, Probe, FileCopy, Done };
    Step step_ = Step::Check;
    Job job_;
    QProcess process_;
    QProcessEnvironment env_;
    QLineEdit *key_ = nullptr, *repeat_ = nullptr, *password_ = nullptr;
    int source_index_ = 0;
    qint64 transferred_ = 0, current_files_ = 0;
    bool asking_password_ = false, bad_host_ = false, auth_error_ = false;
    QLabel* status_;
    QProgressBar* progress_;
    QByteArray buffer_;
    QString snapshot_;
    bool running_ = false, cancelled_ = false;

    void finish_run(const QString& message) {
        running_ = false;
        for (auto* field : {key_,repeat_,password_}) if (field) field->setReadOnly(false);
        progress_->hide();
        status_->setText(message);
        env_.clear();
        process_.setProcessEnvironment({});
        buffer_.clear();
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(true);
    }

    void launch(Step step) {
        step_ = step;
        buffer_.clear();
        process_.setProcessEnvironment(env_);
        process_.setProcessChannelMode(step==Step::FileCopy || step==Step::Probe ?
            QProcess::MergedChannels : QProcess::SeparateChannels);
        if (step==Step::Probe || step==Step::FileCopy) {
            QStringList args{"--contimeout","10s","--timeout","60s","--retries","1","--low-level-retries","2"};
            if (step==Step::Probe) {
                // Check authentication before starting any transfer. A missing folder is OK.
                args << "lsjson" << "--stat" << "--" << job_.repository;
            } else {
                const auto& folder = job_.folders.at(source_index_);
                current_files_ = 0;
                status_->setText(tr("Backing up %1 of %2 · %3").arg(source_index_+1).arg(job_.paths.size()).arg(folder));
                progress_->setRange(0,0);
                // One regular directory per source. Never propagate local removals.
                args << "copy" << "--create-empty-src-dirs" << "--transfers" << "2"
                     << "--use-json-log" << "--stats=1s" << "--stats-log-level" << "NOTICE"
                     << "--" << job_.paths.at(source_index_) << job_.repository+folder;
            }
            process_.start(helper("rclone"),args);
            process_.closeWriteChannel();
            return;
        }
        if (step == Step::Obscure) {
            process_.start(helper("rclone"), {"obscure", "-"});
            process_.write(password_->text().toUtf8());
            process_.closeWriteChannel();
            return;
        }
        QStringList args{"--json", "--no-cache"};
        if (password_) {
            // restic parses --option as CSV, then splits rclone.program into arguments.
            const auto program = helper("rclone").replace("\\","\\\\").replace("\"","\\\"");
            const auto option = "rclone.program=\"" + program + "\"";
            args << "--option" << ('"' + QString(option).replace("\"","\"\"") + '"');
        }
        if (step == Step::Inspect) args << "cat" << "config";
        if (step == Step::Create) args << "init";
        if (step == Step::Copy) {
            status_->setText(tr("Backing up…"));
            args << "backup" << "--" << job_.paths;
        }
        process_.start(helper("restic"), args);
        process_.closeWriteChannel();
    }

    void prepare() {
        env_ = QProcessEnvironment::systemEnvironment();
        for (const auto& key : env_.keys())
            if (key.startsWith("RESTIC_",Qt::CaseInsensitive) || key.startsWith("RCLONE_",Qt::CaseInsensitive))
                env_.remove(key);
        if (password_) {
            const auto& t = job_.target;
            const auto type = t["type"].toString();
            #ifdef Q_OS_WIN
            env_.insert("RCLONE_CONFIG", "NUL");
#else
            env_.insert("RCLONE_CONFIG", QProcess::nullDevice());
#endif
            env_.insert("RCLONE_CONFIG_ZC_TYPE", sftp(type) ? QStringLiteral("sftp") : type);
            env_.insert("RCLONE_CONFIG_ZC_USER", t["user"].toString().trimmed());
            if (sftp(type)) {
                const auto known = sftp_known_hosts();
                if (!QFileInfo(known).isFile()) {
                    finish_run(tr("Verify the SFTP server key in %1 first.").arg(known));
                    return;
                }
                env_.insert("RCLONE_CONFIG_ZC_HOST", t["host"].toString().trimmed());
                env_.insert("RCLONE_CONFIG_ZC_PORT", QString::number(t["port"].toInt()));
                env_.insert("RCLONE_CONFIG_ZC_KNOWN_HOSTS_FILE", known);
                env_.insert("RCLONE_CONFIG_ZC_SHELL_TYPE", "none");
                if (job_.file_copy()) {
                    env_.insert("RCLONE_CONFIG_ZC_DISABLE_HASHCHECK","true");
                    env_.insert("RCLONE_CONFIG_ZC_SKIP_LINKS","true");
                    if (!asking_password_) {
                        const auto file = t["keyFile"].toString();
                        if (file.isEmpty()) env_.insert("RCLONE_CONFIG_ZC_KEY_USE_AGENT","true");
                        else env_.insert("RCLONE_CONFIG_ZC_KEY_FILE",file);
                        launch(Step::Probe);
                        return;
                    }
                }
            } else {
                auto url = t["path"].toString().trimmed();
                if (!url.endsWith('/')) url += '/';
                env_.insert("RCLONE_CONFIG_ZC_URL", url);
                env_.insert("RCLONE_CONFIG_ZC_VENDOR", "other");
            }
            launch(Step::Obscure);
        } else inspect();
    }

    void inspect() {
        env_.insert("RESTIC_REPOSITORY", job_.repository);
        env_.insert("RESTIC_PASSWORD", key_->text());
        launch(Step::Inspect);
    }

    void read_output() {
        buffer_ += process_.readAllStandardOutput();
        if (step_==Step::Probe) {
            // Diagnostics may contain private paths. Only expose localized outcomes.
            buffer_ = buffer_.right(16384);
            const auto text = buffer_.toLower();
            bad_host_ |= text.contains("knownhosts:") || text.contains("host key");
            auth_error_ |= text.contains("ssh-agent") || text.contains("unable to authenticate") ||
                text.contains("private key") || text.contains("key file") || text.contains("parse key") ||
                text.contains("passphrase") || text.contains("no supported methods remain");
            return;
        }
        if (step_!=Step::Copy && step_!=Step::FileCopy) return;
        qsizetype end;
        while ((end = buffer_.indexOf('\n')) >= 0) {
            const auto event = QJsonDocument::fromJson(buffer_.left(end)).object();
            buffer_.remove(0,end+1);
            if (step_==Step::FileCopy) {
                const auto stats = event["stats"].toObject();
                if (stats.isEmpty()) continue;
                current_files_ = stats["transfers"].toInteger();
                const auto total = stats["totalBytes"].toDouble();
                if (total>0) {
                    progress_->setRange(0,100);
                    progress_->setValue(qBound(0,int(100*stats["bytes"].toDouble()/total),99));
                }
                continue;
            }
            if (event["message_type"] == QJsonValue("summary")) snapshot_ = event["snapshot_id"].toString();
            if (event.contains("percent_done")) {
                progress_->setRange(0,100);
                progress_->setValue(qBound(0, int(100 * event["percent_done"].toDouble()), 99));
            }
        }
    }

    void complete(const QString& message) {
        step_ = Step::Done;
        finish_run(message);
        for (auto* field : {key_,repeat_,password_}) if (field) { field->clear(); field->hide(); }
        buttons()->button(QDialogButtonBox::Cancel)->hide();
    }

    void finished(int code, QProcess::ExitStatus result) {
        if (cancelled_) return;
        read_output();
        if (result == QProcess::NormalExit) {
            if (step_==Step::Probe) {
                if (bad_host_) {
                    finish_run(tr("Verify the SFTP server key in %1 first.").arg(sftp_known_hosts()));
                    return;
                }
                if (code==0 || code==3) {
                    launch(Step::FileCopy);
                    return;
                }
                if (auth_error_) {
                    asking_password_ = true;
                    finish_run(tr("Enter the server password for this backup. It will not be saved."));
                    password_->clear();
                    password_->show();
                    adjustSize();
                    password_->setFocus();
                    return;
                }
            }
            if (step_==Step::FileCopy && code==0) {
                transferred_ += current_files_;
                if (++source_index_<job_.paths.size()) launch(Step::FileCopy);
                else complete(tr("Backup complete. Files transferred: %1").arg(transferred_));
                return;
            }
            if (step_ == Step::Inspect && code == 10) { launch(Step::Create); return; }
            if (!job_.file_copy() && code == 12) { finish_run(tr("Incorrect backup password.")); return; }
            if (code == 0) {
                if (step_ == Step::Obscure && !buffer_.trimmed().isEmpty()) {
                    env_.insert("RCLONE_CONFIG_ZC_PASS", QString::fromLatin1(buffer_.trimmed()));
                    if (job_.file_copy()) {
                        password_->clear();
                        launch(Step::Probe);
                    } else inspect();
                    return;
                }
                if (step_ == Step::Inspect || step_ == Step::Create) { launch(Step::Copy); return; }
                if (step_ == Step::Copy && !snapshot_.isEmpty()) {
                    complete(tr("Backup complete. Snapshot %1").arg(snapshot_.left(12)));
                    return;
                }
            }
        }
        if (step_==Step::FileCopy) {
            finish_run(tr("Backup incomplete. Check the connection and permissions for %1.").arg(job_.folders.at(source_index_)));
            return;
        }
        finish_run(step_ == Step::Copy && code == 3 ? tr("Incomplete backup. Some files could not be read.")
            : tr("Backup failed. Check the destination, access rights and connection."));
    }

    bool submit() override {
        if (step_ == Step::Done) return true;
        if (running_) return false;
        if (job_.file_copy() && asking_password_ && password_->text().isEmpty()) {
            status_->setText(tr("Enter the server password for this backup. It will not be saved."));
            return false;
        }
        if (!job_.file_copy() && (key_->text().isEmpty() || key_->text()!=repeat_->text() ||
            (password_ && password_->text().isEmpty()))) {
            status_->setText(tr("Enter the passwords and confirm the backup password."));
            return false;
        }
        running_ = true;
        source_index_ = 0;
        transferred_ = 0;
        bad_host_ = auth_error_ = false;
        step_ = Step::Check;
        snapshot_.clear();
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(false);
        for (auto* field : {key_,repeat_,password_}) if (field) field->setReadOnly(true);
        status_->setText(tr("Checking backup destination…"));
        progress_->setRange(0,0);
        progress_->show();
        // Network shares can stall on a disconnected machine. Only touch them on the worker.
        auto job = std::make_shared<Job>(job_);
        job->folders.clear();
        auto* worker = QThread::create([job]{ job->validate(); });
        connect(worker,&QThread::finished,worker,&QObject::deleteLater);
        connect(worker,&QThread::finished,this,[this,job]{
            if (cancelled_) return;
            if (!job->error.isEmpty()) { finish_run(job->error); return; }
            job_.paths = job->paths;
            job_.folders = job->folders;
            prepare();
        });
        worker->start();
        return false;
    }
public:
    void start_file_copy() { if (job_.file_copy()) submit(); }
    BackupRun(QWidget* owner, Job job, const QStringList& names)
        : PropertiesSubWindow(tr("Back up now…"),owner), job_(std::move(job)) {
        setObjectName("backupRun");
        setAttribute(Qt::WA_DeleteOnClose);
        set_initial_size({580,0});
        set_centered_on_show();
        auto* summary = new QLabel;
        summary->setTextFormat(Qt::PlainText);
        summary->setWordWrap(true);
        summary->setText(job_.target["name"].toString()+"\n"+tr("Destination folder")+"   "+job_.destination+
                         "\n\n"+tr("Zdroje dat")+"\n"+names.join('\n'));
        content_layout()->addWidget(summary);
        auto* note = new QLabel(job_.file_copy() ?
            tr("New and changed files are copied to one folder per source. Replaced files have no history. Other files on the server are kept.") :
            tr("Keep the backup password safe. It is required to read the backup. Passwords are not saved."));
        note->setWordWrap(true);
        content_layout()->addWidget(note);
        auto field = [this](const QString& name, const QString& prompt){
            auto* input = new QLineEdit;
            input->setObjectName(name);
            input->setPlaceholderText(prompt);
            input->setAccessibleName(prompt);
            input->setEchoMode(QLineEdit::Password);
            content_layout()->addWidget(input);
            return input;
        };
        if (remote(job_.target["type"].toString())) password_ = field("backupServerPassword",tr("Server password"));
        if (job_.file_copy()) password_->hide();
        else {
            key_ = field("backupPassword",tr("Backup password"));
            repeat_ = field("backupRepeat",tr("Confirm backup password"));
        }
        status_ = new QLabel;
        status_->setObjectName("backupRunStatus");
        status_->setTextFormat(Qt::PlainText);
        status_->setWordWrap(true);
        content_layout()->addWidget(status_);
        progress_ = new QProgressBar;
        content_layout()->addWidget(progress_);
        progress_->hide();
        if (!job_.file_copy()) process_.setStandardErrorFile(QProcess::nullDevice());
        connect(&process_,&QProcess::readyReadStandardOutput,this,&BackupRun::read_output);
        connect(&process_,&QProcess::finished,this,&BackupRun::finished);
        connect(&process_,&QProcess::errorOccurred,this,[this](auto error){
            if (error == QProcess::FailedToStart) finish_run(tr("Cannot start the backup helper."));
        });
        connect(this,&QDialog::finished,this,[this]{
            cancelled_ = true;
            if (process_.state()!=QProcess::NotRunning) process_.kill();
        });
    }
};

struct Source {
    QString id, name, path;
    bool enabled;
};

QList<Source> personal_sources(QTableWidget* table, const QString& config) {
    QList<Source> result;
    const auto base = QFileInfo(config).absoluteDir();
    for (int i=0; i<table->rowCount(); ++i) {
        const auto* item = table->item(i,0);
        if (!item || item->data(Qt::UserRole+1).toBool()) continue;
        const auto id = item->data(Qt::UserRole).toString();
        const auto path = QDir::fromNativeSeparators(table->item(i,2)->text().trimmed());
        const auto name = table->item(i,1)->text().trimmed();
        if (id.isEmpty() || name.isEmpty() || path.isEmpty()) continue;
        result.append({id,name,QDir::cleanPath(base.absoluteFilePath(path)),item->checkState()==Qt::Checked});
    }
    return result;
}
}

BackupPage::BackupPage(const ApplicationSettings& settings, QTableWidget* sources, QWidget* parent)
    : QWidget(parent), settings_(settings), sources_(sources) {
    setObjectName("backupPage");
    auto* layout = new QVBoxLayout(this);
    auto heading = [layout](const QString& text) {
        auto* label = new QLabel(text);
        auto font = label->font(); font.setBold(true); label->setFont(font);
        layout->addWidget(label);
    };
    heading(tr("Backup targets"));
    table_ = new QTableWidget(0,7);
    table_->setObjectName("backupTargets");
    table_->setHorizontalHeaderLabels({tr("No."),"✓",{},tr("Název"),tr("Connection"),tr("Destination folder"),{}});
    table_->verticalHeader()->hide();
    table_->verticalHeader()->setDefaultSectionSize(34);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setShowGrid(false);
    table_->setMinimumHeight(116);
    auto* header = table_->horizontalHeader();
    header->setMinimumSectionSize(30);
    for (int i=0;i<3;++i) header->setSectionResizeMode(i,QHeaderView::ResizeToContents);
    header->setSectionResizeMode(3,QHeaderView::Stretch);
    header->setSectionResizeMode(4,QHeaderView::ResizeToContents);
    header->setSectionResizeMode(5,QHeaderView::Stretch);
    header->setSectionResizeMode(6,QHeaderView::Fixed);
    table_->setColumnWidth(6,64);
    layout->addWidget(table_,1);
    auto* line = new QFrame;
    line->setFrameShape(QFrame::HLine);
    layout->addWidget(line);
    heading(tr("Target settings"));
    details_ = new QWidget;
    form_ = new QFormLayout(details_);
    form_->setContentsMargins(0,0,0,0);
    auto* first = new QHBoxLayout;
    name_ = new QLineEdit; name_->setObjectName("backupName");
    type_ = new QComboBox; type_->setObjectName("backupType");
    type_->addItem(tr("Network folder (SMB)"),"smb");
    type_->addItem(tr("Disk folder"),"disk");
    type_->addItem("SFTP","sftp");
    type_->addItem(tr("SFTP · File copy"),"sftp-copy");
    type_->addItem("WebDAV (HTTPS)","webdav");
    first->addWidget(name_,1);
    first->addWidget(new QLabel(tr("Connection")));
    first->addWidget(type_,1);
    form_->addRow(tr("Název"),first);
    host_ = new QLineEdit; host_->setObjectName("backupHost");
    port_ = new QSpinBox; port_->setRange(1,65535); port_->setObjectName("backupPort");
    user_ = new QLineEdit; user_->setObjectName("backupUser");
    form_->addRow(tr("Server"),host_);
    form_->addRow(tr("Port"),port_);
    form_->addRow(tr("User name"),user_);
    key_row_ = new QWidget;
    auto* key_layout = new QHBoxLayout(key_row_);
    key_layout->setContentsMargins(0,0,0,0);
    ssh_key_ = new QLineEdit;
    ssh_key_->setObjectName("backupKeyFile");
    ssh_key_->setPlaceholderText(tr("SSH agent, then password"));
    ssh_key_->setClearButtonEnabled(true);
    auto* choose_key = new QPushButton(tr("Procházet…"));
    key_layout->addWidget(ssh_key_,1);
    key_layout->addWidget(choose_key);
    form_->addRow(tr("SSH key file"),key_row_);
    connect(choose_key,&QPushButton::clicked,this,[this]{
        const auto file = open_file(this,tr("SSH key file"),QDir::home().filePath(".ssh"),"*",settings_.translations);
        if (!file.isEmpty()) ssh_key_->setText(QDir::toNativeSeparators(file));
    });
    auto* folder = new QHBoxLayout;
    path_ = new QLineEdit; path_->setObjectName("backupFolder");
    browse_ = new QPushButton(tr("Procházet…"));
    folder->addWidget(path_,1);
    folder->addWidget(browse_);
    form_->addRow(tr("Destination folder"),folder);
    choices_ = new QGridLayout;
    form_->addRow(tr("Zdroje dat"),choices_);
    layout->addWidget(details_);
    auto* footer = new QHBoxLayout;
    status_ = new QLabel;
    status_->setTextFormat(Qt::PlainText);
    status_->setWordWrap(true);
    footer->addWidget(status_,1);
    run_ = new QPushButton(tr("Back up now…"));
    run_->setObjectName("backupStart");
    footer->addWidget(run_);
    layout->addLayout(footer);
    connect(run_,&QPushButton::clicked,this,&BackupPage::start);
    connect(browse_,&QPushButton::clicked,this,[this]{
        const auto path = choose_directory(this,tr("Destination folder"),path_->text(),settings_.translations);
        if (!path.isEmpty()) path_->setText(QDir::toNativeSeparators(path));
    });
    connect(table_,&QTableWidget::cellClicked,this,[this](int row,int column){
        if (row==targets_.size()) {
            if (column==2 || column==3) {
                targets_.append(QJsonObject{{"type","smb"},{"port",22}});
                current_ = row;
                changed_ = true;
                rebuild();
                name_->setFocus();
            } else select(current_);
        } else if (column!=2) select(column==1 && row==current_ ? -1 : row);
    });
    for (auto* field : {name_,path_,host_,user_,ssh_key_}) connect(field,&QLineEdit::textChanged,this,&BackupPage::edit);
    connect(port_,&QSpinBox::valueChanged,this,&BackupPage::edit);
    connect(type_,&QComboBox::currentIndexChanged,this,[this]{
        if (loading_ || current_<0) return;
        const auto previous = targets_[current_].toObject()["type"].toString();
        if (remote(previous) || remote(type_->currentData().toString())) path_->clear();
        edit();
        select(current_);
    });
    const auto saved = QJsonDocument::fromJson(settings_.file_manager.backup_targets.toUtf8());
    if (!saved.isArray() && !settings_.file_manager.backup_targets.isEmpty()) {
        status_->setText(tr("Cannot read saved backup targets."));
        table_->setEnabled(false);
    }
    targets_ = saved.array();
    if (!targets_.isEmpty()) current_ = 0;
    rebuild();
}

void BackupPage::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    refresh_sources();
}

void BackupPage::rebuild() {
    table_->setRowCount(0);
    const int prompt = targets_.size();
    table_->setRowCount(prompt+1);
    table_->setColumnHidden(6,prompt<2);
    for (int i=0; i<targets_.size(); ++i) {
        const auto t = targets_[i].toObject();
        auto* check = new QCheckBox;
        check->setAccessibleName(tr("Název")+" "+QString::number(i+1));
        connect(check,&QCheckBox::clicked,this,[this,i](bool on){select(on ? i : -1);});
        auto* indicator = ui::build_reference_row_indicator([this,i]{
            if (QMessageBox::question(this,tr("Remove backup target"),
                    tr("Remove this target from the list? Stored backups will be kept."),
                    QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
            targets_.removeAt(i);
            if (current_>i || current_>=targets_.size()) --current_;
            changed_ = true;
            rebuild();
        });
        ui::set_reference_row_populated(indicator,true);
        auto* remove = indicator->findChild<QPushButton*>();
        remove->setToolTip(tr("Remove backup target"));
        remove->setAccessibleName(remove->toolTip());
        table_->setCellWidget(i,1,ui::centered_cell_widget(check));
        table_->setCellWidget(i,2,ui::centered_cell_widget(indicator));
        table_->setItem(i,0,new QTableWidgetItem(QString::number(i+1)));
        table_->setItem(i,3,new QTableWidgetItem(t["name"].toString()));
        table_->setItem(i,4,new QTableWidgetItem(type_->itemText(type_->findData(t["type"].toString()))));
        table_->setItem(i,5,new QTableWidgetItem(t["path"].toString()));
    }
    // The last row is a prompt only. It never participates in ordering or storage.
    auto* indicator = ui::build_reference_row_indicator({});
    auto* arrow = indicator->findChild<QLabel*>();
    arrow->setToolTip(tr("Add backup target"));
    arrow->setAccessibleName(arrow->toolTip());
    table_->setCellWidget(prompt,2,ui::centered_cell_widget(indicator));
    auto* hint = new ui::ReferenceCellItem(arrow->toolTip());
    hint->set_placeholder_style(table_->palette().color(QPalette::PlaceholderText));
    table_->setItem(prompt,3,hint);
    select(current_);
}

void BackupPage::move_target(int delta) {
    const int next = current_+delta;
    if (current_<0 || next<0 || next>=targets_.size()) return;
    targets_.insert(next,targets_.takeAt(current_));
    current_ = next;
    changed_ = true;
    rebuild();
}

void BackupPage::select(int row) {
    loading_ = true;
    current_ = row;
    for (int i=0;i<targets_.size();++i)
        table_->cellWidget(i,1)->findChild<QCheckBox*>()->setChecked(i==row);
    if (row>=0) table_->selectRow(row);
    else table_->clearSelection();
    for (int i=0;i<targets_.size();++i)
        if (i!=row && table_->cellWidget(i,6)) table_->removeCellWidget(i,6);
    if (row>=0 && targets_.size()>1 && !table_->cellWidget(row,6)) {
        auto* actions = new QWidget;
        auto* layout = new QHBoxLayout(actions);
        layout->setContentsMargins(0,0,0,0);
        layout->setSpacing(2);
        auto move = [this,layout](Qt::ArrowType direction,const QString& tip,int delta,bool enabled){
            auto* button = new QPushButton(ui::reference_arrow_icon(direction),QString{});
            button->setFlat(true);
            button->setAutoDefault(false);
            button->setFixedSize(30,30);
            button->setIconSize({20,20});
            button->setToolTip(tip);
            button->setAccessibleName(tip);
            button->setEnabled(enabled);
            layout->addWidget(button);
            connect(button,&QPushButton::clicked,this,[this,delta]{move_target(delta);});
        };
        move(Qt::UpArrow,tr("Posunout výše"),-1,row>0);
        move(Qt::DownArrow,tr("Posunout níže"),1,row+1<targets_.size());
        table_->setCellWidget(row,6,actions);
    }
    details_->setEnabled(row>=0);
    run_->setEnabled(row>=0);
    const auto t = row<0 ? QJsonObject{} : targets_[row].toObject();
    name_->setText(t["name"].toString());
    const auto type = t["type"].toString("smb");
    type_->setCurrentIndex(type_->findData(type));
    host_->setText(t["host"].toString());
    port_->setValue(t["port"].toInt(22));
    user_->setText(t["user"].toString());
    path_->setText(t["path"].toString());
    ssh_key_->setText(QDir::toNativeSeparators(t["keyFile"].toString()));
    form_->setRowVisible(key_row_,type=="sftp-copy");
    form_->setRowVisible(host_,sftp(type));
    form_->setRowVisible(port_,sftp(type));
    form_->setRowVisible(user_,remote(type));
    browse_->setVisible(!remote(type));
    path_->setPlaceholderText(type=="webdav" ? "https://server.example/backup/" :
                              sftp(type) ? "/backup" : QString{});
    refresh_sources();
    loading_ = false;
}

void BackupPage::edit() {
    if (loading_ || current_<0) return;
    const auto type = type_->currentData().toString();
    QJsonObject t{{"name",name_->text()},{"type",type},{"path",path_->text()},
                  {"sources",targets_[current_].toObject()["sources"].toArray()}};
    if (remote(type)) t.insert("user",user_->text());
    if (sftp(type)) {
        if (type=="sftp-copy" && !ssh_key_->text().trimmed().isEmpty())
            t.insert("keyFile",QDir::fromNativeSeparators(ssh_key_->text().trimmed()));
        t.insert("host",host_->text());
        t.insert("port",port_->value());
    }
    targets_[current_] = t;
    table_->item(current_,3)->setText(name_->text());
    table_->item(current_,4)->setText(type_->currentText());
    table_->item(current_,5)->setText(path_->text());
    status_->clear();
    changed_ = true;
}

void BackupPage::refresh_sources() {
    while (auto* item = choices_->takeAt(0)) { delete item->widget(); delete item; }
    const auto ids = current_<0 ? QJsonArray{} : targets_[current_].toObject()["sources"].toArray();
    int index = 0;
    auto add = [this,&index,ids](const Source& source){
        auto* check = new QCheckBox(source.name);
        check->setProperty("backupSourceId",source.id);
        check->setToolTip(QDir::toNativeSeparators(source.path));
        check->setChecked(ids.contains(source.id));
        check->setEnabled(source.enabled || check->isChecked());
        choices_->addWidget(check,index/3,index%3);
        ++index;
        connect(check,&QCheckBox::clicked,this,[this,source,check](bool on){
            if (current_<0) return;
            auto target = targets_[current_].toObject();
            auto selected = target["sources"].toArray();
            if (on) selected.append(source.id);
            else for (int i=selected.size()-1;i>=0;--i) if (selected[i].toString()==source.id) selected.removeAt(i);
            target.insert("sources",selected);
            targets_[current_] = target;
            check->setEnabled(source.enabled || on);
            status_->clear();
            changed_ = true;
        });
    };
    const auto sources = personal_sources(sources_,settings_.config_path);
    for (const auto& source : sources) add(source);
    for (const auto& id : ids) {
        if (std::ranges::find(sources,id.toString(),&Source::id)==sources.end())
            add({id.toString(),tr("Missing source"),{},false});
    }
}

bool BackupPage::store(QString& value) {
    if (!changed_) return true;
    for (int i=0; i<targets_.size(); ++i) {
        if (!valid_target(targets_[i].toObject())) {
            select(i);
            status_->setText(tr("Enter a name and a valid destination without embedded credentials."));
            return false;
        }
    }
    value = QString::fromUtf8(QJsonDocument(targets_).toJson(QJsonDocument::Compact));
    return true;
}

void BackupPage::start() {
    if (current_<0) return;
    const auto t = targets_[current_].toObject();
    if (!valid_target(t)) {
        status_->setText(tr("Enter a name and a valid destination without embedded credentials."));
        return;
    }
    Job job;
    job.target = t;
    QStringList names;
    const auto sources = personal_sources(sources_,settings_.config_path);
    const auto ids = t["sources"].toArray();
    for (const auto& id : ids) {
        const auto it = std::ranges::find(sources,id.toString(),&Source::id);
        if (it==sources.end() || !it->enabled) break;
        job.paths.append(it->path);
        names.append(it->name+"   "+QDir::toNativeSeparators(it->path));
    }
    if (job.paths.isEmpty() || job.paths.size()!=ids.size()) {
        status_->setText(tr("Select available, enabled data sources."));
        return;
    }
    const auto type = t["type"].toString();
    auto path = t["path"].toString().trimmed();
    if (type=="webdav") {
        job.repository = "rclone:zc:ZIMA-CAD.backup";
        job.destination = t["user"].toString()+" · "+path+(path.endsWith('/') ? "" : "/")+"ZIMA-CAD.backup";
    } else if (sftp(type)) {
        path = QDir::cleanPath(path);
        if (!path.endsWith('/')) path += '/';
        if (!job.file_copy()) path += "ZIMA-CAD.backup";
        job.repository = (job.file_copy() ? "zc:" : "rclone:zc:")+path;
        job.destination = t["user"].toString()+"@"+t["host"].toString()+":"+QString::number(t["port"].toInt())+path;
    } else {
        job.repository = QDir::toNativeSeparators(QDir(path).absoluteFilePath("ZIMA-CAD.backup"));
        job.destination = job.repository;
    }
    auto* dialog = new BackupRun(window(),std::move(job),names);
    auto* settings = this->parentWidget();
    while (settings->parentWidget() && !qobject_cast<QDialog*>(settings)) settings = settings->parentWidget();
    if (settings!=window()) {
        settings->setEnabled(false);
        connect(dialog,&QDialog::finished,settings,[settings]{settings->setEnabled(true);});
    }
    dialog->show();
    dialog->raise();
    dialog->start_file_copy();
}
} // namespace zima::app
