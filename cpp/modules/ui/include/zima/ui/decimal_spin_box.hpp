#pragma once

#include <QDoubleSpinBox>
#include <QVariant>
#include <algorithm>
#include <cmath>
#include <limits>

namespace zima::ui {

// Refine the ordinary unit step below one displayed unit. This is an input
// gesture, not a change to stored precision, ranges or geometric tolerances.
inline double refined_decimal_value(double value,int direction,int decimals) {
    // Leaving exact zero upwards starts at one displayed unit. Approaching
    // zero and stepping below it retain the progressive decimal refinement.
    if(value==0. && direction>0)return 1.;
    const double quantum=std::pow(10.,-std::clamp(decimals,0,12));
    const double magnitude=std::abs(value);
    const bool inward=value*direction<0.;
    const auto close=[](double a,double b) {
        return std::abs(a-b)<=16*std::numeric_limits<double>::epsilon()*std::max(std::abs(a),std::abs(b));
    };
    double step=1.;
    while(step>quantum && (magnitude<step || (inward&&close(magnitude,step))))
        step=std::max(quantum,step/10.);
    double next=value+direction*step;
    // Reach a decade boundary before changing resolution, including values
    // entered off the step grid (1.001 -> 1 -> .9 rather than -> .001).
    const double boundary=inward?step:std::min(1.,step*10.);
    if(inward && magnitude>boundary && std::abs(next)<boundary)
        next=std::copysign(boundary,value);
    else if(!inward && magnitude<boundary && std::abs(next)>boundary)
        next=std::copysign(boundary,next);
    if(inward && next*value<0.)next=0.;
    // Remove arithmetic noise only; retain deliberately authored off-grid digits.
    const double grid=std::round(next/step)*step;
    if(close(next,grid)||std::abs(next)<step*16*std::numeric_limits<double>::epsilon())next=grid;
    return next;
}

class DecimalDoubleSpinBox : public QDoubleSpinBox {
public:
    using QDoubleSpinBox::QDoubleSpinBox;
protected:
    virtual int step_decimals()const{return decimals();}
    virtual double step_unit_scale()const{return 1.;}
    void stepBy(int steps)override {
        if(!steps||isReadOnly())return;
        const double authored_step=singleStep(),scale=step_unit_scale();
        // Explicit special increments and discrete fields retain their existing
        // contract. A fixed unit increment can opt out with this property too.
        if(authored_step!=1. || step_decimals()==0 || wrapping() ||
           stepType()!=QAbstractSpinBox::DefaultStepType || property("zimaFixedNumericStep").toBool()) {
            QDoubleSpinBox::setSingleStep(authored_step*scale);
            QDoubleSpinBox::stepBy(steps);
            QDoubleSpinBox::setSingleStep(authored_step);
            return;
        }
        if(!hasAcceptableInput())return;
        interpretText();
        const double initial=value()/scale;
        double result=initial;
        const int direction=steps>0?1:-1;
        for(auto remaining=std::abs(static_cast<long long>(steps));remaining;--remaining) {
            const double next=std::clamp(refined_decimal_value(result,direction,step_decimals()),minimum()/scale,maximum()/scale);
            if(next==result)break;
            result=next;
        }
        // One publication even for accelerated/repeated wheel steps.
        if(result!=initial)setValue(result*scale);
        selectAll();
    }
};
} // namespace zima::ui
