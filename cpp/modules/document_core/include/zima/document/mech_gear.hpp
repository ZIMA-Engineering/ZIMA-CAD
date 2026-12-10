#pragma once
#include <zima/document/gear_parameters.hpp>
#include <zima/sketcher/sketch.hpp>
#include <zima/document/dimension_identifiers.hpp>
#include <nlohmann/json_fwd.hpp>

namespace zima::document {
struct HistoryContainer;
using MechGearParameters=gear_geometry::Parameters;
void validate_mech_gear(const MechGearParameters&);
[[nodiscard]] nlohmann::json serialize_mech_gear(const MechGearParameters&);
[[nodiscard]] MechGearParameters load_mech_gear(const nlohmann::json&);
struct GearParameterValue {
    std::string key;
    double value{};
    DimensionQuantity quantity{DimensionQuantity::Length};
    bool writable{true};
};
[[nodiscard]] std::vector<GearParameterValue> gear_parameter_values(const HistoryContainer&);
void assign_gear_parameter(HistoryContainer&,const std::string& key,double value);
// Gear-local reference entry: the first cylindrical Axis aligns local Z (TOP).
// Consume the shared placement equations without changing other containers.
void orient_mech_gear_axis_reference(HistoryContainer&);

// Derived local-XY pitch circle and local-Z rotation axis, carried by the gear
// rather than additional history objects. Both retain the parent identity.
inline constexpr std::string_view gear_pitch_centerline_key="centerline:from:gear:pitch-circle";
inline constexpr std::string_view gear_rotation_axis_key="centerline:from:gear:rotation-axis";
[[nodiscard]] kernel::ViewerMesh gear_pitch_centerline(const HistoryContainer&);

// Generated native curves retain semantic identities across adaptive refinement.
// Control poles are implementation data, never independent driving gear inputs.
struct GearSections {
    sketcher::Sketch blank,tool;
    double phase_degrees{},root_end{},flank_start{},curve_error_bound{};
};
[[nodiscard]] GearSections gear_sections(const std::string& blank_owner,
    const std::string& tool_owner,const MechGearParameters&,double maximum_scale=1,double low=-4,double high=4);
}
