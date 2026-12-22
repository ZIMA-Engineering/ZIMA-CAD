#pragma once
#include "file_manager_tab.hpp"
#include <zima/ui/background_task.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <zima/workspace/file_rename_operations.hpp>
#include <zima/workspace/rename_pattern.hpp>
#include <zima/document/file_path.hpp>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>
#include <optional>

namespace zima::app {
class BatchRenameDialog final : public ui::PropertiesSubWindow {
    using Field=workspace::RenameField;
    using Path=std::filesystem::path;
    struct Range {
        QSpinBox *first, *length, *step;
        QComboBox* mode;
        QLineEdit* value;
    };
    workspace::Workspace& live_;
    std::function<bool()> ready_;
    std::function<void(const workspace::FileRenameResult&)> published_;
    const ApplicationSettings& settings_;
    const QString working_;
    QStringList files_;
    QVector<Range> ranges_;
    QComboBox* scope_=new QComboBox;
    QLineEdit* sample_=new QLineEdit;
    QTableWidget* rules_=new QTableWidget(0,5);
    QTableWidget* preview_=new QTableWidget(0,2);
    QLabel* status_=new QLabel;
    QPushButton* check_=new QPushButton(tr("Check links"));
    QCheckBox* backup_=new QCheckBox(tr("Back up the selected project folder before renaming"));
    std::optional<workspace::FileRenameJob> job_;
    std::vector<workspace::RenamePath> moves_;
    static QString text(const Path& p) {return QString::fromStdString(document::path_to_utf8(p));}
    static Path path(const QString& s) {return std::filesystem::u8path(s.toStdString());}
    static QSpinBox* spin(int min,int max,int value) {
        auto* box=new QSpinBox;
        box->setRange(min,max);box->setValue(value);
        return box;
    }
    void add_range() {
        const int row=rules_->rowCount();
        rules_->insertRow(row);
        const auto sample=sample_->text().toStdU32String();
        const int limit=std::max(1,int(sample.size()));
        Range r{spin(1,limit,1),spin(1,limit,1),spin(-99999999,99999999,1),new QComboBox,new QLineEdit};
        r.mode->addItems({tr("Replace text"),tr("Add to number"),tr("Number sequence")});
        r.value->setText(QString::fromStdU32String(sample.substr(0,1)));
        r.step->setEnabled(false);
        rules_->setCellWidget(row,0,r.first);rules_->setCellWidget(row,1,r.length);
        rules_->setCellWidget(row,2,r.mode);rules_->setCellWidget(row,3,r.value);
        rules_->setCellWidget(row,4,r.step);
        ranges_.append(r);
        for(auto* box:{r.first,r.length,r.step})connect(box,&QSpinBox::valueChanged,this,[this]{refresh();});
        connect(r.value,&QLineEdit::textChanged,this,[this]{refresh();});
        connect(r.mode,&QComboBox::currentIndexChanged,this,[this,r](int i){
            r.step->setEnabled(i==2);
            if(i)r.value->setText(i==1?"0":"1");
            refresh();
        });
        rules_->setCurrentCell(row,0);
        select_range();refresh();
    }
    void select_range() {
        if(!sample_->hasSelectedText() || ranges_.isEmpty())return;
        const auto r=ranges_.at(std::max(0,rules_->currentRow()));
        r.first->setValue(1+sample_->text().left(sample_->selectionStart()).toUcs4().size());
        r.length->setValue(sample_->selectedText().toUcs4().size());
        if(!r.mode->currentIndex())r.value->setText(sample_->selectedText());
    }
    void append(const QString& from,const QString& to) {
        const auto row=preview_->rowCount();
        preview_->insertRow(row);
        preview_->setItem(row,0,new QTableWidgetItem(from));
        preview_->setItem(row,1,new QTableWidgetItem(to));
    }
    void invalidate() {
        job_.reset();
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(false);
    }
    void refresh() {
        invalidate();check_->setEnabled(false);moves_.clear();status_->clear();
        preview_->setRowCount(0);
        std::vector<Field> fields;
        const auto invalid=tr("Check the selected positions, numbers and field widths.");
        for(const auto& r:ranges_) {
            Field f{std::size_t(r.first->value()-1),std::size_t(r.length->value()),Field::Mode(r.mode->currentIndex())};
            f.text=r.value->text().toStdU32String();
            if(f.mode!=Field::Mode::Text){
                bool ok=false;f.number=r.value->text().toInt(&ok);
                if(!ok){status_->setText(invalid);return;}
                f.step=r.step->value();
            }
            fields.push_back(f);
        }
        QSet<QString> names;
        QMap<QString,int> groups;
        bool changed=false;
        for(const auto& file:files_) {
            const QFileInfo info(file);
            const auto stem=info.completeBaseName();
            if(!groups.contains(stem))groups.insert(stem,int(groups.size()));
            const auto next=workspace::renamed_stem(stem.toStdU32String(),fields,groups.value(stem));
            if(!next){status_->setText(invalid);return;}
            const auto raw=QString::fromStdU32String(*next);
            const auto base=(raw==stem?stem:settings_.document_naming.normalize(raw));
            const auto name=base+"."+info.suffix();
            append(info.fileName(),name);
            if(base.isEmpty()||base.contains('/')||base.contains('\\')){status_->setText(invalid);return;}
            if(names.contains(name)){status_->setText(tr("A file with this name already exists."));return;}
            names.insert(name);
            const auto dest=info.dir().filePath(name);
            moves_.push_back({path(file),path(dest)});
            changed|=dest!=file;
        }
        check_->setEnabled(changed);
    }
    static QString failure(const std::string& code) {
        if(code=="destination_exists"||code=="destination_open")return tr("A file with this name already exists.");
        if(code=="protected_dependency")return tr("A linked file is protected or outside the project folder.");
        if(code=="stale_file"||code=="stale_document")return tr("Files changed. Check links again.");
        if(code=="drawing_pair"||code=="duplicate_document_identity")return tr("The model or drawing cannot be identified uniquely.");
        return tr("Check the file names, links and write permissions.");
    }
    void inspect() {
        refresh();if(!check_->isEnabled()||!ready_())return;
        status_->setText(tr("Checking links…"));
        try {
            auto can_write=[settings=settings_,working=working_](const Path& p) {
                const QFileInfo info(text(p));
                return info.isWritable() && file_manager_can_write(settings,working,info.absolutePath());
            };
            auto job=workspace::prepare_batch_file_rename(live_,{path(scope_->currentText()),moves_,can_write});
            ui::run_background_task([&job]{job.inspect();});
            const QDir root(scope_->currentText());
            int others=0;
            for(const auto& entry:job.preview()) if(entry.from==entry.to) {
                append(root.relativeFilePath(text(entry.from)),tr("Update links only"));++others;
            }
            status_->setText(tr("Other files with updated links: %1").arg(others));
            job_.emplace(std::move(job));
            buttons()->button(QDialogButtonBox::Ok)->setEnabled(true);
        } catch(const workspace::FileRenameError& ex){status_->setText(failure(ex.code));}
          catch(const std::exception&){status_->setText(failure({}));}
    }
    bool submit() override {
        if(!job_||!ready_())return false;
        auto job=std::move(*job_);invalidate();
        try {
            const auto root=scope_->currentText();
            if(backup_->isChecked()) {
                if(!file_manager_can_write(settings_,working_,root)){
                    status_->setText(failure("protected_dependency"));return false;
                }
                QString destination;
                const auto error=ui::run_background_task([root,&destination]{return FileManagerTab::backup_for_rename(root,destination);});
                if(!error.isEmpty()){status_->setText(error);return false;}
            }
            ui::run_background_task([&job]{job.stage();});
            if(!ready_())return false;
            const auto result=job.commit(live_);
            if(result.changed)published_(result);
            if(result.ok())return true;
            auto error=failure(result.code);
            if(!result.recovery_paths.empty()) {
                error+="\n"+tr("Original files could not all be restored. Recovery data:");
                for(const auto& p:result.recovery_paths)error+="\n"+text(p);
            }
            status_->setText(error);
        } catch(const workspace::FileRenameError& ex){status_->setText(failure(ex.code));}
          catch(const std::exception&){status_->setText(failure({}));}
        return false;
    }

public:
    BatchRenameDialog(const QStringList& checked, workspace::Workspace& live, const ApplicationSettings& settings,
        const QString& working, std::function<bool()> ready,
        std::function<void(const workspace::FileRenameResult&)> published, QWidget* parent)
        :PropertiesSubWindow(tr("Batch rename…"),parent), live_(live), ready_(std::move(ready)),
         published_(std::move(published)),settings_(settings),working_(working) {
        setObjectName("batchRenameDialog");setAttribute(Qt::WA_DeleteOnClose);
        setProperty("expandBottomTable",true);set_centered_on_show();set_initial_size({810,650});
        const QFileInfo first(checked.front());
        for(const auto& file:checked){
            if(!files_.contains(file))files_<<file;
            const QFileInfo info(file);
            if(info.suffix().compare("drwz",Qt::CaseInsensitive)==0)continue;
            const auto drawing=info.dir().filePath(info.completeBaseName()+".drwz");
            if(QFileInfo::exists(drawing)&&!files_.contains(drawing)&&!checked.contains(drawing))
                files_<<drawing;
        }
        auto* layout=content_layout();
        layout->addWidget(new QLabel(tr("Check links in this folder and its subfolders")));
        auto dir=first.dir();
        do {
            scope_->addItem(dir.absolutePath());
        } while(dir.cdUp() && !dir.isRoot() && file_manager_can_write(settings_,working_,dir.absolutePath()));
        layout->addWidget(scope_);
        auto* row=new QHBoxLayout;
        row->addWidget(new QLabel(tr("Select characters in the sample name")),1);
        auto* add=new QPushButton(tr("Přidat"));
        auto* remove=new QPushButton(tr("Odebrat"));
        row->addWidget(add);row->addWidget(remove);layout->addLayout(row);
        sample_->setText(first.completeBaseName());sample_->setReadOnly(true);
        sample_->setObjectName("batchRenameSample");layout->addWidget(sample_);
        rules_->setHorizontalHeaderLabels({tr("Od"),tr("Délka"),tr("Operation"),tr("Replacement or first number"),tr("Number step")});
        rules_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        rules_->horizontalHeader()->setSectionResizeMode(3,QHeaderView::Stretch);
        rules_->setFixedHeight(126);layout->addWidget(rules_);
        preview_->setHorizontalHeaderLabels({tr("Název souboru"),tr("New name")});
        preview_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        preview_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        preview_->setSelectionBehavior(QAbstractItemView::SelectRows);
        preview_->setObjectName("batchRenamePreview");layout->addWidget(preview_,1);
        backup_->setChecked(true);layout->addWidget(backup_);
        status_->setTextFormat(Qt::PlainText);status_->setWordWrap(true);
        auto* bottom=new QHBoxLayout;
        bottom->addWidget(status_,1);bottom->addWidget(check_);layout->addLayout(bottom);
        connect(scope_,&QComboBox::currentIndexChanged,this,[this]{refresh();});
        connect(sample_,&QLineEdit::selectionChanged,this,[this]{select_range();});
        connect(add,&QPushButton::clicked,this,[this,remove]{add_range();remove->setEnabled(true);});
        connect(remove,&QPushButton::clicked,this,[this,remove]{
            const int index=rules_->currentRow();
            if(index<0||ranges_.size()<2)return;
            ranges_.removeAt(index);rules_->removeRow(index);
            remove->setEnabled(ranges_.size()>1);refresh();
        });
        connect(check_,&QPushButton::clicked,this,[this]{inspect();});
        remove->setEnabled(false);add_range();
    }
};
} // namespace zima::app
