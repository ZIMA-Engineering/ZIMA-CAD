#pragma once
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace zima::document {
enum class BendAllowanceMethod { KFactor, Deduction90 };
// A shop-calibrated application of a tool, not a universal property of a die.
// Copies embedded in native documents are authoritative; the catalogue is only
// consulted when the user explicitly chooses a new record.
struct BendingToolRecord {
    std::string id, group_id, group_name, name, manufacturer, punch, note;
    double thickness_mm{1}, opening_mm{8}, inside_radius_mm{1}, k_factor{.5};
    double minimum_angle{0}, maximum_angle{180};
    bool preferred{};
    BendAllowanceMethod allowance_method{BendAllowanceMethod::KFactor};
    double deduction90_mm{}; // Positive deduction from the two outside leg dimensions.
    bool operator==(const BendingToolRecord&) const = default;
};
struct BendingMaterialGroup {
    std::string id, name;
    std::map<std::string,std::string> labels;
    std::vector<double> thicknesses;
    bool operator==(const BendingMaterialGroup&) const = default;
};
struct BendingCatalogue {
    std::vector<BendingMaterialGroup> groups;
    std::vector<BendingToolRecord> tools;
    bool operator==(const BendingCatalogue&) const = default;
};
void validate_bending_tool(const BendingToolRecord&);
void validate_bending_catalogue(const BendingCatalogue&);
[[nodiscard]] bool bending_tool_matches(const BendingToolRecord&, double thickness_mm,
    double inside_radius_mm, double angle_degrees, bool match_radius=true);
void validate_bending_assignment(const std::optional<BendingToolRecord>&,double thickness_mm,
    double inside_radius_mm,double k_factor,double angle_degrees);
// Computational development radius. In deduction mode this is not a measured
// neutral layer and need not lie inside the modeled wall. Only 90 degrees is
// calibrated; other angles are rejected rather than extrapolated.
[[nodiscard]] double bending_development_radius(const std::optional<BendingToolRecord>&,
    double thickness_mm,double inside_radius_mm,double k_factor,double angle_degrees);
[[nodiscard]] std::string serialize_bending_tool(const BendingToolRecord&);
[[nodiscard]] BendingToolRecord parse_bending_tool(const std::string&);
[[nodiscard]] std::string serialize_bending_catalogue(const BendingCatalogue&);
[[nodiscard]] BendingCatalogue parse_bending_catalogue(const std::string&);
// Add missing records only. Existing names, values, preferences and IDs win.
void add_missing_bending_tools(BendingCatalogue&, const BendingCatalogue&);
}
