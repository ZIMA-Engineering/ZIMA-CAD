#pragma once
#include <zima/document/gear_pair.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <functional>
#include <optional>

namespace zima::app {
class MechGearPairDialog final:public ui::PropertiesSubWindow {
public:
    MechGearPairDialog(document::gear_geometry::Parameters first,
            std::function<void(double)> commit,QWidget* parent)
        :PropertiesSubWindow(tr("Fixed-center gear pair"),parent),first_(first),commit_(std::move(commit)) {
        setObjectName("gearPairDialog");set_initial_size({540,440});
        const bool internal=document::gear_geometry::is_internal(first.kind);
        auto* hint=new QLabel(tr(internal?
            "The internal gear and external pinion share the module and pressure angle. The pinion keeps its tooth count and profile shift. This calculates nominal zero-backlash operating geometry; verify the generated roots and actual pair clearance.":
            "Both gears use the same normal module and normal pressure angle, with equal helix angles of opposite hand. The mating gear keeps its tooth count and profile shift. This calculates nominal zero-backlash geometry; tooth thinning adds backlash."),this);
        hint->setWordWrap(true);content_layout()->addWidget(hint);
        auto* hand=new QLabel(tr("Mating helix angle: %1° (parallel axes)").arg(locale().toString((internal?1:-1)*first.helix_degrees,'f',3)),this);
        hand->setObjectName("gearMateHelix");content_layout()->addWidget(hand);
        auto* form=new QFormLayout;
        teeth_=new QSpinBox(this);teeth_->setObjectName("gearMateTeeth");teeth_->setRange(2,1000);teeth_->setValue(internal?std::max(2u,first.teeth/2):40);
        shift_=new ui::UnitDoubleSpinBox(ui::InputQuantity::Scalar,this);shift_->setObjectName("gearMateShift");shift_->setRange(-100,100);shift_->set_display_decimals(6);
        shift_->setSingleStep(.05);
        distance_=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,this);distance_->setObjectName("gearCenterDistance");distance_->setRange(.00001,1e9);distance_->set_display_decimals(6);
        distance_->setValue(first.module*(double(first.teeth)+(internal?-teeth_->value():teeth_->value()))*.5/std::cos(first.helix_degrees*std::numbers::pi/180.));
        form->addRow(tr("Mating gear tooth count"),teeth_);form->addRow(tr("Mating gear profile shift"),shift_);form->addRow(tr("Center distance"),distance_);
        result_=new QLabel(this);result_->setObjectName("gearPairResult");result_->setWordWrap(true);
        content_layout()->addLayout(form);content_layout()->addWidget(result_);
        auto* scope=new QLabel(tr("OK sets this gear's profile shift in Properties. Check root/tip clearance and contact for the completed pair."),this);
        scope->setWordWrap(true);content_layout()->addWidget(scope);
        if(document::gear_geometry::uses_cnc_herringbone(first)) {
            auto* machining=new QLabel(tr("The CNC pair also needs compatible reversal and finishing paths. This helper calculates only nominal profile shift; check the centre clearance on both finished gears."),this);
            machining->setWordWrap(true);content_layout()->addWidget(machining);
        }
        connect(teeth_,&QSpinBox::valueChanged,this,[this]{refresh();});
        connect(shift_,&QDoubleSpinBox::valueChanged,this,[this]{refresh();});
        connect(distance_,&QDoubleSpinBox::valueChanged,this,[this]{refresh();});refresh();
    }
protected:
    bool submit()override {refresh();if(!value_)return false;commit_(*value_);return true;}
private:
    void refresh(){
        value_.reset();
        try {
            const auto pair=document::gear_geometry::fixed_center_pair(first_,static_cast<unsigned>(teeth_->value()),shift_->value(),distance_->value());
            if(std::abs(pair.shift)>100)throw std::invalid_argument("Calculated profile shift is outside the editable range");
            value_=pair.shift;
            result_->setText(tr("This gear: x = %1\nOperating pressure angle: %2°\nRatio z2/z1: %3")
                .arg(locale().toString(pair.shift,'f',6)).arg(locale().toString(pair.operating_pressure_degrees,'f',6)).arg(locale().toString(pair.ratio,'f',6)));
        }catch(const std::exception& e){result_->setText(tr(e.what()));}
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(value_.has_value());
    }
    document::gear_geometry::Parameters first_;
    std::function<void(double)> commit_;
    std::optional<double> value_;
    QSpinBox* teeth_{};ui::UnitDoubleSpinBox *shift_{},*distance_{};QLabel* result_{};
};
}
