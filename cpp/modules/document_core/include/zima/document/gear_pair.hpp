#pragma once
#include <zima/document/gear_parameters.hpp>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace zima::document::gear_geometry {
struct FixedCenterPair {
    double shift{},operating_pressure_degrees{},ratio{};
};
// Parallel-axis pair with shared normal module/pressure angle and nominal zero
// backlash. External helices are opposite-handed; internal helices have the same hand.
// This solves operating pitch geometry, not root/tip interference or strength.
// The mate is immutable; only the first gear's profile-shift coefficient changes.
[[nodiscard]] inline FixedCenterPair fixed_center_pair(const Parameters& first,
        unsigned mate_teeth,double mate_shift,double center_distance) {
    if((first.kind!=Kind::External&&!is_internal(first.kind)&&first.kind!=Kind::Herringbone)||!std::isfinite(first.module)||first.module<=0||first.teeth<2||first.teeth>1000||
        !std::isfinite(first.pressure_degrees)||first.pressure_degrees<=0||first.pressure_degrees>=90||
        !std::isfinite(first.helix_degrees)||std::abs(first.helix_degrees)>=90||mate_teeth<2||mate_teeth>1000||!std::isfinite(mate_shift)||
        !std::isfinite(center_distance)||center_distance<=0)
        throw std::invalid_argument("Invalid fixed-center gear pair");
    const double normal_alpha=first.pressure_degrees*std::numbers::pi/180.;
    const double cos_beta=std::cos(first.helix_degrees*std::numbers::pi/180.);
    const double alpha=std::atan(std::tan(normal_alpha)/cos_beta);
    const bool internal=is_internal(first.kind);
    if(internal&&(mate_teeth>=first.teeth||(first.kind==Kind::Internal&&first.helix_degrees!=0)))
        throw std::invalid_argument("Internal gear requires a smaller mating pinion");
    const double teeth=double(first.teeth)+(internal?-double(mate_teeth):double(mate_teeth));
    const double base_sum=first.module*teeth*.5*std::cos(alpha)/cos_beta;
    if(center_distance<=base_sum)
        throw std::invalid_argument(internal?"Center distance must exceed the difference of base radii":
            "Center distance must exceed the sum of base radii");
    const double working=std::acos(base_sum/center_distance);
    const double shift=teeth*((std::tan(working)-working)-(std::tan(alpha)-alpha))/(2*std::tan(normal_alpha))+
        (internal?mate_shift:-mate_shift);
    if(!std::isfinite(shift))throw std::invalid_argument("Invalid fixed-center gear pair");
    return {shift,working*180/std::numbers::pi,double(mate_teeth)/first.teeth};
}
}
