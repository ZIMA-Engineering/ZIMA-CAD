#pragma once
#include <zima/document/gear_parameters.hpp>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace zima::document::gear_geometry {
struct FixedCenterPair {
    double shift{},operating_pressure_degrees{},ratio{};
};
// External spur pair with a shared module/pressure angle, nominal zero backlash.
// This solves operating pitch geometry, not root/tip interference or strength.
// The mate is immutable; only the first gear's profile-shift coefficient changes.
[[nodiscard]] inline FixedCenterPair fixed_center_pair(const Parameters& first,
        unsigned mate_teeth,double mate_shift,double center_distance) {
    if(!std::isfinite(first.module)||first.module<=0||first.teeth<2||first.teeth>1000||
        !std::isfinite(first.pressure_degrees)||first.pressure_degrees<=0||first.pressure_degrees>=90||
        first.helix_degrees!=0||mate_teeth<2||mate_teeth>1000||!std::isfinite(mate_shift)||
        !std::isfinite(center_distance)||center_distance<=0)
        throw std::invalid_argument("Invalid fixed-center spur gear pair");
    const double alpha=first.pressure_degrees*std::numbers::pi/180.;
    const double teeth=double(first.teeth)+mate_teeth;
    const double base_sum=first.module*teeth*.5*std::cos(alpha);
    if(center_distance<=base_sum)
        throw std::invalid_argument("Center distance must exceed the sum of base radii");
    const double working=std::acos(base_sum/center_distance);
    const double shift=teeth*((std::tan(working)-working)-(std::tan(alpha)-alpha))/(2*std::tan(alpha))-mate_shift;
    if(!std::isfinite(shift))throw std::invalid_argument("Invalid fixed-center spur gear pair");
    return {shift,working*180/std::numbers::pi,double(mate_teeth)/first.teeth};
}
}
