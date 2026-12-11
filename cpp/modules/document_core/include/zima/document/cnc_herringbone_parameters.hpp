#pragma once
#include <zima/document/gear_parameters.hpp>
#include <zima/kernel/cnc_herringbone_parameters.hpp>

namespace zima::document::gear_geometry {
inline kernel::gearing::cnc_herringbone::Parameters cnc_herringbone_parameters(const Parameters& p) {
    kernel::gearing::cnc_herringbone::Parameters result;
    result.module=p.module;result.teeth=p.teeth;result.pressure_degrees=p.pressure_degrees;
    result.shift=p.shift;result.helix_degrees=p.helix_degrees;result.cutter_depth=p.cutter_depth;
    result.cutter_radius=p.cutter_radius;result.tip_shortening=p.tip_shortening;
    result.thickness_reduction=p.thickness_reduction;
    result.transition_half_width=p.herringbone_transition_width*.5;
    result.finishing_half_width=p.herringbone_relief_width*.5;
    result.finishing_arc=p.herringbone_flank_relief;
    return result;
}
}
