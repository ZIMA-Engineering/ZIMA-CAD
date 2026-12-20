#pragma once
#include <zima/assembly/fem_study.hpp>
#include <zima/ui/reference_cell.hpp>
#include <QComboBox>
#include <QHeaderView>
#include <QLabel>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace zima::app {
// Shared by Assembly study sources, condition targets and bonded endpoints.
// Fixed rows represent required replaceable endpoints; variable rows are a list.
class FemSourceTable final:public QWidget {
public:
    std::function<void()> changed,armed;
    std::function<QString(const assembly::FemSourceSelection&)> label;
    std::function<bool(const assembly::FemSourceSelection&)> available;
    FemSourceTable(std::vector<assembly::FemSourceSelection> sources,QWidget* parent,
            bool whole_parts=true,bool fixed=false):QWidget(parent),values_(std::move(sources)),fixed_(fixed) {
        auto* layout=new QVBoxLayout(this);layout->setContentsMargins(0,0,0,0);
        layout->setAlignment(Qt::AlignTop);setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Maximum);
        mode_=new QComboBox(this);mode_->setObjectName("femSourceSelectionMode");
        if(whole_parts)mode_->addItem(tr("Whole Part"),true);
        mode_->addItem(tr("Individual Body"),false);layout->addWidget(mode_);
        mode_->setVisible(whole_parts);
        table_=new QTableWidget(0,4,this);table_->setObjectName("femSources");
        table_->verticalHeader()->hide();table_->verticalHeader()->setDefaultSectionSize(32);
        table_->setSelectionMode(QAbstractItemView::NoSelection);table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        for(int column:{0,1,3}){table_->setColumnWidth(column,32);table_->horizontalHeader()->setSectionResizeMode(column,QHeaderView::Fixed);}
        table_->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
        ui::install_reference_cell_delegate(table_);layout->addWidget(table_);
        connect(table_,&QTableWidget::cellClicked,this,[this](int row,int column){if(column==2)arm(row);});
        connect(mode_,&QComboBox::currentIndexChanged,this,[this]{notify();});refresh();
    }
    const auto& values()const{return values_;}
    // Choosing an Assembly weld adds only its two resulting Bodies. Retain
    // already selected whole Parts and any unrelated source selections.
    void include_weld_bodies(const std::array<assembly::FemSourceSelection,2>& bodies) {
        if(fixed_)return;
        for(const auto& body:bodies)
            if(std::ranges::none_of(values_,[&](const auto& source){
                return source.instance_path==body.instance_path&&source.source_document_id==body.source_document_id&&
                    (source.body_id.empty()||source.body_id==body.body_id);
            }))values_.push_back(body);
        end_input();notify();
    }
    const auto& inspected()const{return inspected_;}
    bool active_input()const{return active_>=0;}
    bool whole_part()const{return mode_->currentData().toBool();}
    void arm(int row) {
        if(row<0||row>=int(values_.size()+(fixed_?0:1)))return;
        if(armed)armed();active_=row;refresh();notify();
    }
    void end_input(bool clear_inspection=false){active_=-1;if(clear_inspection)inspected_.clear();refresh();}
    bool accept(assembly::FemSourceSelection value) {
        if(!active_input()||value.instance_path.empty())return false;
        if(whole_part())value.body_id.clear();
        else if(value.body_id.empty())return false;
        if(available&&!available(value))return false;
        // A whole Part and one of its Bodies overlap; do not silently duplicate
        // material or transfer a reference to a different source document.
        for(std::size_t i=0;i<values_.size();++i)if(int(i)!=active_) {
            const auto& old=values_[i];
            if(old.instance_path==value.instance_path&&old.source_document_id==value.source_document_id&&
                    (old.body_id.empty()||value.body_id.empty()||old.body_id==value.body_id))return false;
        }
        if(active_==int(values_.size()))values_.push_back(std::move(value));else values_[active_]=std::move(value);
        active_=-1;inspected_.clear();refresh();notify();return true;
    }
    void refresh() {
        table_->setHorizontalHeaderLabels({"#",{},tr("Zdroj"),{}});
        table_->setRowCount(0);table_->setRowCount(int(values_.size()+(fixed_?0:1)));
        for(int row=0;row<table_->rowCount();++row) {
            const bool exists=row<int(values_.size());const auto value=exists?values_[row]:assembly::FemSourceSelection{};
            const bool filled=!value.instance_path.empty(),valid=filled&&(!available||available(value));
            table_->setItem(row,0,new QTableWidgetItem(QString::number(row+1)));
            auto* indicator=ui::build_reference_row_indicator([this,row,filled] {
                if(filled&&!fixed_){values_.erase(values_.begin()+row);inspected_.clear();}
                arm(row);
            });
            ui::set_reference_row_populated(indicator,filled&&!fixed_);
            indicator->setToolTip(filled&&!fixed_?tr("Remove this source from the selection."):tr("Vyberte…"));
            table_->setCellWidget(row,1,indicator);
            auto* field=new ui::ReferenceCellItem;table_->setItem(row,2,field);
            if(filled){field->set_reference(QString::fromStdString(value.instance_path));field->setText(label?label(value):tr("Zdroj"));field->set_missing(!valid);}
            else{field->clear_reference();field->setText(tr("Vyberte…"));}
            const bool inspected=std::ranges::find(inspected_,value)!=inspected_.end();
            field->set_active_input(active_==row);field->set_inspected(inspected);
            auto* eye=ui::build_reference_inspection_button(valid,inspected,[this,value](bool on){
                if(on)inspected_.push_back(value);else std::erase(inspected_,value);refresh();notify();});
            table_->setCellWidget(row,3,ui::centered_cell_widget(eye));
        }
        table_->setFixedHeight(std::min(5,table_->rowCount())*32+table_->horizontalHeader()->height()+4);
    }
protected:
    void changeEvent(QEvent* event)override {
        QWidget::changeEvent(event);if(event->type()==QEvent::LanguageChange) {
            if(mode_->count()==2)mode_->setItemText(0,tr("Whole Part"));
            mode_->setItemText(mode_->count()-1,tr("Individual Body"));refresh();
        }
    }
private:
    std::vector<assembly::FemSourceSelection> values_,inspected_;
    bool fixed_{};int active_{-1};QTableWidget* table_{};QComboBox* mode_{};
    void notify(){if(changed)changed();}
};
}
