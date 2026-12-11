#pragma once
#include <zima/document/gear_parameters.hpp>
#include <zima/kernel/cylindrical_gear_profile.hpp>

// Analytic transverse gear geometry. No OCCT, viewer or document mutation.
// Lengths are millimetres, internal angles radians. Cutter corners are circular
// in the normal rack section and elliptical in a helical transverse section.
namespace zima::document::gear_geometry {
using kernel::gearing::pi;
using kernel::gearing::Point;
using kernel::gearing::norm;
using kernel::gearing::cross;
using kernel::gearing::rotate;
using kernel::gearing::involute;
using kernel::gearing::require;
using kernel::gearing::Cubic;
using kernel::gearing::evaluate;
namespace detail=kernel::gearing::detail;

using Profile=kernel::gearing::CylindricalProfile<Parameters>;
}
