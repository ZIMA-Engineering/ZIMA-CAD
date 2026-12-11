#pragma once
#include <zima/document/gear_parameters.hpp>
#include <zima/kernel/hypoid_gear_parameters.hpp>

namespace zima::document::gear_geometry {
inline kernel::gearing::HypoidParameters face_milled_parameters(const Parameters& p) {
    kernel::gearing::HypoidParameters result;
    result.module=p.module;result.pressure_degrees=p.pressure_degrees;
    result.pinion_teeth=p.face_milled_wheel?p.mating_teeth:p.teeth;
    result.wheel_teeth=p.face_milled_wheel?p.teeth:p.mating_teeth;
    result.spiral_bevel=p.kind==Kind::SpiralBevel;
    result.offset=result.spiral_bevel?0:p.face_mill_offset;
    result.cutter_radius=p.face_mill_radius;result.cutter_point_width=p.face_mill_point_width;
    result.pinion_spiral_degrees=std::abs(p.helix_degrees);
    result.working_depth_factor=p.cutter_depth;result.cutter_corner_factor=p.cutter_radius;
    result.wheel_addendum_factor=p.face_mill_wheel_addendum;result.clearance_factor=p.face_mill_clearance;
    return result;
}
}
