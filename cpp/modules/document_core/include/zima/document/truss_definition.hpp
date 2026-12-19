#pragma once
#include <nlohmann/json_fwd.hpp>
#include <array>
#include <compare>
#include <optional>
#include <string>
#include <vector>

namespace zima::document {
// An empty occurrence and document identify the owning Part or Assembly.
// All other references include both the occurrence path and source identity.
struct TrussSketch {
    std::string occurrence, document, sketch;
    auto operator<=>(const TrussSketch&) const = default;
};
struct TrussAnchor {
    unsigned sketch{};
    std::string segment, point; // Empty point for an interior intersection.
    auto operator<=>(const TrussAnchor&) const = default;
};
struct TrussJoint {
    std::vector<TrussAnchor> anchors;
    std::array<bool,3> fixed{};
    std::array<double,3> force_N{};
    bool visible{true};
    bool operator==(const TrussJoint&) const = default;
};
struct TrussSection {
    unsigned sketch{};
    std::string segment;
    unsigned first{}, second{}; // Local indices into the authored joint bindings.
    double young_MPa{}, area_mm2{};
    bool operator==(const TrussSection&) const = default;
};
struct TrussDefinition {
    bool connect_crossings{true};
    std::vector<TrussSketch> sketches;
    std::vector<TrussJoint> joints;
    std::vector<TrussSection> sections;
    bool operator==(const TrussDefinition&) const = default;
};
void validate_truss(const TrussDefinition&,bool assembly);
nlohmann::json truss_json(const std::optional<TrussDefinition>&,bool assembly);
std::optional<TrussDefinition> read_truss(const nlohmann::json&,bool assembly);
} // namespace zima::document
