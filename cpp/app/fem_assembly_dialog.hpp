#pragma once
#include "fem_source_table.hpp"
#include <zima/ui/properties_subwindow.hpp>
#include <QFormLayout>
#include <QGroupBox>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>

namespace zima::app {
class FemAssemblyDialog final:public ui::PropertiesSubWindow {
public:
    std::function<void()> changed;
    FemAssemblyDialog(assembly::FemStudy value,std::function<void(assembly::FemStudy)> commit,QWidget* parent)
        :PropertiesSubWindow(tr("Assembly FEM properties"),parent),initial_(std::move(value)),commit_(std::move(commit)) {
        setObjectName("femAssemblyDialog");setAttribute(Qt::WA_DeleteOnClose);setProperty("expandBottomTable",true);
        auto* form=new QFormLayout;form_=form;name_=new QLineEdit(QString::fromStdString(initial_.name),this);
        name_->setObjectName("femStudyName");form->addRow(tr("Název"),name_);content_layout()->addLayout(form);
        sources_=new FemSourceTable(initial_.sources,this);sources_->setObjectName("femStudySources");content_layout()->addWidget(sources_);
        bind(sources_);
        explanation_=new QLabel(tr("Geometry and material come from the selected Parts. Touching Bodies transfer load only through an explicit bonded connection."),this);
        explanation_->setWordWrap(true);content_layout()->addWidget(explanation_);
        scroll_=new QScrollArea(this);scroll_->setWidgetResizable(true);scroll_->setMinimumHeight(140);
        auto* container=new QWidget(scroll_);bonds_layout_=new QVBoxLayout(container);bonds_layout_->setAlignment(Qt::AlignTop);scroll_->setWidget(container);content_layout()->addWidget(scroll_,1);
        for(const auto& bond:initial_.connections)add_bond(bond);
        add_=new QPushButton(tr("Add bonded connection"),this);add_->setObjectName("femAddBond");content_layout()->addWidget(add_);
        connect(add_,&QPushButton::clicked,this,[this]{assembly::FemBondedConnection bond;bond.name=tr("Bonded connection").toStdString()+" "+std::to_string(bonds_.size()+1);add_bond(bond);notify();});
        status_=new QLabel(this);status_->setWordWrap(true);status_->setObjectName("femStudyStatus");content_layout()->addWidget(status_);
        set_initial_size({580,620});
    }
    assembly::FemStudy pending_value()const {
        auto value=initial_;value.name=name_->text().toStdString();value.sources=sources_->values();value.connections.clear();
        for(const auto& bond:bonds_) {auto next=bond.value;next.name=bond.name->text().toStdString();
            next.first=bond.sources->values().at(0);next.second=bond.sources->values().at(1);value.connections.push_back(std::move(next));}
        return value;
    }
    void set_catalog(std::function<QString(const assembly::FemSourceSelection&)> label,
            std::function<bool(const assembly::FemSourceSelection&)> available) {
        label_=std::move(label);available_=std::move(available);for(auto* table:tables()){table->label=label_;table->available=available_;table->refresh();}
    }
    bool active_input()const{for(auto* table:tables())if(table->active_input())return true;return false;}
    bool selecting_whole_part()const{for(auto* table:tables())if(table->active_input())return table->whole_part();return false;}
    bool accept_source(const assembly::FemSourceSelection& source){for(auto* table:tables())if(table->active_input())return table->accept(source);return false;}
    void end_input(){for(auto* table:tables())table->end_input(true);notify();}
    auto inspected_sources()const {std::vector<assembly::FemSourceSelection> result;for(auto* table:tables())result.insert(result.end(),table->inspected().begin(),table->inspected().end());return result;}
protected:
    void changeEvent(QEvent* event)override {
        PropertiesSubWindow::changeEvent(event);if(event->type()!=QEvent::LanguageChange||!status_)return;
        set_internal_title(tr("Assembly FEM properties"));
        if(auto* label=qobject_cast<QLabel*>(form_->labelForField(name_)))label->setText(tr("Název"));
        explanation_->setText(tr("Geometry and material come from the selected Parts. Touching Bodies transfer load only through an explicit bonded connection."));
        add_->setText(tr("Add bonded connection"));
        for(const auto& bond:bonds_){bond.group->setTitle(tr("Bonded connection"));if(auto* remove=bond.group->findChild<QPushButton*>("femRemoveBond"))remove->setText(tr("Remove connection"));}
    }
    bool submit()override {
        try{auto value=pending_value();assembly::validate_fem_study(value);commit_(std::move(value));return true;}
        catch(const std::exception& error){status_->setText(tr(error.what()));return false;}
    }
private:
    struct Bond {assembly::FemBondedConnection value;QGroupBox* group{};QLineEdit* name{};FemSourceTable* sources{};};
    assembly::FemStudy initial_;std::function<void(assembly::FemStudy)> commit_;
    std::function<QString(const assembly::FemSourceSelection&)> label_;
    std::function<bool(const assembly::FemSourceSelection&)> available_;
    QLineEdit* name_{};FemSourceTable* sources_{};QLabel *explanation_{},*status_{};QScrollArea* scroll_{};
    QPushButton* add_{};QVBoxLayout* bonds_layout_{};QFormLayout* form_{};std::vector<Bond> bonds_;
    std::vector<FemSourceTable*> tables()const{std::vector<FemSourceTable*> result{sources_};for(const auto& b:bonds_)result.push_back(b.sources);return result;}
    void notify(){if(changed)changed();}
    void bind(FemSourceTable* table) {
        table->label=label_;table->available=available_;
        table->armed=[this,table]{for(auto* other:tables())if(other!=table)other->end_input();};
        table->changed=[this]{notify();};
    }
    void add_bond(assembly::FemBondedConnection value) {
        auto* group=new QGroupBox(tr("Bonded connection"),this);auto* layout=new QVBoxLayout(group);
        group->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Maximum);layout->setAlignment(Qt::AlignTop);
        auto* row=new QHBoxLayout;auto* name=new QLineEdit(QString::fromStdString(value.name),group);name->setObjectName("femBondName");row->addWidget(name);
        auto* remove=new QPushButton(tr("Remove connection"),group);remove->setObjectName("femRemoveBond");row->addWidget(remove);layout->addLayout(row);
        auto* sources=new FemSourceTable({value.first,value.second},group,false,true);sources->setObjectName("femBondSources");layout->addWidget(sources);
        bonds_.push_back({std::move(value),group,name,sources});bind(sources);bonds_layout_->addWidget(group);
        connect(remove,&QPushButton::clicked,this,[this,group]{std::erase_if(bonds_,[&](const auto& bond){return bond.group==group;});group->deleteLater();notify();});
        sources->refresh();
    }
};
}
