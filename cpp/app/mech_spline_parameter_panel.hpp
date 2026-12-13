#pragma once
#include <zima/document/spline_catalog.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <QComboBox>
#include <QCheckBox>
#include <QEvent>
#include <QFormLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSpinBox>
#include <functional>
#include <algorithm>
#include <array>
#include <optional>
#include <cmath>

namespace zima::app {
class MechSplineParameterPanel final:public QWidget {
public:
    std::function<void()> changed;
    explicit MechSplineParameterPanel(document::MechSplineParameters value,QWidget* parent,bool editing=false)
        :QWidget(parent),pending_(std::move(value)),preserve_initial_size_(editing) {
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
        trim_=new QCheckBox(tr("Trim rotary runout to support cylinder"),this);
        trim_->setObjectName("mechSplineTrimRunout");trim_->setChecked(pending_.trim_runout);form_->addRow(trim_);
        connect(trim_,&QCheckBox::toggled,this,[this](bool value){pending_.trim_runout=value;notify();});
        error_=new QLabel(this);error_->setWordWrap(true);error_->setObjectName("mechSplineDraftError");form_->addRow(error_);
        connect(side_,&QComboBox::currentIndexChanged,this,[this](int n){pending_.internal=n==1;select();});
        connect(teeth_,&QSpinBox::valueChanged,this,[this](int n){pending_.teeth=n;notify();});
        connect(catalogue_,&QComboBox::currentIndexChanged,this,[this](int){
            const auto next=catalogue_->currentData().toString().toStdString();
            const bool same_sizes=document::spline_family(next)==document::SplineFamily::Involute||
                (next=="fine-involute"&&pending_.catalogue=="custom-fine-involute");
            if(next!="custom-fine-involute"&&(!same_sizes||document::custom_spline(next)||support_diameter_))
                pending_.row.clear();
            pending_.catalogue=next;select();
        });
        connect(size_,&QComboBox::currentIndexChanged,this,[this](int){
            pending_.row=size_->currentData().toString().toStdString();select();
        });
        refresh();ready_=true;
    }
    const document::MechSplineParameters& parameters()const{return pending_;}
    void update_derived(const document::MechSplineParameters& value){pending_=value;error_key_.clear();refresh();}
    void set_side_derived(bool value){side_->setEnabled(!value);}
    void clear_support() {
        if(!support_diameter_)return;
        support_key_.clear();support_diameter_.reset();refresh();
    }
    bool unmatched_support()const{return support_diameter_&&!document::custom_spline(pending_.catalogue)&&pending_.row.empty();}
    void set_support(std::string key,double diameter,bool internal) {
        if(support_key_==key&&support_diameter_==diameter&&pending_.internal==internal)return;
        const bool preserve=!support_diameter_&&preserve_initial_size_;
        preserve_initial_size_=false;
        support_key_=std::move(key);support_diameter_=diameter;pending_.internal=internal;
        if(!preserve&&!document::custom_spline(pending_.catalogue)) {
            const auto family=document::spline_family(pending_.catalogue);
            const document::SplineCatalogRow* selected=nullptr;
            for(bool preferred:{true,false}) {
                for(const auto& c:document::spline_catalogues()) {
                    if((c.id==pending_.catalogue)!=preferred||document::spline_family(c.id)!=family)continue;
                    for(const auto& row:c.rows)if(matches_support(row)) {
                        if(!selected||row.id==pending_.row)selected=&row;
                        if(row.id==pending_.row)break;
                    }
                    if(selected){pending_.catalogue=c.id;break;}
                }
                if(selected)break;
            }
            pending_.row=selected?selected->id:std::string{};
            if(selected){pending_.root_radius=std::min(pending_.root_radius,selected->root_radius_max);document::select_spline_size(pending_);}
        }
        refresh();
    }
    void set_draft_error(const char* key){error_key_=key;refresh();}
protected:
    void changeEvent(QEvent* event)override {
        QWidget::changeEvent(event);if(event->type()!=QEvent::LanguageChange)return;
        for(const auto& [widget,key]:labels_)static_cast<QLabel*>(form_->labelForField(widget))->setText(tr(key));
        trim_->setText(tr("Trim rotary runout to support cylinder"));
        side_->setItemText(0,tr("External spline (shaft)"));side_->setItemText(1,tr("Internal spline (hub)"));refresh();
    }
private:
    bool matches_support(const document::SplineCatalogRow& row)const {
        return !support_diameter_||std::abs(row.support(pending_.internal)-*support_diameter_)<=1e-6;
    }
    void add(const char* key,QWidget* widget){form_->addRow(tr(key),widget);labels_.emplace_back(widget,key);}
    ui::UnitDoubleSpinBox* number(const char* key,const char* name,double document::MechSplineParameters::*field) {
        auto* control=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,this);control->setObjectName(name);
        control->setRange(1e-5,1e6);control->set_display_decimals(ui::numeric_decimal_places(this));add(key,control);
        connect(control,&QDoubleSpinBox::valueChanged,this,[this,field](double n){pending_.*field=n;notify();});return control;
    }
    void notify(){if(ready_&&changed)changed();}
    void select() {
        try {
            if(!document::custom_spline(pending_.catalogue)) {
                const auto& all=document::spline_catalogues();
                const auto found=std::ranges::find(all,pending_.catalogue,&document::SplineCatalog::id);
                if(found!=all.end()&&!found->rows.empty()) {
                    if(pending_.row.empty())for(const auto& row:found->rows)
                        if(matches_support(row)){pending_.row=row.id;break;}
                    if(pending_.row.empty())throw std::invalid_argument("No nominal spline size matches the selected cylinder. Choose another series or Custom.");
                    const auto& row=document::spline_size(pending_.catalogue,pending_.row);
                    pending_.root_radius=std::min(pending_.root_radius,row.root_radius_max);
                }
            }
            document::select_spline_size(pending_);error_key_.clear();
        }catch(const std::exception& e){error_key_=e.what();}
        refresh();notify();
    }
    void refresh() {
        {const QSignalBlocker block(trim_);trim_->setChecked(pending_.trim_runout);}
        const QSignalBlocker side(side_),teeth(teeth_),catalogue(catalogue_),size(size_);
        side_->setCurrentIndex(pending_.internal?1:0);teeth_->setValue(pending_.teeth);
        const auto family=document::spline_family(pending_.catalogue);
        auto* size_label=static_cast<QLabel*>(form_->labelForField(size_));
        size_label->setText(tr("Nominal size")+(family==document::SplineFamily::Fine?QStringLiteral(" (Dₙ × z)"):
            family==document::SplineFamily::Involute?QStringLiteral(" (D × m × z)"):QString{}));
        catalogue_->clear();
        if(family==document::SplineFamily::Fine) {
            if((pending_.catalogue=="fine-involute"||pending_.catalogue=="custom-fine-involute")&&!pending_.row.empty()) {
                const auto beta=document::spline_size("fine-involute",pending_.row).beta_degrees;
                catalogue_->addItem(tr("Custom")+QStringLiteral(" · β = %1°").arg(beta),"custom-fine-involute");
            } else catalogue_->addItem(tr("Custom")+QStringLiteral(" · 60°"),"custom-fine");
        } else if(family==document::SplineFamily::Involute)
            catalogue_->addItem(tr("Custom"),pending_.catalogue=="involute-major"||
                pending_.catalogue=="custom-involute-major"?"custom-involute-major":"custom-involute");
        else catalogue_->addItem(tr("Custom"),QString{});
        for(const auto& c:document::spline_catalogues())if(document::spline_family(c.id)==family) {
            const auto series=c.id=="light"?tr("Light series"):c.id=="medium"?tr("Medium series"):
                c.id=="heavy"?tr("Heavy series"):c.id=="fine"?QStringLiteral("8–60 mm"):
                c.id=="fine-involute"?QStringLiteral("65–120 mm"):
                c.id=="involute"?tr("Flank centering"):tr("Major diameter centering");
            catalogue_->addItem(QString::fromStdString(c.standard)+" · "+series,QString::fromStdString(c.id));
        }
        catalogue_->setCurrentIndex(catalogue_->findData(QString::fromStdString(pending_.catalogue)));
        const auto row_key=QString::fromStdString(pending_.row);
        if(list_catalogue_!=pending_.catalogue||list_diameter_!=support_diameter_||
           list_internal_!=pending_.internal||(!row_key.isEmpty()&&size_->findData(row_key)<0)) {
            list_catalogue_=pending_.catalogue;list_diameter_=support_diameter_;list_internal_=pending_.internal;
            size_->clear();
            for(const auto& c:document::spline_catalogues())if(c.id==pending_.catalogue) {
                for(const auto& row:c.rows)if(matches_support(row)||row.id==pending_.row) {
                    const auto key=QString::fromStdString(row.id);
                    size_->addItem(family==document::SplineFamily::Straight?key:key.split('x').join(" × "),key);
                }
                for(const auto& row:c.retired_rows)if(row.id==pending_.row)
                    size_->addItem(tr("Custom")+QStringLiteral(" · ")+row_key,row_key);
            }
        }
        size_->setCurrentIndex(size_->findData(row_key));
        const bool custom=document::custom_spline(pending_.catalogue);size_->setEnabled(!custom);teeth_->setEnabled(custom);
        for(auto* control:{minor_,major_,width_})control->setEnabled(custom);
        const std::array<std::pair<QDoubleSpinBox*,double>,6> values{{{minor_,pending_.minor_diameter},{major_,pending_.major_diameter},
            {width_,pending_.tooth_width},{root_,pending_.root_radius},{cutter_,pending_.cutter_radius},{reach_,pending_.tool_offset}}};
        for(const auto& [control,value]:values){const QSignalBlocker block(control);control->setValue(value);}
        root_->setEnabled(custom||family==document::SplineFamily::Straight);
        reach_->setEnabled(!pending_.internal);
        error_->setText(error_key_.empty()?QString{}:tr(error_key_.c_str()));error_->setVisible(!error_key_.empty());
    }
    document::MechSplineParameters pending_;
    QFormLayout* form_{};QComboBox *side_{},*catalogue_{},*size_{};QSpinBox* teeth_{};
    ui::UnitDoubleSpinBox *minor_{},*major_{},*width_{},*root_{},*cutter_{},*reach_{};
    QLabel* error_{};bool ready_{};std::string error_key_;
    QCheckBox* trim_{};
    std::string list_catalogue_;std::optional<double> list_diameter_;bool list_internal_{};
    std::optional<double> support_diameter_;std::string support_key_;bool preserve_initial_size_{};
    std::vector<std::pair<QWidget*,const char*>> labels_;
};
}
