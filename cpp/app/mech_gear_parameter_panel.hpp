#pragma once
#include "resource_icon.hpp"
#include <zima/document/sprocket_geometry.hpp>
#include <zima/document/part_document.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <QFormLayout>
#include <QLabel>
#include <QSpinBox>
#include <QComboBox>
#include <QCheckBox>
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
        if(initial.mech_gear.kind==document::gear_geometry::Kind::Sprocket) {
            sprocket_controls();finish();return;
        }
        if(document::gear_geometry::is_face_milled(initial.mech_gear.kind)) {
            face_milled_controls();finish();return;
        }
        const bool bevel=initial.mech_gear.kind==document::gear_geometry::Kind::Bevel;
        const bool rack=initial.mech_gear.kind==document::gear_geometry::Kind::Rack;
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
        const bool internal=document::gear_geometry::is_internal(initial.mech_gear.kind);
        const bool internal_helical=initial.mech_gear.kind==document::gear_geometry::Kind::InternalHelical;
        if((!internal||internal_helical)&&!bevel&&!worm&&!rack)number(initial.mech_gear.kind==document::gear_geometry::Kind::Herringbone?
            QT_TR_NOOP("Upper-half helix angle (+ right / − left)"):QT_TR_NOOP("Helix angle (+ right / − left)"),
            "gear_helix_angle",ui::InputQuantity::Angle,-89.999,89.999);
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
        if(!worm&&!rack)number(QT_TR_NOOP("Profile shift coefficient"),"gear_shift",ui::InputQuantity::Scalar,-100,100,.05);
        if(initial.mech_gear.kind==document::gear_geometry::Kind::Herringbone) {
            number(QT_TR_NOOP("Total width, symmetric about XY"),"gear_width",ui::InputQuantity::Length,0,1e6);
            if(initial.value_locks.contains("side0_length")||initial.value_locks.contains("side1_length"))
                findChild<QDoubleSpinBox*>("gear_width")->setEnabled(false);
            auto* groove=new QCheckBox(this);groove->setObjectName("gear_herringbone_groove");
            groove->setChecked(initial.mech_gear.herringbone_groove);
            groove->setEnabled(!initial.value_locks.contains("gear_herringbone_groove"));
            add(QT_TR_NOOP("Central tool-relief groove"),groove);
            number(QT_TR_NOOP("Central groove width"),"gear_herringbone_groove_width",ui::InputQuantity::Length,0,1e6);
            number(QT_TR_NOOP("Groove depth below tooth root"),"gear_herringbone_groove_depth",ui::InputQuantity::Length,0,1e6,.1);
            number(QT_TR_NOOP("Smooth reversal width"),"gear_herringbone_transition_width",ui::InputQuantity::Length,.001,1e6);
            number(QT_TR_NOOP("Central finishing width"),"gear_herringbone_relief_width",ui::InputQuantity::Length,.001,1e6);
            number(QT_TR_NOOP("Central flank relief (pitch-circle arc)"),"gear_herringbone_flank_relief",ui::InputQuantity::Length,0,1e6,.05);
            const auto update_groove=[this,groove]{
                for(const auto* key:{"gear_herringbone_groove_width","gear_herringbone_groove_depth"})
                    findChild<QDoubleSpinBox*>(key)->setEnabled(groove->isChecked()&&!pending_.value_locks.contains(key));
                for(const auto* key:{"gear_herringbone_transition_width","gear_herringbone_relief_width","gear_herringbone_flank_relief"})
                    findChild<QDoubleSpinBox*>(key)->setEnabled(!groove->isChecked()&&!pending_.value_locks.contains(key));
            };
            update_groove();
            connect(groove,&QCheckBox::toggled,this,[this,update_groove](bool enabled){
                document::assign_gear_parameter(pending_,"gear_herringbone_groove",enabled?1:0);update_groove();notify();});
        }else{
            number(QT_TR_NOOP("Width in positive Z"),"side0_length",ui::InputQuantity::Length,0,1e6);
            number(QT_TR_NOOP("Width in negative Z"),"side1_length",ui::InputQuantity::Length,0,1e6);
        }
        number(rack?QT_TR_NOOP("Rack dedendum coefficient"):wheel?QT_TR_NOOP("Worm cutter depth coefficient"):bevel?QT_TR_NOOP("Crown cutter depth coefficient"):internal?QT_TR_NOOP("Pinion cutter addendum coefficient"):QT_TR_NOOP("Rack cutting depth coefficient"),"gear_cutter_depth",ui::InputQuantity::Scalar,1e-5,100,.05);
        number(rack?QT_TR_NOOP("Rack root radius coefficient"):wheel?QT_TR_NOOP("Worm cutter tip radius coefficient"):bevel?QT_TR_NOOP("Crown cutter tip radius coefficient"):internal_helical?
            QT_TR_NOOP("Transverse pinion-cutter tip radius / normal module"):internal?QT_TR_NOOP("Pinion cutter tip radius coefficient"):QT_TR_NOOP("Rack tip radius coefficient"),"gear_cutter_radius",ui::InputQuantity::Scalar,0,100,.05);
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
        if(rack) {
            number(QT_TR_NOOP("Base thickness below the root"),"gear_rim_thickness",ui::InputQuantity::Length,1e-5,1e6);
            derived(QT_TR_NOOP("Rack length"),"gear_rack_length",ui::InputQuantity::Length);
            derived(QT_TR_NOOP("Tooth pitch"),"gear_pitch",ui::InputQuantity::Length);update_derived();
        }
        if(!bevel&&!worm&&!rack) {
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
        finish();
    }
    void apply(document::HistoryContainer& value)const {value.mech_gear=pending_.mech_gear;value.feature.sides=pending_.feature.sides;}
    void set_draft_error(const char* key){error_key_=key;error_->setText(tr(key));error_->setVisible(!error_key_.empty());}
    bool set_width(const std::string& key,double value) {
        if(key!="side0_length"&&key!="side1_length"&&key!="gear_width")return false;
        const bool centered=pending_.mech_gear.kind==document::gear_geometry::Kind::Herringbone||
            pending_.mech_gear.kind==document::gear_geometry::Kind::Sprocket;
        auto* field=findChild<QDoubleSpinBox*>(centered?QStringLiteral("gear_width"):QString::fromStdString(key));
        if(centered&&key!="gear_width")value*=2;
        if(!field||!field->isEnabled()||value<field->minimum()||value>field->maximum())return false;field->setValue(value);return true;
    }
