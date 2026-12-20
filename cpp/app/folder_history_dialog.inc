// File Manager uses the same atomic replacement as confirmed folder paste.
QString restore_folder_items(const QString& project, const folder_history::Plan& approved,
                             const folder_history::Writable& writable) {
    using namespace folder_history;
    const auto reviewed = compare(project,approved.version,approved.selection,writable);
    if (!reviewed.error.isEmpty()) return reviewed.error;
    if (reviewed!=approved || approved.changes.isEmpty())
        return QObject::tr("The files changed. Select the item again to review the changes.");

    const auto source=snapshot(project,approved.version);
    int completed=0;
    for (const auto& change:approved.changes) {
        const auto target=QDir(project).filePath(change.relative);
        const auto failed=[&]{
            return QObject::tr("Restored items: %1. Stopped at %2.").arg(completed).arg(QDir::toNativeSeparators(target));
        };
        if (source.isEmpty() || !safe_path(source,change.relative,false) ||
            !safe_path(project,change.relative,true)) return failed();
        const QFileInfo to(target);
        if (change.existed!=to.exists() || !QDir().mkpath(to.absolutePath())) return failed();
        const auto from=QDir(source).filePath(change.relative);
        if (change.folder) {
            if (!QDir().mkdir(target)) return failed();
        } else if (change.existed) {
            if (!replace_pasted_file({from,target,change.size,change.modified}).isEmpty()) return failed();
        } else if (!QFile::copy(from,target)) return failed();
        ++completed;
    }
    return {};
}

class FolderHistoryDialog final : public ui::PropertiesSubWindow {
    QString project_;
    QComboBox* versions_;
    QTreeWidget *tree_, *changes_;
    QLabel *destination_, *status_;
    folder_history::Plan approved_;
    std::function<folder_history::Writable()> policy_;
    std::function<bool(const QString&)> open_;
    std::function<void()> changed_;

    void reset_preview() {
        approved_={};
        show_submission_error({});
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(false);
        changes_->clear();
        destination_->setText(QDir::toNativeSeparators(project_));
        status_->setText(QObject::tr("Select a file or folder to restore."));
    }

    void expand(QTreeWidgetItem* parent) {
        using namespace folder_history;
        if (parent->childCount()) return;
        const auto root=snapshot(project_,versions_->currentData().toString());
        const auto relative=parent->data(0,Qt::UserRole).toString();
        if (root.isEmpty() || !safe_path(root,relative,false)) return;
        const auto entries=QDir(QDir(root).filePath(relative)).entryInfoList(contents,QDir::DirsFirst|QDir::Name);
        for (const auto& entry:entries) {
            if (linked(entry) || (!entry.isDir() && !entry.isFile())) continue;
            const auto path=relative.isEmpty()?entry.fileName():relative+"/"+entry.fileName();
            if (("/"+path+"/").contains("/0000-index/backup/",Qt::CaseInsensitive)) continue;
            auto* item=new QTreeWidgetItem(parent,{entry.fileName()});
            item->setData(0,Qt::UserRole,path);
            item->setToolTip(0,QDir::toNativeSeparators(path));
            if (entry.isDir()) item->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
        }
        if (!parent->childCount()) parent->setChildIndicatorPolicy(QTreeWidgetItem::DontShowIndicator);
    }

    void choose_version() {
        tree_->clear();
        reset_preview();
        auto* root=new QTreeWidgetItem(tree_,{QFileInfo(project_).fileName()});
        root->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
        root->setExpanded(true);
    }

