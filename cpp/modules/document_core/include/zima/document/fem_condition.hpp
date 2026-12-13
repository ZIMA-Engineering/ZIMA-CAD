#pragma once
#include <zima/document/placement_types.hpp>
#include <zima/kernel/geometry_kernel.hpp>
#include <nlohmann/json_fwd.hpp>
#include <array>
#include <optional>
#include <string>
#include <vector>

namespace zima::sketcher { class Sketch; }
namespace zima::document {
enum class FemConditionKind { Constraint, Force, Pressure, HeatSource, MeasurementPoint, MeasurementDistance, Moment };
inline bool fem_measurement(FemConditionKind kind) {
    return kind==FemConditionKind::MeasurementPoint||kind==FemConditionKind::MeasurementDistance;
}
enum class FemRegionKind { Point, Curve, Surface };
enum class FemMomentFrame { Global, Container, Cylinder };
// Derived from the owning document, never persisted as a condition property.
enum class FemReferenceScope { Part, Assembly };

struct FemRegionReference {
    std::string owner_id, semantic_key, instance_path;
    bool operator==(const FemRegionReference&) const = default;
};

struct FemProjectedSketch {
    // Ordinary Sketch data owned by this condition. Its local XY geometry
    // remains editable in both modes. Keep the storage block's established name.
    std::string serialized;
    // Seed points use the material source frame and follow target row order.
    // They select the bounded loaded patch on each target face.
    std::vector<kernel::Vec3> surface_seeds;
    std::vector<std::string> surface_region_keys;
    bool project_to_body{true};
    bool operator==(const FemProjectedSketch&) const = default;
};

// Analysis definitions own no material geometry. The region references exact
// native points, curves or faces, including bounded Projection results. Empty
// Point regions denote the placed container origin; meshing must bind that
// actual position, never an arbitrary nearest mesh node.
struct FemDistanceMeasurement {
    std::array<std::string,2> point_ids;
    // Retain both endpoints together when either reference is unavailable.
    std::array<kernel::Vec3,2> positions;
    bool reference_valid{};
    bool operator==(const FemDistanceMeasurement&) const = default;
};

// A bounded band on referenced, exact cylindrical material faces. Placement
// supplies the axial station; the source face owns the axis and radius.
struct FemCylindricalRegion {
    double offset_mm{},length_mm{20};
    bool reversed{};
    kernel::Vec3 origin{},axis{0,0,1},radial{1,0,0};
    double radius{};
    bool reference_valid{};
    bool operator==(const FemCylindricalRegion&) const = default;
};

struct FemCondition {
    std::string id, name;
    FemConditionKind kind{FemConditionKind::Constraint};
    FemRegionKind region{FemRegionKind::Point};
    Placement placement;
    std::vector<FemRegionReference> references;
    // When present, references identify the native target faces rather than
    // the already authored region geometry.
    std::optional<FemProjectedSketch> projected_sketch;
    double force_N{1000};
    double pressure_MPa{1};
    std::array<bool,3> restrained{true,true,true};
    bool pressure_reversed{};
    bool visible{true};
    double heat_W{100};
    std::optional<FemDistanceMeasurement> distance;
    // An explicitly confirmed failed geometric evaluation remains repairable.
    // This is independent of placement/reference validity and blocks analysis.
    std::string calculation_error;
    std::optional<FemCylindricalRegion> cylindrical_region;
    bool radial_support{},axially_restrained{};
    double moment_Nm{100};
    kernel::Vec3 moment_components_Nm{0,0,100};
    FemMomentFrame moment_frame{FemMomentFrame::Global};
    bool moment_reversed{};
    bool operator==(const FemCondition&) const = default;
};

void validate_fem_condition(const FemCondition&,FemReferenceScope = FemReferenceScope::Part);
void to_json(nlohmann::json&,const FemCondition&,FemReferenceScope);
void from_json(const nlohmann::json&,FemCondition&,FemReferenceScope);
void to_json(nlohmann::json&, const FemCondition&);
void from_json(const nlohmann::json&, FemCondition&);
[[nodiscard]] sketcher::Sketch fem_condition_sketch(const FemCondition&);
void resolve_fem_condition_sketch_plane(FemCondition&,const kernel::ViewerReferenceGeometry&);
[[nodiscard]] kernel::ProjectionRequest fem_condition_projection_request(const FemCondition&);
[[nodiscard]] kernel::ProjectionRequest fem_condition_planar_request(const FemCondition&);
void refresh_fem_condition_sketch(FemCondition&,const std::string& document_id,
    const kernel::ViewerMesh& source);
[[nodiscard]] std::optional<kernel::SurfaceGeometry> fem_cylindrical_support(
    const FemCondition&,const kernel::ViewerMesh& source);
void refresh_fem_cylindrical_region(FemCondition&,const kernel::ViewerMesh& source);
// The solver and display use the same physical vector, in global N.m.
[[nodiscard]] kernel::Vec3 fem_moment_vector_Nm(const FemCondition&,
    const std::optional<kernel::SurfaceGeometry>& cylinder = std::nullopt);
} // namespace zima::document
