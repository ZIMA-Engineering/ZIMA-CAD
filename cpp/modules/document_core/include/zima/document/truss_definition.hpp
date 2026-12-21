#pragma once
#include <nlohmann/json_fwd.hpp>
#include <array>
#include <compare>
#include <optional>
#include <map>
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
struct FrameJoint {
    std::array<bool,3> fixed_rotation{};
    std::array<double,3> moment_Nmm{};
    bool hinged{}; // Release all incident member ends. Translations remain shared.
    bool operator==(const FrameJoint&) const = default;
};
struct FrameSection {
    double shear_MPa{}, iy_mm4{}, iz_mm4{}, torsion_mm4{}, roll_deg{};
    bool operator==(const FrameSection&) const = default;
};
struct TrussJoint {
    std::vector<TrussAnchor> anchors;
    std::array<bool,3> fixed{};
    std::array<double,3> force_N{};
    bool visible{true};
    FrameJoint rotation{};
    double mass_kg{}; // Translational point mass bound to the same joint anchors.
    bool operator==(const TrussJoint&) const = default;
};
// Exact section outline in centroidal sketch coordinates (mm). A zero sweep
// connects this vertex to the next by a line. Other edges use signed radians.
struct SectionVertex {
    double y{},z{},cy{},cz{},sweep{};
    bool operator==(const SectionVertex&) const = default;
};
struct TrussProfile {
    std::string name;
    std::vector<std::vector<SectionVertex>> loops;
    double area_mm2{},iy_mm4{},iz_mm4{},principal_deg{};
    bool operator==(const TrussProfile&) const = default;
};
struct MemberTemperature {
    double delta_K{}, expansion_per_K{};
    bool operator==(const MemberTemperature&) const = default;
};
// The index addresses a bound section or joint within the owning study.
// The fraction follows the authored member direction and is normalized by length.
struct MemberMeasurement {
    bool member{};
    unsigned index{};
    double fraction{};
    bool operator==(const MemberMeasurement&) const = default;
};
// A confirmed assignment is self-contained. Young's modulus remains in
// the section. Keep G even in a pin truss so switching to a frame is lossless.
struct MemberMaterial {
    std::string name;
    double density_kg_m3{},shear_MPa{};
    bool from_part{};
    unsigned axis{}; // 0 isotropic. 1..3 is the material axis along the member.
    bool operator==(const MemberMaterial&) const = default;
};
struct TrussSection {
    unsigned sketch{};
    std::string segment;
    unsigned first{}, second{}; // Local indices into the authored joint bindings.
    double young_MPa{}, area_mm2{};
    FrameSection bending{};
    unsigned profile{}; // One-based index into the owning study, zero for numeric inputs.
    double profile_deg{};
    MemberTemperature temperature{};
    // Empty for a bilateral member. Zero is an initially unstrained cable.
    std::optional<double> cable_initial_N;
    std::optional<MemberMaterial> material;
    bool operator==(const TrussSection&) const = default;
};
// Direction in the study frame. Azimuth rotates +X toward +Y, elevation
// rises from XY toward +Z. Turning weight off retains the authored inputs.
struct MemberGravity {
    bool enabled{};
    double density_kg_m3{7850.}, acceleration_m_s2{9.80665};
    double azimuth_deg{-90.}, elevation_deg{};
    bool operator==(const MemberGravity&) const = default;
};
struct TrussDefinition {
    bool connect_crossings{true};
    std::vector<TrussSketch> sketches;
    std::vector<TrussJoint> joints;
    std::vector<TrussSection> sections;
    bool frame{};
    std::vector<TrussProfile> profiles;
    std::vector<MemberMeasurement> measurements;
    MemberGravity gravity;
    bool operator==(const TrussDefinition&) const = default;
};
void validate_truss(const TrussDefinition&,bool assembly);
// IDs are document-local and independent of the current selection and Tree order.
using TrussStudies=std::map<unsigned,TrussDefinition>;
nlohmann::json truss_studies_json(const TrussStudies&,bool assembly);
TrussStudies read_truss_studies(const nlohmann::json&,bool assembly,int payload_version);
nlohmann::json truss_json(const TrussDefinition&,bool assembly);
std::optional<TrussDefinition> read_truss(const nlohmann::json&,bool assembly,bool supports_frame,bool supports_profiles,bool joint_types=true,bool thermal_and_points=true,bool cables=true,bool materials=true);
} // namespace zima::document
