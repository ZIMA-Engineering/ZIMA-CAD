#pragma once
#include <zima/document/feature_parameters.hpp>
#include <zima/ui/reference_cell.hpp>
#include <QTableWidget>
#include <QHeaderView>
#include <QVBoxLayout>
#include <QPushButton>
#include <QToolButton>
#include <QEvent>
#include <functional>

namespace zima::app {
// Optional per-side axis. Empty retains the authored Sketch axis contract.
class FeatureAxisInput final : public QWidget {
public:
    FeatureAxisInput(document::FeatureSideParameters& side,QWidget* parent):QWidget(parent),side_(side) {
        auto* rows=new QVBoxLayout(this);rows->setContentsMargins(0,0,0,0);
        table_=new QTableWidget(1,4,this);table_->horizontalHeader()->hide();table_->verticalHeader()->hide();
        table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);table_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        table_->horizontalHeader()->setMinimumSectionSize(0);
        for(int column:{0,1,3})table_->horizontalHeader()->setSectionResizeMode(column,QHeaderView::Fixed);
        table_->setColumnWidth(0,24);table_->setColumnWidth(1,28);table_->setColumnWidth(3,32);
        table_->verticalHeader()->setMinimumSectionSize(34);table_->verticalHeader()->setDefaultSectionSize(34);
        table_->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
        table_->setRowHeight(0,34);table_->setFixedHeight(34+2*table_->frameWidth());
        ui::install_reference_cell_delegate(table_);rows->addWidget(table_);
        connect(table_,&QTableWidget::cellClicked,this,[this](int,int column){if(column==2)begin_entry();});
        refresh();
    }
    QTableWidget* table() const {return table_;}
    void on_pick(std::function<void()> callback){pick_=std::move(callback);}
    void on_change(std::function<void()> callback){changed_=std::move(callback);}
    void on_inspection(std::function<void()> callback){inspection_=std::move(callback);}
    bool active() const {return active_;}
    bool inspected() const {return inspected_&&side_.rotation_axis.has_value();}
    const std::optional<document::FeatureRotationAxis>& value() const {return side_.rotation_axis;}
    void begin_entry(bool request=true){active_=true;refresh();if(request&&pick_)pick_();}
    void finish_entry(bool clear_inspection=false){active_=false;const bool notify=clear_inspection&&inspected_;if(clear_inspection)inspected_=false;refresh();if(notify&&inspection_)inspection_();}
    void assign(document::FeatureRotationAxis value,QString label={}) {
        side_.rotation_axis=std::move(value);label_=std::move(label);active_=false;inspected_=false;refresh();
        if(inspection_)inspection_();if(changed_)changed_();
    }
    void update_resolved(const std::optional<document::FeatureRotationAxis>& value) {
        if(!value||!side_.rotation_axis||value->reference!=side_.rotation_axis->reference||value==side_.rotation_axis)return;
        side_.rotation_axis=value;
        const bool clear_inspection=!value->available&&inspected_;
        if(!value->available)inspected_=false;
        refresh();
        if(clear_inspection&&inspection_)inspection_();
    }
    void refresh() {
        table_->clearContents();const bool populated=side_.rotation_axis.has_value();
        auto* number=new QTableWidgetItem(QStringLiteral("1"));number->setFlags(Qt::ItemIsEnabled);number->setTextAlignment(Qt::AlignCenter);table_->setItem(0,0,number);
        auto* indicator=ui::build_reference_row_indicator([this]{
            side_.rotation_axis.reset();label_.clear();inspected_=false;active_=true;refresh();
            if(inspection_)inspection_();if(changed_)changed_();if(pick_)pick_();
        });
        ui::set_reference_row_populated(indicator,populated);
        if(auto* clear=indicator->findChild<QPushButton*>())clear->setToolTip(tr("Zrušit referenci a použít osu ze skici"));
        table_->setCellWidget(0,1,ui::centered_cell_widget(indicator));
        const QString identity=populated?QString::fromStdString(side_.rotation_axis->reference.owner_id+" / "+side_.rotation_axis->reference.semantic_key):QString{};
        auto* field=new ui::ReferenceCellItem(populated?(label_.isEmpty()?identity:label_):tr("Osa ze skici"));
        if(populated)field->set_reference(identity);
        field->set_missing(populated&&!side_.rotation_axis->available);
        field->set_active_input(active_);field->setToolTip(tr("Vybrat osu, přímou hranu, oblouk, kružnici nebo válcovou plochu"));table_->setItem(0,2,field);
        auto* eye=ui::build_reference_inspection_button(populated&&side_.rotation_axis->available,inspected_,[this](bool on){inspected_=on;if(inspection_)inspection_();});
        table_->setCellWidget(0,3,ui::centered_cell_widget(eye));
    }
protected:
    void changeEvent(QEvent* event) override {QWidget::changeEvent(event);if(event->type()==QEvent::LanguageChange)refresh();}
private:
    document::FeatureSideParameters& side_;
    QTableWidget* table_{};bool active_{},inspected_{};QString label_;
    std::function<void()> pick_,changed_,inspection_;
};
}
