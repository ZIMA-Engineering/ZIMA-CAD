#pragma once
#include "resource_icon.hpp"
#include <zima/document/part_document.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <QFormLayout>
#include <QLabel>
#include <QSpinBox>
#include <QComboBox>
#include <QEvent>
#include <functional>
#include "mech_gear_pair_dialog.hpp"
#include <QMainWindow>
#include <QSignalBlocker>

namespace zima::app {
class MechGearParameterPanel final:public QWidget {
public:
    std::function<void()> changed;
    explicit MechGearParameterPanel(const document::HistoryContainer& initial,QWidget* parent)
        :QWidget(parent),pending_(initial) {
        setObjectName("mechGearParameters");
        form_=new QFormLayout(this);form_->setContentsMargins(0,0,0,0);
        const bool bevel=initial.mech_gear.kind==document::gear_geometry::Kind::Bevel;
        const bool wheel=initial.mech_gear.kind==document::gear_geometry::Kind::WormWheel;
        const bool worm=wheel||initial.mech_gear.kind==document::gear_geometry::Kind::Worm;
        number(worm?QT_TR_NOOP("Axial module"):bevel?QT_TR_NOOP("Module at reference section"):QT_TR_NOOP("Normal module"),"gear_module",ui::InputQuantity::Length,1e-5,1e6,.1);
        if(!worm||wheel) {
        auto* teeth=new QSpinBox(this);teeth->setObjectName("gear_teeth");teeth->setRange(2,1000);
        teeth->setValue(static_cast<int>(initial.mech_gear.teeth));add(QT_TR_NOOP("Tooth count"),teeth);
        teeth->setEnabled(!initial.value_locks.contains("gear_teeth"));
        connect(teeth,&QSpinBox::valueChanged,this,[this](int n){pending_.mech_gear.teeth=static_cast<unsigned>(n);notify();});
        }
        if(worm) {
            auto* starts=new QSpinBox(this);starts->setObjectName("gear_worm_starts");starts->setRange(1,100);
            starts->setValue(static_cast<int>(initial.mech_gear.worm_starts));add(QT_TR_NOOP("Number of starts"),starts);
            starts->setEnabled(!initial.value_locks.contains("gear_worm_starts"));
            connect(starts,&QSpinBox::valueChanged,this,[this](int value){document::assign_gear_parameter(pending_,"gear_worm_starts",value);notify();});
            number(QT_TR_NOOP("Diameter quotient q"),"gear_worm_diameter_quotient",ui::InputQuantity::Scalar,1e-5,1e6,.5);
            hand_=new QComboBox(this);hand_->setObjectName("gear_worm_hand");
            hand_->addItem(resource_foreground_icon("rotation-clockwise"),tr("Right-hand"),1);hand_->addItem(resource_foreground_icon("rotation-counterclockwise"),tr("Left-hand"),-1);
            hand_->setCurrentIndex(hand_->findData(initial.mech_gear.worm_hand));add(QT_TR_NOOP("Handedness"),hand_);
            hand_->setEnabled(!initial.value_locks.contains("gear_worm_hand"));
            connect(hand_,&QComboBox::currentIndexChanged,this,[this]{document::assign_gear_parameter(pending_,"gear_worm_hand",hand_->currentData().toInt());notify();});
            derived(QT_TR_NOOP("Lead per revolution"),"gear_worm_lead",ui::InputQuantity::Length);
            update_derived();
        }
        number(worm?QT_TR_NOOP("Axial pressure angle"):QT_TR_NOOP("Normal pressure angle"),"gear_pressure_angle",ui::InputQuantity::Angle,0.001,89.999);
        const bool internal=initial.mech_gear.kind==document::gear_geometry::Kind::Internal;
        if(!internal&&!bevel&&!worm)number(QT_TR_NOOP("Helix angle (+ right / − left)"),"gear_helix_angle",ui::InputQuantity::Angle,-89.999,89.999);
        if(bevel) {
            auto* mate=new QSpinBox(this);mate->setObjectName("gear_mating_teeth");mate->setRange(2,1000);
            mate->setValue(static_cast<int>(initial.mech_gear.mating_teeth));add(QT_TR_NOOP("Mating gear tooth count"),mate);
            mate->setEnabled(!initial.value_locks.contains("gear_mating_teeth"));
            connect(mate,&QSpinBox::valueChanged,this,[this](int n){document::assign_gear_parameter(pending_,"gear_mating_teeth",n);notify();});
            number(QT_TR_NOOP("Angle between shaft axes"),"gear_shaft_angle",ui::InputQuantity::Angle,.001,179.999);
            derived(QT_TR_NOOP("Pitch cone angle"),"gear_pitch_cone_angle",ui::InputQuantity::Angle);
            derived(QT_TR_NOOP("Distance to pitch apex"),"gear_apex_distance",ui::InputQuantity::Length);
            update_derived();
        }
        if(!worm)number(QT_TR_NOOP("Profile shift coefficient"),"gear_shift",ui::InputQuantity::Scalar,-100,100,.05);
        number(QT_TR_NOOP("Width in positive Z"),"side0_length",ui::InputQuantity::Length,0,1e6);
        number(QT_TR_NOOP("Width in negative Z"),"side1_length",ui::InputQuantity::Length,0,1e6);
        number(wheel?QT_TR_NOOP("Worm cutter depth coefficient"):bevel?QT_TR_NOOP("Crown cutter depth coefficient"):internal?QT_TR_NOOP("Pinion cutter addendum coefficient"):QT_TR_NOOP("Rack cutting depth coefficient"),"gear_cutter_depth",ui::InputQuantity::Scalar,1e-5,100,.05);
        number(wheel?QT_TR_NOOP("Worm cutter tip radius coefficient"):bevel?QT_TR_NOOP("Crown cutter tip radius coefficient"):internal?QT_TR_NOOP("Pinion cutter tip radius coefficient"):QT_TR_NOOP("Rack tip radius coefficient"),"gear_cutter_radius",ui::InputQuantity::Scalar,0,100,.05);
        if(internal) {
            auto* cutter=new QSpinBox(this);cutter->setObjectName("gear_pinion_cutter_teeth");cutter->setRange(2,1000);
            cutter->setValue(static_cast<int>(initial.mech_gear.pinion_cutter_teeth));add(QT_TR_NOOP("Pinion cutter tooth count"),cutter);
            cutter->setEnabled(!initial.value_locks.contains("gear_pinion_cutter_teeth"));
            connect(cutter,&QSpinBox::valueChanged,this,[this](int n){document::assign_gear_parameter(pending_,"gear_pinion_cutter_teeth",n);notify();});
            number(QT_TR_NOOP("Pinion cutter profile shift"),"gear_pinion_cutter_shift",ui::InputQuantity::Scalar,-100,100,.05);
            number(QT_TR_NOOP("Rim thickness beyond the root"),"gear_rim_thickness",ui::InputQuantity::Length,1e-5,1e6);
        }
        if(!worm)number(QT_TR_NOOP("Tip shortening coefficient"),"gear_tip_shortening",ui::InputQuantity::Scalar,0,100,.05);
        number(QT_TR_NOOP("Reference tooth thickness reduction"),"gear_thickness_reduction",ui::InputQuantity::Length,0,1e6,.01);
        if(!bevel&&!worm) {
        pair_=new QPushButton(tr("Calculate for mating gear…"),this);pair_->setObjectName("gearPairCalculation");
        pair_->setEnabled(!initial.value_locks.contains("gear_shift"));form_->addRow(pair_);
        connect(pair_,&QPushButton::clicked,this,[this]{
            QWidget* owner=this;while(owner->parentWidget()&&!qobject_cast<QMainWindow*>(owner))owner=owner->parentWidget();
            auto* dialog=new MechGearPairDialog(pending_.mech_gear,[this](double value){
                auto* field=findChild<QDoubleSpinBox*>("gear_shift");
                const QSignalBlocker blocker(field);field->setValue(value);
                document::assign_gear_parameter(pending_,"gear_shift",value);notify();
            },owner);
            dialog->setAttribute(Qt::WA_DeleteOnClose);dialog->setWindowModality(Qt::WindowModal);
            connect(this,&QObject::destroyed,dialog,&QObject::deleteLater);dialog->show();
        });
        }
        error_=new QLabel(this);error_->setWordWrap(true);error_->setObjectName("mechGearDraftError");
        form_->addRow(error_);error_->hide();
    }
    void apply(document::HistoryContainer& value)const {value.mech_gear=pending_.mech_gear;value.feature.sides=pending_.feature.sides;}
    void set_draft_error(const char* key){error_key_=key;error_->setText(tr(key));error_->setVisible(!error_key_.empty());}
    bool set_width(const std::string& key,double value) {
        if(key!="side0_length"&&key!="side1_length")return false;
        auto* field=findChild<QDoubleSpinBox*>(QString::fromStdString(key));
        if(!field||!field->isEnabled())return false;field->setValue(value);return true;
    }
protected:
    void changeEvent(QEvent* event)override {
        QWidget::changeEvent(event);if(event->type()!=QEvent::LanguageChange)return;
        for(const auto& [widget,key]:labels_)static_cast<QLabel*>(form_->labelForField(widget))->setText(tr(key));
        error_->setText(tr(error_key_.c_str()));
        if(pair_)pair_->setText(tr("Calculate for mating gear…"));
        if(hand_){hand_->setItemText(0,tr("Right-hand"));hand_->setItemText(1,tr("Left-hand"));}
        if(pending_.mech_gear.kind==document::gear_geometry::Kind::Bevel)
            for(auto* field:derived_)field->setToolTip(tr("The pitch apex is on local negative Z. The reference circle lies in Z = 0."));
    }
private:
    void add(const char* key,QWidget* widget){form_->addRow(tr(key),widget);labels_.emplace_back(widget,key);}
    void number(const char* label,const char* key,ui::InputQuantity quantity,double minimum,double maximum,double step=1) {
        auto* control=new ui::UnitDoubleSpinBox(quantity,this);control->setObjectName(key);control->setRange(minimum,maximum);
        control->setSingleStep(step);
        control->set_display_decimals(ui::numeric_decimal_places(this));
        const auto values=document::gear_parameter_values(pending_);
        const auto found=std::ranges::find(values,std::string(key),&document::GearParameterValue::key);
        control->setValue(found->value);control->setEnabled(!pending_.value_locks.contains(key));add(label,control);
        // Unchanged fields retain the exact native value, regardless of display rounding.
        connect(control,&QDoubleSpinBox::valueChanged,this,[this,key](double value){
            document::assign_gear_parameter(pending_,key,value);notify();
        });
    }
    void derived(const char* label,const char* key,ui::InputQuantity quantity) {
        auto* field=new ui::UnitDoubleSpinBox(quantity,this);field->setObjectName(key);field->setRange(0,1e15);
        field->set_display_decimals(ui::numeric_decimal_places(this));field->setReadOnly(true);
        field->setButtonSymbols(QAbstractSpinBox::NoButtons);field->setFocusPolicy(Qt::NoFocus);
        if(pending_.mech_gear.kind==document::gear_geometry::Kind::Bevel)
            field->setToolTip(tr("The pitch apex is on local negative Z. The reference circle lies in Z = 0."));
        add(label,field);derived_.push_back(field);
    }
    void update_derived() {
        if(derived_.empty())return;
        const auto values=document::gear_parameter_values(pending_);
        for(auto* field:derived_) {
            const auto found=std::ranges::find(values,field->objectName().toStdString(),&document::GearParameterValue::key);
            if(found!=values.end())field->setValue(found->value);
        }
    }
    void notify(){update_derived();if(changed)changed();}
    document::HistoryContainer pending_;
    QFormLayout* form_{};QLabel* error_{};std::string error_key_;
    QPushButton* pair_{};
    QComboBox* hand_{};
    std::vector<ui::UnitDoubleSpinBox*> derived_;
    std::vector<std::pair<QWidget*,const char*>> labels_;
};
}
