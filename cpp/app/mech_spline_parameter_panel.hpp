#pragma once
#include <zima/document/spline_catalog.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <QComboBox>
#include <QEvent>
#include <QFormLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSpinBox>
#include <functional>
#include <algorithm>
#include <array>

namespace zima::app {
class MechSplineParameterPanel final:public QWidget {
public:
    std::function<void()> changed;
    explicit MechSplineParameterPanel(document::MechSplineParameters value,QWidget* parent)
        :QWidget(parent),pending_(std::move(value)) {
        setObjectName("mechSplineParameters");
        form_=new QFormLayout(this);form_->setContentsMargins(0,0,0,0);
        side_=new QComboBox(this);side_->setObjectName("mechSplineSide");
        side_->addItems({tr("External spline (shaft)"),tr("Internal spline (hub)")});add(QT_TR_NOOP("Support"),side_);
        catalogue_=new QComboBox(this);catalogue_->setObjectName("mechSplineCatalogue");
        add(QT_TR_NOOP("Standard / series"),catalogue_);
        size_=new QComboBox(this);size_->setObjectName("mechSplineSize");add(QT_TR_NOOP("Nominal size"),size_);
        teeth_=new QSpinBox(this);teeth_->setRange(3,100);teeth_->setObjectName("mechSplineTeeth");
        add(QT_TR_NOOP("Tooth count"),teeth_);
        minor_=number(QT_TR_NOOP("Minor diameter"),"mechSplineMinor",&document::MechSplineParameters::minor_diameter);
        major_=number(QT_TR_NOOP("Major diameter"),"mechSplineMajor",&document::MechSplineParameters::major_diameter);
        width_=number(QT_TR_NOOP("Tooth width"),"mechSplineWidth",&document::MechSplineParameters::tooth_width);
        root_=number(QT_TR_NOOP("Root radius"),"mechSplineRoot",&document::MechSplineParameters::root_radius);root_->setMinimum(0.);
        cutter_=number(QT_TR_NOOP("Cutter radius"),"mechSplineCutter",&document::MechSplineParameters::cutter_radius);
        reach_=number(QT_TR_NOOP("Tool outline offset"),"mechSplineOffset",&document::MechSplineParameters::tool_offset);reach_->setMinimum(0.);
        error_=new QLabel(this);error_->setWordWrap(true);error_->setObjectName("mechSplineDraftError");form_->addRow(error_);
        connect(side_,&QComboBox::currentIndexChanged,this,[this](int n){pending_.internal=n==1;notify();});
        connect(teeth_,&QSpinBox::valueChanged,this,[this](int n){pending_.teeth=n;notify();});
        connect(catalogue_,&QComboBox::currentIndexChanged,this,[this](int){
            pending_.catalogue=catalogue_->currentData().toString().toStdString();pending_.row.clear();select();
        });
        connect(size_,&QComboBox::currentIndexChanged,this,[this](int){
            pending_.row=size_->currentData().toString().toStdString();select();
        });
        refresh();ready_=true;
    }
    const document::MechSplineParameters& parameters()const{return pending_;}
    void update_derived(const document::MechSplineParameters& value){pending_=value;error_key_.clear();refresh();}
    void set_side_derived(bool value){side_->setEnabled(!value);}
    void set_draft_error(const char* key){error_key_=key;refresh();}
protected:
    void changeEvent(QEvent* event)override {
        QWidget::changeEvent(event);if(event->type()!=QEvent::LanguageChange)return;
        for(const auto& [widget,key]:labels_)static_cast<QLabel*>(form_->labelForField(widget))->setText(tr(key));
        side_->setItemText(0,tr("External spline (shaft)"));side_->setItemText(1,tr("Internal spline (hub)"));refresh();
    }
private:
    void add(const char* key,QWidget* widget){form_->addRow(tr(key),widget);labels_.emplace_back(widget,key);}
    ui::UnitDoubleSpinBox* number(const char* key,const char* name,double document::MechSplineParameters::*field) {
        auto* control=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,this);control->setObjectName(name);
        control->setRange(1e-5,1e6);control->set_display_decimals(ui::numeric_decimal_places(this));add(key,control);
        connect(control,&QDoubleSpinBox::valueChanged,this,[this,field](double n){pending_.*field=n;notify();});return control;
    }
    void notify(){if(ready_&&changed)changed();}
    void select() {
        try {
            if(!pending_.catalogue.empty()) {
                const auto& all=document::spline_catalogues();
                const auto found=std::ranges::find(all,pending_.catalogue,&document::SplineCatalog::id);
                if(found!=all.end()&&!found->rows.empty()) {
                    if(pending_.row.empty())pending_.row=found->rows.front().id;
                    const auto& row=document::spline_size(pending_.catalogue,pending_.row);
                    pending_.root_radius=std::min(pending_.root_radius,row.root_radius_max);
                }
            }
            document::select_spline_size(pending_);error_key_.clear();
        }catch(const std::exception& e){error_key_=e.what();}
        refresh();notify();
    }
    void refresh() {
        const QSignalBlocker side(side_),teeth(teeth_),catalogue(catalogue_),size(size_);
        side_->setCurrentIndex(pending_.internal?1:0);teeth_->setValue(pending_.teeth);
        catalogue_->clear();catalogue_->addItem(tr("Custom"),QString{});
        for(const auto& c:document::spline_catalogues())catalogue_->addItem(QString::fromStdString(c.standard)+" · "+
            (c.id=="light"?tr("Light series"):c.id=="medium"?tr("Medium series"):tr("Heavy series")),QString::fromStdString(c.id));
        catalogue_->setCurrentIndex(catalogue_->findData(QString::fromStdString(pending_.catalogue)));
        size_->clear();
        for(const auto& c:document::spline_catalogues())if(c.id==pending_.catalogue)
            for(const auto& row:c.rows)size_->addItem(QString::fromStdString(row.id),QString::fromStdString(row.id));
        size_->setCurrentIndex(size_->findData(QString::fromStdString(pending_.row)));
        const bool custom=pending_.catalogue.empty();size_->setEnabled(!custom);teeth_->setEnabled(custom);
        for(auto* control:{minor_,major_,width_})control->setEnabled(custom);
        const std::array<std::pair<QDoubleSpinBox*,double>,6> values{{{minor_,pending_.minor_diameter},{major_,pending_.major_diameter},
            {width_,pending_.tooth_width},{root_,pending_.root_radius},{cutter_,pending_.cutter_radius},{reach_,pending_.tool_offset}}};
        for(const auto& [control,value]:values){const QSignalBlocker block(control);control->setValue(value);}
        reach_->setEnabled(!pending_.internal);
        error_->setText(error_key_.empty()?QString{}:tr(error_key_.c_str()));error_->setVisible(!error_key_.empty());
    }
    document::MechSplineParameters pending_;
    QFormLayout* form_{};QComboBox *side_{},*catalogue_{},*size_{};QSpinBox* teeth_{};
    ui::UnitDoubleSpinBox *minor_{},*major_{},*width_{},*root_{},*cutter_{},*reach_{};
    QLabel* error_{};bool ready_{};std::string error_key_;
    std::vector<std::pair<QWidget*,const char*>> labels_;
};
}
