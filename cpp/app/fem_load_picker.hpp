#pragma once
#include "fem_load_snapshot.hpp"
#include <zima/ui/decimal_spin_box.hpp>
#include <zima/document/fem_condition.hpp>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QSignalBlocker>
#include <functional>

namespace zima::app {
// Selecting a point previews a scalar. The ordinary condition fields
// change only on explicit transfer, and still use the same OK/Cancel.
class FemLoadPicker final : public QWidget {
    FemLoadSnapshot::Snapshot data_;
    ui::DecimalDoubleSpinBox* position_;
    QSlider* slider_;
    QLabel* preview_;
    QPushButton* take_;
    double value_{};
    bool angular() const {return data_->history.axis()==analysis::LoadAxis::Degrees;}
    void select(double x) {
        const auto& history=data_->history;
        const double lo=history.knots().front().position, hi=history.knots().back().position;
        const QSignalBlocker spin(position_),slide(slider_);
        position_->setValue(x);
        slider_->setEnabled(hi>lo);
        slider_->setValue(hi>lo?qRound(1000.*std::clamp((x-lo)/(hi-lo),0.,1.)):0);
        const auto raw=history.evaluate(x,x);
        const auto suffix=history.quantity()==analysis::LoadQuantity::PressureMPa?" MPa":
            history.quantity()==analysis::LoadQuantity::ForceN?" N":" W";
        value_=raw.value_or(0.);
        take_->setEnabled(raw&&std::abs(value_)<=1.e12&&(value_==0.||std::abs(value_)>=.5e-6));
        preview_->setText(locale().toString(value_,'g',8)+suffix);
    }
public:
    std::function<void(double)> use;
    explicit FemLoadPicker(FemLoadSnapshot::Snapshot source,QWidget* owner):QWidget(owner),data_(std::move(source)) {
        setObjectName("femLoadPicker");
        auto* row=new QHBoxLayout(this);
        row->setContentsMargins(0,0,0,0);
        position_=new ui::DecimalDoubleSpinBox(this);
        position_->setObjectName("femLoadPosition");
        position_->setDecimals(9);position_->setRange(-1.e100,1.e100);
        position_->setPrefix(angular()?"θ = ":"t = ");
        position_->setSuffix(angular()?" °":" s");
        position_->setMinimumWidth(150);position_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        slider_=new QSlider(Qt::Horizontal,this);slider_->setObjectName("femLoadRange");
        slider_->setRange(0,1000);
        preview_=new QLabel(this);
        take_=new QPushButton(this);take_->setObjectName("takeFemLoad");
        row->addWidget(position_,1);row->addWidget(slider_,1);row->addWidget(preview_);row->addWidget(take_);
        connect(position_,&QDoubleSpinBox::valueChanged,this,[this](double x){select(x);});
        connect(slider_,&QSlider::valueChanged,this,[this](int i){
            const auto& knots=data_->history.knots();
            select(std::lerp(knots.front().position,knots.back().position,i/1000.));
        });
        connect(take_,&QPushButton::clicked,this,[this]{if(use)use(value_);});
        select(data_->coordinate);
        retranslate();
    }
    void retranslate() {
        take_->setText(tr("Use value"));
        setToolTip(tr("Copied load history. Select a point. Only the value shown in the FEM field is saved."));
    }
    bool matches(document::FemConditionKind kind) const {
        using Q=analysis::LoadQuantity;
        using K=document::FemConditionKind;
        const auto q=data_->history.quantity();
        return (q==Q::ForceN&&kind==K::Force)||(q==Q::PressureMPa&&kind==K::Pressure)||(q==Q::HeatPowerW&&kind==K::HeatSource);
    }
};
}
