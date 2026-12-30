// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "path_name_dialog.hpp"
#include <QLabel>
#include <QRadioButton>
#include <QRegularExpression>
#include <QFileInfo>

namespace zima::app {
class ComponentOriginDialog final : public ui::PropertiesSubWindow {
    QDir working_;
    QString existing_,suffix_;
    QRadioButton *link_,*copy_,*reuse_{};
    QLineEdit* name_;
public:
    ComponentOriginDialog(const QString& path,const QString& working,bool locked,bool writable,QWidget* owner,
            const QString& member={},bool configured=false)
        :PropertiesSubWindow(path.endsWith(".asmz",Qt::CaseInsensitive)?tr("Vložit komponentu"):tr("Insert Part"),owner),
          working_(working),suffix_(path.endsWith(".asmz",Qt::CaseInsensitive)?".asmz":".prtz") {
        setObjectName("componentOriginDialog");
        auto* layout=content_layout();
        const auto label=[&](const QString& text) {
            auto* field=new QLabel(this);
            field->setTextFormat(Qt::PlainText);
            field->setWordWrap(true);
            field->setText(text);
            field->setTextInteractionFlags(Qt::TextSelectableByMouse);
            layout->addWidget(field);
        };
        link_=new QRadioButton(locked?tr("Link to the original (read only)"):tr("Link to the original"),this);
        link_->setObjectName("componentOriginLink");
        link_->setChecked(true);
        layout->addWidget(link_);
        label(QDir::toNativeSeparators(path));
        layout->addSpacing(8);
        const QFileInfo original(path);
        const auto base=original.completeBaseName();
        existing_=working_.filePath(original.fileName());
        if(member.isEmpty()&&QFileInfo(existing_).isFile()&&QFileInfo(existing_)!=original) {
            reuse_=new QRadioButton(tr("Use existing working file %1").arg(original.fileName()),this);
            reuse_->setObjectName("componentOriginReuse");
            layout->addWidget(reuse_);
        }
        copy_=new QRadioButton(tr("Create an independent copy in the working directory"),this);
        copy_->setObjectName("componentOriginCopy");
        layout->addWidget(copy_);
        label(QDir::toNativeSeparators(working_.absolutePath()));
        auto stem=base;
        if(!member.isEmpty()) {
            if(stem.endsWith("-generated",Qt::CaseInsensitive))stem.chop(10);
            stem+="-"+member;
            stem.replace(QRegularExpression(R"([^\p{L}\p{N}_.+-])"),"_");
        }
        QString initial=stem;
        for(int i=2;working_.exists(suffix_==".asmz"?initial:initial+suffix_);++i)initial=stem+"-"+QString::number(i);
        auto* row=new QFormLayout;
        name_=new QLineEdit(initial,this);
        name_->setObjectName("componentOriginName");
        name_->setEnabled(false);
        row->addRow(tr("Name")+" ("+suffix_+")",name_);
        layout->addLayout(row);
        copy_->setEnabled(writable);
        if(!writable)label(tr("The working directory is read only."));
        connect(copy_,&QRadioButton::toggled,this,[this](bool on) {
            name_->setEnabled(on);
            if(on){name_->selectAll();name_->setFocus();}
        });
        if(configured) {
            link_->setEnabled(false);
            copy_->setChecked(true);
        }
        set_initial_size({620,0});
    }
    QString target;
    bool copying() const {return copy_->isChecked();}
protected:
    bool submit() override {
        if(link_->isChecked())return true;
        if(reuse_&&reuse_->isChecked()) {
            target=existing_;
            if(!QFileInfo(target).isFile())throw std::runtime_error(tr("File not found.").toStdString());
            return true;
        }
        if(!copy_->isChecked()||!copy_->isEnabled())return false;
        auto name=name_->text().trimmed();
        if(name.endsWith(suffix_,Qt::CaseInsensitive))name.chop(suffix_.size());
        validate_path_name(name);
        target=working_.filePath(suffix_==".asmz"?name:name+suffix_);
        if(QFileInfo::exists(target)||QFileInfo(target).isSymLink())
            throw std::runtime_error(tr("This file already exists. Choose a different name.").toStdString());
        return true;
    }
};
}
