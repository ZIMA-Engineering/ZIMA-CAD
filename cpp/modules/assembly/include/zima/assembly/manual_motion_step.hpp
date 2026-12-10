#pragma once
#include <cmath>

namespace zima::assembly {
// Pointer input only. Numeric editing and the native solver retain their exact
// values. Steps are relative to the accepted press value, avoiding a first-move
// jump when a component starts at a fractional coordinate.
inline double manual_motion_step(double value,double origin,double increment) {
    return increment>0.?origin+std::round((value-origin)/increment)*increment:value;
}
struct ManualMotionStep {
    double increment{},origin{},requested{};
    void reset(double value,double step) {origin=requested=value;increment=step;}
    double advance(double delta,double accepted) {
        requested=(increment>0.?requested:accepted)+delta;
        return manual_motion_step(requested,origin,increment);
    }
    // At a hard stop, reverse immediately instead of consuming invisible
    // overshoot. Preserve sub-step accumulation during ordinary movement.
    void limited(double proposed,double accepted) {if(proposed!=accepted)requested=accepted;}
};
}
