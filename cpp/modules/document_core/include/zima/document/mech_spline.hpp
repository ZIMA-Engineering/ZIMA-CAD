#pragma once

#include <zima/sketcher/sketch.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <optional>

namespace zima::document {

// Nominal straight-sided spline section. Fits remain separate from nominal
// geometry. The shaft cutter occupies the space between adjacent teeth; the
// hub cutter occupies one tooth slot. Both are exact native Sketch profiles.
struct MechSplineParameters {
    unsigned teeth{6};
    double minor_diameter{26}, major_diameter{30}, tooth_width{6};
    double root_radius{.2};
    double cutter_radius{25};
    // Distance from the nominal major-circle crown to the outer tool outline.
    // Zero reaches that circle; a positive value crosses a larger shoulder.
    double tool_offset{};
    bool internal{};
    bool trim_runout{true};
    // Exact selected cylinder diameter, retained for regeneration and repair.
    // Axis/Origin placement uses the corresponding nominal section diameter.
    std::optional<double> support_diameter;
    std::string catalogue, row;
    bool operator==(const MechSplineParameters&) const = default;
};

void validate_mech_spline(const MechSplineParameters&);
[[nodiscard]] nlohmann::json serialize_mech_spline(const MechSplineParameters&);
[[nodiscard]] MechSplineParameters load_mech_spline(const nlohmann::json&);

// Local XY is the transverse section. The ordinary Feature owns the resolved
// frame, its two axial sides and the construction axis used by a rotary side.
// Stable semantic IDs do not depend on tessellation or kernel traversal.
[[nodiscard]] sketcher::Sketch spline_tool_section(
    const std::string& owner, const MechSplineParameters&);

} // namespace zima::document
