#pragma once
#include <zima/document/part_document.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <QFormLayout>
#include <QLabel>
#include <QSpinBox>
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
        number(QT_TR_NOOP("Normal module"),"gear_module",ui::InputQuantity::Length,1e-5,1e6,.1);
        auto* teeth=new QSpinBox(this);teeth->setObjectName("gear_teeth");teeth->setRange(2,1000);
        teeth->setValue(static_cast<int>(initial.mech_gear.teeth));add(QT_TR_NOOP("Tooth count"),teeth);
        teeth->setEnabled(!initial.value_locks.contains("gear_teeth"));
        connect(teeth,&QSpinBox::valueChanged,this,[this](int n){pending_.mech_gear.teeth=static_cast<unsigned>(n);notify();});
        number(QT_TR_NOOP("Normal pressure angle"),"gear_pressure_angle",ui::InputQuantity::Angle,0.001,89.999);
        number(QT_TR_NOOP("Helix angle (+ right / − left)"),"gear_helix_angle",ui::InputQuantity::Angle,-89.999,89.999);
        number(QT_TR_NOOP("Profile shift coefficient"),"gear_shift",ui::InputQuantity::Scalar,-100,100,.05);
        number(QT_TR_NOOP("Width in positive Z"),"side0_length",ui::InputQuantity::Length,0,1e6);
        number(QT_TR_NOOP("Width in negative Z"),"side1_length",ui::InputQuantity::Length,0,1e6);
        number(QT_TR_NOOP("Rack cutting depth coefficient"),"gear_cutter_depth",ui::InputQuantity::Scalar,1e-5,100,.05);
        number(QT_TR_NOOP("Rack tip radius coefficient"),"gear_cutter_radius",ui::InputQuantity::Scalar,0,100,.05);
        number(QT_TR_NOOP("Tip shortening coefficient"),"gear_tip_shortening",ui::InputQuantity::Scalar,0,100,.05);
        number(QT_TR_NOOP("Reference tooth thickness reduction"),"gear_thickness_reduction",ui::InputQuantity::Length,0,1e6,.01);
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
        pair_->setText(tr("Calculate for mating gear…"));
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
    void notify(){if(changed)changed();}
    document::HistoryContainer pending_;
    QFormLayout* form_{};QLabel* error_{};std::string error_key_;
    QPushButton* pair_{};
    std::vector<std::pair<QWidget*,const char*>> labels_;
};
}