    void preview(QTreeWidgetItem* item) {
        reset_preview();
        if (!item) return;
        const auto version=versions_->currentData().toString();
        const auto selected=item->data(0,Qt::UserRole).toString();
        destination_->setText(QDir::toNativeSeparators(QDir(project_).filePath(selected)));
        {
            ui::OperationActivity activity(window(),this);
            ui::OperationActivity::Scope busy(&activity,QObject::tr("Comparing files…"));
            approved_=ui::run_background_task([project=project_,version,selected,allowed=policy_()] {
                return folder_history::compare(project,version,selected,allowed);
            });
        }
        if (!approved_.error.isEmpty()) { status_->setText(approved_.error);return; }
        int replaced=0;
        for (const auto& change:approved_.changes) {
            if (change.existed) ++replaced;
            auto* row=new QTreeWidgetItem(changes_,{change.existed?QObject::tr("Overwrite"):QObject::tr("Create"),
                QDir::toNativeSeparators(change.relative)+(change.folder?QDir::separator():QString{})});
            row->setToolTip(1,row->text(1));
        }
        status_->setText(QObject::tr("Create %1 · Overwrite %2 · Unchanged %3")
            .arg(approved_.changes.size()-replaced).arg(replaced).arg(approved_.unchanged));
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(!approved_.changes.isEmpty());
    }

    bool submit() override {
        if (approved_.changes.isEmpty()) return false;
        for (const auto& change:approved_.changes) {
            if (!change.folder && open_ && open_(QDir(project_).filePath(change.relative))) {
                show_submission_error(QObject::tr("Close the open document before restoring: %1").arg(change.relative));
                return false;
            }
        }
        const auto error=ui::run_background_task([project=project_,plan=approved_,allowed=policy_()]{
            return restore_folder_items(project,plan,allowed);
        });
        changed_();
        if (error.isEmpty()) return true;
        tree_->setCurrentItem(nullptr);
        reset_preview();
        show_submission_error(error);
        return false;
    }

public:
    FolderHistoryDialog(const QString& path,const QStringList& snapshots,
                        std::function<folder_history::Writable()> policy,
                        std::function<bool(const QString&)> open, std::function<void()> changed, QWidget* owner)
        : PropertiesSubWindow(QObject::tr("Version history…"),owner),project_(path),
          policy_(std::move(policy)),open_(std::move(open)),changed_(std::move(changed)) {
        setObjectName("fileManagerFolderHistoryDialog");
        setAttribute(Qt::WA_DeleteOnClose);
        versions_=new QComboBox(this);
        versions_->setObjectName("historyVersions");
        for (const auto& name:snapshots)
            versions_->addItem(QDateTime::fromString(name,folder_history::timestamp).toString("yyyy-MM-dd  HH:mm:ss.zzz"),name);
        auto* form=new QFormLayout;
        form->addRow(QObject::tr("Backup date"),versions_);
        destination_=new QLabel(this);
        destination_->setTextFormat(Qt::PlainText);
        destination_->setWordWrap(true);
        destination_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        form->addRow(QObject::tr("Destination"),destination_);
        content_layout()->addLayout(form);

        auto* splitter=new QSplitter(this);
        tree_=new QTreeWidget(splitter);
        tree_->setObjectName("historyTree");
        tree_->setHeaderLabel(QObject::tr("Backup contents"));
        changes_=new QTreeWidget(splitter);
        changes_->setObjectName("historyChanges");
        changes_->setHeaderLabels({QObject::tr("Action"),QObject::tr("Path")});
        changes_->header()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
        splitter->setSizes({340,480});
        splitter->setChildrenCollapsible(false);
        splitter->setMinimumHeight(190);
        content_layout()->addWidget(splitter,1);
        status_=new QLabel(this);
        status_->setTextFormat(Qt::PlainText);
        status_->setWordWrap(true);
        status_->setObjectName("historySummary");
        content_layout()->addWidget(status_);
        auto* hint=new QLabel(QObject::tr("OK overwrites the listed files. Other files stay in place. Use Back up folder first if needed."),this);
        hint->setWordWrap(true);
        content_layout()->addWidget(hint);
        connect(versions_,&QComboBox::currentIndexChanged,this,[this]{choose_version();});
        connect(tree_,&QTreeWidget::itemExpanded,this,[this](auto* item){expand(item);});
        connect(tree_,&QTreeWidget::currentItemChanged,this,[this](auto* item){preview(item);});
        choose_version();
        set_initial_size({880,560});
    }
};