protected:
    void changeEvent(QEvent* event)override {
        QWidget::changeEvent(event);if(event->type()!=QEvent::LanguageChange)return;
        for(const auto& [widget,key]:labels_)static_cast<QLabel*>(form_->labelForField(widget))->setText(tr(key));
        error_->setText(tr(error_key_.c_str()));
        if(pair_)pair_->setText(tr("Calculate for mating gear…"));
        if(hand_){hand_->setItemText(0,tr("Right-hand"));hand_->setItemText(1,tr("Left-hand"));}
        if(member_){member_->setItemText(0,tr("Pinion"));member_->setItemText(1,tr("Wheel"));}
        if(pending_.mech_gear.kind==document::gear_geometry::Kind::Bevel)
            for(auto* field:derived_)field->setToolTip(tr("The pitch apex is on local negative Z. The reference circle lies in Z = 0."));
    }
private:
    void finish(){error_=new QLabel(this);error_->setWordWrap(true);error_->setObjectName("mechGearDraftError");form_->addRow(error_);error_->hide();}
    void sprocket_controls() {
        auto* chain=new QComboBox(this);chain->setObjectName("gear_chain_size");
        for(const auto& row:document::sprocket::chains)chain->addItem(row.name,row.size);
        chain->setCurrentIndex(chain->findData(pending_.mech_gear.chain_size));
        add(QT_TR_NOOP("Simplex roller chain"),chain);
        auto* teeth=new QSpinBox(this);teeth->setObjectName("gear_teeth");
        teeth->setRange(document::sprocket::min_teeth,document::sprocket::max_teeth);
        teeth->setValue(int(pending_.mech_gear.teeth));add(QT_TR_NOOP("Tooth count"),teeth);
        teeth->setEnabled(!pending_.value_locks.contains("gear_teeth"));
        connect(teeth,&QSpinBox::valueChanged,this,[this](int value){
            document::assign_gear_parameter(pending_,"gear_teeth",value);notify();
        });
        number(QT_TR_NOOP("Total width, symmetric about XY"),"gear_width",ui::InputQuantity::Length,.001,100,.1);
        auto* width=findChild<QDoubleSpinBox*>("gear_width");
        width->setEnabled(width->isEnabled()&&!pending_.value_locks.contains("side0_length")&&
            !pending_.value_locks.contains("side1_length"));
        connect(chain,&QComboBox::currentIndexChanged,this,[this,chain,width] {
            auto& gear=pending_.mech_gear;
            const auto nominal=document::sprocket::nominal_width(document::sprocket::chain(gear.chain_size));
            gear.chain_size=chain->currentData().toUInt();
            // Keep an explicitly edited width across chain changes.
            if(width->isEnabled()&&std::abs(pending_.feature.sides[0].length*2-nominal)<1e-10) {
                const auto next=document::sprocket::nominal_width(document::sprocket::chain(gear.chain_size));
                document::assign_gear_parameter(pending_,"gear_width",next);
                const QSignalBlocker blocker(width);width->setValue(next);
            }
            notify();
        });
        derived(QT_TR_NOOP("Chain pitch"),"gear_pitch",ui::InputQuantity::Length);
        derived(QT_TR_NOOP("Roller diameter"),"gear_roller_diameter",ui::InputQuantity::Length);
        derived(QT_TR_NOOP("Inner chain width"),"gear_inner_width",ui::InputQuantity::Length);
        derived(QT_TR_NOOP("Pitch diameter"),"gear_reference_diameter",ui::InputQuantity::Length);
        derived(QT_TR_NOOP("Tip diameter"),"gear_tip_diameter",ui::InputQuantity::Length);
        derived(QT_TR_NOOP("Root diameter"),"gear_root_diameter",ui::InputQuantity::Length);
        update_derived();
    }
    void face_milled_controls() {
        member_=new QComboBox(this);member_->setObjectName("gear_face_milled_wheel");
        member_->addItem(tr("Pinion"),0);member_->addItem(tr("Wheel"),1);
        member_->setCurrentIndex(pending_.mech_gear.face_milled_wheel?1:0);add(QT_TR_NOOP("Gear pair member"),member_);
        member_->setEnabled(!pending_.value_locks.contains("gear_face_milled_wheel")&&
            !pending_.value_locks.contains("gear_teeth")&&!pending_.value_locks.contains("gear_mating_teeth"));
        const auto teeth=[&](const char* label,const char* key,unsigned value) {
            auto* control=new QSpinBox(this);control->setObjectName(key);control->setRange(2,1000);control->setValue(int(value));
            control->setEnabled(!pending_.value_locks.contains(key));add(label,control);
            connect(control,&QSpinBox::valueChanged,this,[this,key](int n){document::assign_gear_parameter(pending_,key,n);notify();});
        };
        teeth(QT_TR_NOOP("Tooth count"),"gear_teeth",pending_.mech_gear.teeth);
        teeth(QT_TR_NOOP("Mating gear tooth count"),"gear_mating_teeth",pending_.mech_gear.mating_teeth);
        connect(member_,&QComboBox::currentIndexChanged,this,[this] {
            document::assign_gear_parameter(pending_,"gear_face_milled_wheel",member_->currentData().toInt());
            auto* own=findChild<QSpinBox*>("gear_teeth");auto* mate=findChild<QSpinBox*>("gear_mating_teeth");
            const QSignalBlocker first(own),second(mate);own->setValue(int(pending_.mech_gear.teeth));mate->setValue(int(pending_.mech_gear.mating_teeth));notify();
        });
        number(QT_TR_NOOP("Normal module"),"gear_module",ui::InputQuantity::Length,1e-5,1e6,.1);
        number(QT_TR_NOOP("Normal pressure angle"),"gear_pressure_angle",ui::InputQuantity::Angle,.001,89.999);
        number(QT_TR_NOOP("Pinion spiral angle (+ right / − left)"),"gear_helix_angle",ui::InputQuantity::Angle,-89.999,89.999);
        if(pending_.mech_gear.kind==document::gear_geometry::Kind::Hypoid)
            number(QT_TR_NOOP("Shaft offset"),"gear_face_mill_offset",ui::InputQuantity::Length,0,1e6);
        number(QT_TR_NOOP("Face width towards heel"),"side0_length",ui::InputQuantity::Length,0,1e6);
        number(QT_TR_NOOP("Face width towards toe"),"side1_length",ui::InputQuantity::Length,0,1e6);
        number(QT_TR_NOOP("Face mill radius"),"gear_face_mill_radius",ui::InputQuantity::Length,1e-5,1e6);
        number(QT_TR_NOOP("Cutter point width"),"gear_face_mill_point_width",ui::InputQuantity::Length,1e-5,1e6,.1);
        number(QT_TR_NOOP("Working depth coefficient"),"gear_cutter_depth",ui::InputQuantity::Scalar,1e-5,100,.05);
        number(QT_TR_NOOP("Cutter corner radius / normal module"),"gear_cutter_radius",ui::InputQuantity::Scalar,0,100,.05);
        number(QT_TR_NOOP("Wheel share of working depth"),"gear_face_mill_wheel_addendum",ui::InputQuantity::Scalar,.001,.999,.01);
        number(QT_TR_NOOP("Clearance / normal module"),"gear_face_mill_clearance",ui::InputQuantity::Scalar,0,100,.01);
        derived(QT_TR_NOOP("Pitch diameter"),"gear_reference_diameter",ui::InputQuantity::Length);
        derived(QT_TR_NOOP("Pitch cone angle"),"gear_pitch_cone_angle",ui::InputQuantity::Angle);
        derived(QT_TR_NOOP("Distance to pitch apex"),"gear_apex_distance",ui::InputQuantity::Length);
        derived(QT_TR_NOOP("Member spiral angle"),"gear_member_spiral_angle",ui::InputQuantity::Angle);
        derived(QT_TR_NOOP("Angle between shaft axes"),"gear_shaft_angle",ui::InputQuantity::Angle);
        update_derived();
    }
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
        auto* field=new ui::UnitDoubleSpinBox(quantity,this);field->setObjectName(key);field->setRange(quantity==ui::InputQuantity::Angle?-1e15:0,1e15);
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
    QComboBox* member_{};
    std::vector<ui::UnitDoubleSpinBox*> derived_;
    std::vector<std::pair<QWidget*,const char*>> labels_;
};
}
