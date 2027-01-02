#pragma once
#include <zima/document/bending_tools.hpp>
#include <cmath>
#include <zima/document/sweep_precision.hpp>
#include <zima/document/mech_keyway.hpp>
#include <zima/document/mech_spline.hpp>
#include <zima/document/mech_gear.hpp>
#include <zima/document/mech_groove.hpp>
#include <zima/document/mech_v_pulley.hpp>
#include <zima/document/family_document.hpp>
#include <zima/document/feature_group.hpp>
#include <zima/document/cfd_study.hpp>
#include <zima/document/press_brake_study.hpp>
#include <zima/document/print_study.hpp>
#include <zima/document/truss_definition.hpp>
#include <zima/document/profile_parameters.hpp>
#include <zima/document/feature_parameters.hpp>
#include <zima/symbols/placement.hpp>
#include <zima/document/measurement_record.hpp>
#include <zima/document/body_properties.hpp>
#include <zima/document/flexibility_definition.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <zima/document/tolerance_study.hpp>
#include <zima/kernel/appearance.hpp>
#include <zima/document/section.hpp>
#include <zima/document/sketch_view_state.hpp>
#include <ranges>
#include <zima/document/document_copy.hpp>
#include <zima/document/history_reference_view.hpp>

#include <zima/kernel/geometry_kernel.hpp>
#include <zima/sketcher/sketch.hpp>
#include <zima/document/relations.hpp>
#include <zima/document/body_history.hpp>
#include <zima/document/dimension_identifiers.hpp>

#include <filesystem>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace zima::document {
class CacheStorageSources;

// Opaque, already validated calculated-cache text from a native Part. A
// DocumentSession may retain it only while it retains the exact immutable
// calculated packet. It is disposable derived data, never authored state.
struct NativeCalculatedCache {
    std::string encoding;
    std::string definition_fingerprint;
    std::shared_ptr<const std::string> data;
    std::size_t operation_count{};
    std::string final_source_fingerprint;
};
using NativeCalculatedCachePtr = std::shared_ptr<const NativeCalculatedCache>;
enum class NativeCalculatedCacheReuse {
    ExactDefinition,
    UnchangedCalculatedPacket,
};

enum class CombineMode { Add, Subtract };
enum class FeatureKind { Sketch, Extrusion, Revolution, Sweep3D, ImportedStep, Fillet, Chamfer, Shell, Hole, Thread, DrillPoint, ShaftThread, HelicalSweep, Sweep2D, Holes, Bend, LineBend, Flat, SheetFromBody, SheetProfile, TwistedSheet, Unbend, BendBack, DerivedCopy, SheetTransition, Feature, BoundarySurface, Straighten, RestoreShape, SurfaceSewing, GeneralSurface, SurfaceIntersection, SurfaceTrim, SurfaceThicken, SheetForm, Loft, MechKeyway, MechGroove, MechSpline, MechGear, MechVPulley, Block, SheetTab, Infill };
inline bool is_mechanics_compound(FeatureKind kind) {
    return kind==FeatureKind::MechKeyway||kind==FeatureKind::MechSpline||kind==FeatureKind::MechGear;
}
[[nodiscard]] inline bool is_solid_state(FeatureKind kind) {
    return kind==FeatureKind::Straighten||kind==FeatureKind::RestoreShape;
}
enum class HoleType { Plain, MetricThread, PipeThread, WhitworthThread };
enum class ThreadStandard { Metric, Whitworth, Pipe };
enum class ThreadSide { Automatic, Internal, External };
enum class ConstructionKind { Point, Curve3D, Axis, Plane };
enum class Curve3DType { Polyline, InterpolatingSpline, Arc };
inline const char* curve3d_type_key(Curve3DType type) {
    switch(type) {
        case Curve3DType::Polyline:return "polyline";
        case Curve3DType::InterpolatingSpline:return "interpolating_spline";
        case Curve3DType::Arc:return "arc";
    }
    throw std::runtime_error("Invalid 3D-Curve type");
}
inline Curve3DType curve3d_type_from_key(std::string_view key) {
    if(key=="polyline")return Curve3DType::Polyline;
    if(key=="interpolating_spline")return Curve3DType::InterpolatingSpline;
    if(key=="arc")return Curve3DType::Arc;
    throw std::runtime_error("Invalid 3D-Curve type");
}
enum class Curve3DTangentMode {
    Automatic,
    PositiveX,
    NegativeX,
    PositiveY,
    NegativeY,
    PositiveZ,
    NegativeZ,
};
enum class LocalDatumPlane { XY, YZ, XZ };
enum class ConstructionDefinition {
    Absolute,
    PointReference,
    TwoPointAxis,
    AxisReference,
    ThreePointPlane,
    PlaneReference,
};


enum class AxisExtentMode { OneSide, TwoSides, Symmetric };
struct AxisEnd {
    bool up_to{};
    ConstructionReference target;
    double resolved_length{50.0};
    bool operator==(const AxisEnd&) const = default;
};

struct ConstructionObject {
    std::string id;
    std::string entity_id;
    std::string entity_parent_id;
    // Non-empty only for a Point nested by a 3D-Curve container.  The Point
    // keeps its complete ordinary ConstructionObject identity and placement,
    // while this explicit parent relation makes the hierarchy persisted
    // rather than inferred from vector position or a display label.
    std::string parent_construction_id;
    std::string name;
    ConstructionKind kind{ConstructionKind::Point};
    ContainerOrigin container_origin;
    zima::kernel::Vec3 origin;
    // Plane-kind containers only: the resolved position of the visible
    // plane quad/entity itself, i.e. `origin` translated along `direction`
    // by `offset` (see resolve_construction()). Kept separate from
    // `origin` (the CONTAINER's own position, matching its Container
    // Origin preview axes/planes) so the work-plane offset moves only the
    // rendered plane entity -- exactly like Python's
    // `entity.coordinate_system.origin = self._plane_local_offset(...)`
    // being local to, and distinct from, `obj.coordinate_system.origin`.
    // Equals `origin` whenever `offset` is zero. Unused for Point/Axis.
    zima::kernel::Vec3 entity_origin;
    // Composed rotation: the FRONT/TOP orientation-reference base frame (when
    // orientation-driving references are present) combined with the manual
    // rotation_offset_* correction below, matching Placement's
    // rotation_x/y/z + rotation_offset_x/y/z split (see resolve_placement()).
    // When no orientation references are present, this equals the manual
    // rotation entered by the user (rotation_offset_* stays zero in that
    // case, mirroring Python's `_rotation_with_local_offset`).
    zima::kernel::Vec3 rotation;
    zima::kernel::Vec3 absolute_rotation;
    bool orientation_back{};
    int orientation_quarter_turns{};
    double rotation_offset_x{};
    double rotation_offset_y{};
    double rotation_offset_z{};
    // Transient (not persisted): the FRONT/TOP base rotation alone, without
    // the manual correction, for the dialog's read-only "Absolutní" column.
    // Recomputed by resolve_construction(); zero/unused when there are no
    // orientation-driving references.
    zima::kernel::Vec3 rotation_base{};
    // Transient (not persisted): true when `rotation`/`rotation_base` above
    // were NOT derived from an explicit FRONT/TOP orientation reference, but
    // instead auto-inherited from the first PLANE position reference (a
    // Plane container, built-in Origin plane, or coplanar model face) -- the
    // "parallel to / based on this plane" shortcut. The dialog uses this to
    // tell the user the Plane's orientation is already resolved and disable
    // the (otherwise misleading) FRONT/TOP orientation-reference table.
    // Recomputed by resolve_construction(); always false for Point/Axis.
    bool orientation_inherited_from_reference{false};
    zima::kernel::Vec3 direction{0.0, 0.0, 1.0};
    // Axis only: which local frame axis ("x"/"y"/"z", matching the dialog's
    // "Směr" combo) `direction` is picked from once an orientation-driving
    // reference exists ("x"=left, "y"=normal/reference direction itself,
    // "z"=up -- see resolve_construction()). Unused (kept at the default)
    // for Point/Plane and for an Axis with no orientation reference, where
    // the combo instead selects a plain world axis directly.
    std::string direction_axis{"y"};
    // Plane only: which plane of this container's already-resolved local
    // Container Origin is used as the un-offset construction plane. This is
    // a semantic local choice, never a self-reference to viewer geometry.
    LocalDatumPlane base_plane{LocalDatumPlane::XY};
    bool base_plane_auto{true};
    double display_size{100.0};
    AxisExtentMode axis_extent_mode{AxisExtentMode::OneSide};
    double axis_reverse_length{50.0};
    std::array<AxisEnd, 2> axis_ends;
    // Finite extent does not change the container placement or axis direction.
    [[nodiscard]] std::pair<double, double> axis_limits() const {
        const double forward = axis_ends[0].up_to ? axis_ends[0].resolved_length
            : axis_extent_mode == AxisExtentMode::Symmetric ? display_size * .5 : display_size;
        if (axis_extent_mode == AxisExtentMode::Symmetric) return {-forward, forward};
        const double reverse = axis_ends[1].up_to ? axis_ends[1].resolved_length : axis_reverse_length;
        return {axis_extent_mode == AxisExtentMode::TwoSides ? -reverse : 0.0, forward};
    }
    // Zero length represents a disabled direction; an Axis must retain a
    // positive active span. Other construction kinds keep positive sizes.
    [[nodiscard]] bool valid_display_extent() const {
        if (!std::isfinite(display_size) || !std::isfinite(axis_reverse_length) ||
            display_size < 0.0 || axis_reverse_length < 0.0) return false;
        if (kind != ConstructionKind::Axis)
            return display_size > 0.0 && axis_reverse_length > 0.0;
        const auto [first, last] = axis_limits();
        return std::isfinite(first) && std::isfinite(last) && last > first;
    }
    [[nodiscard]] zima::kernel::Vec3 axis_point(double distance) const {
        const double length = std::hypot(direction.x, direction.y, direction.z);
        const double scale = length > 1e-12 ? distance / length : 0.0;
        return {origin.x + direction.x * scale, origin.y + direction.y * scale,
                origin.z + direction.z * scale};
    }
    ConstructionDefinition definition{ConstructionDefinition::Absolute};
    std::vector<ConstructionReference> references;
    // 3D-Curve only: ordered ordinary Point containers. Their coordinates,
    // rotations and reference solving live in the Curve container's local
    // frame. Vector order is the path traversal order; child IDs remain
    // stable when rows are moved.
    Curve3DType curve_type{Curve3DType::Polyline};
    Curve3DTangentMode curve_tangent{Curve3DTangentMode::Automatic};
    // Curve3D child Point only: when false the interpolator derives this
    // Point's tangent automatically. The selected axis/sign above remains
    // persisted so re-enabling direction control restores the user's choice.
    bool curve_tangent_enabled{};
    // Curve switch and per-child-Point radius. Disabling does not erase radii.
    bool curve_rounding_enabled{};
    // Arc chain: normal of the first entered plane in route-local coordinates.
    // Retained on reference loss for display; it does not validate a broken input.
    zima::kernel::Vec3 curve_start_normal{0,0,1};
    double curve_radius{};
    std::vector<ConstructionObject> curve_points;
    // Plane-kind containers only: persisted work-plane offset (mm). The JSON
    // key intentionally remains the legacy generic "offset" because this
    // field was previously persisted-but-dead; reusing it keeps save/load
    // compatibility while repurposing it to the Python-equivalent semantics.
    double offset{};
    bool reference_valid{true};
    bool suppressed{};
    std::set<std::string> value_locks;
    bool operator==(const ConstructionObject&) const = default;
};

// Geometric point owned by a Curve/Sweep, never a standalone history entry.
// Independent of the standalone construction command and its eventual removal.
[[nodiscard]] ConstructionObject create_owned_point(const std::string& parent_id);

// Pure Properties preparation: rotate the chosen local axis/plane normal.
// Reference resolution still owns the final constrained direction.
[[nodiscard]] zima::kernel::Vec3 construction_direction_from_local_axis(
    const std::string& axis, const zima::kernel::Vec3& rotation);

// Canonical persistence for construction containers shared by Part and
// Assembly documents. Keeping one codec is essential because 3D-Curves own
// nested Point containers and radius data that must not
// diverge between the two document types.
[[nodiscard]] std::string serialize_construction_objects(
    const std::vector<ConstructionObject>& objects);
[[nodiscard]] std::vector<ConstructionObject> deserialize_construction_objects(
    std::string_view serialized);

[[nodiscard]] bool resolve_axis_extents(ConstructionObject&,
    const zima::kernel::ViewerReferenceGeometry&);
// Branch identity is retained even when two intersections coincide at tangency.
void initialize_placement_solution_branch(std::vector<ConstructionReference>&,
    const zima::kernel::ViewerReferenceGeometry&, zima::kernel::Vec3 seed);
[[nodiscard]] bool placement_reference_supports_perpendicular_distance(
    const ConstructionReference&,const zima::kernel::ViewerReferenceGeometry&);
[[nodiscard]] bool set_placement_perpendicular_distance(ConstructionReference&,
    const std::vector<ConstructionReference>&,const zima::kernel::ViewerReferenceGeometry&,zima::kernel::Vec3);
[[nodiscard]] std::vector<Placement> placement_solution_branches(Placement,
    const zima::kernel::ViewerReferenceGeometry&);
[[nodiscard]] bool resolve_construction(
    ConstructionObject& object,
    const zima::kernel::ViewerReferenceGeometry& references);
[[nodiscard]] int point_constraint_remaining_dof(
    const std::vector<ConstructionReference>& references,
    const zima::kernel::ViewerReferenceGeometry& geometry,
    const zima::kernel::Vec3& origin = {});
struct PointConstraintState {
    int remaining_dof{3};
    std::array<bool, 3> constrained_axes{};
    // Ordered straight Edge + containing Plane + Point projects the final
    // point onto the edge. Expose that meaning in the shared reference row.
    bool third_point_is_station{};
};
struct OrientationConstraintState {
    int remaining_dof{3};
    // Local RX/RY/RZ parameters already owned by orientation references.
    // A single FRONT reference fixes RX and RZ while rotation around its
    // local Y normal remains absolute; TOP analogously leaves local RZ.
    std::array<bool, 3> constrained_axes{};
};
struct Placement;
[[nodiscard]] PointConstraintState point_constraint_state(
    const std::vector<ConstructionReference>& references,
    const zima::kernel::ViewerReferenceGeometry& geometry,
    const zima::kernel::Vec3& origin = {});
// A Point exposes six possible editable dimension slots: absolute X/Y/Z
// coordinates and the offsets of up to three position-reference rows.
// Only slots whose matching dialog fields are editable are returned.
[[nodiscard]] std::vector<zima::kernel::ViewerDimension>
construction_point_dimensions(
    const ConstructionObject& object,
    const zima::kernel::ViewerReferenceGeometry& geometry);
// The same placement dimensions for every container that owns a universal
// Placement section: absolute X/Y/Z or reference offsets, plus the currently
// editable nonzero RX/RY/RZ values (absolute angles without an orientation
// reference, correction angles with one).
[[nodiscard]] std::vector<zima::kernel::ViewerDimension>
container_placement_dimensions(
    const std::string& owner_id, const Placement& placement,
    const zima::kernel::ViewerReferenceGeometry& geometry);
[[nodiscard]] OrientationConstraintState orientation_constraint_state(
    const std::vector<ConstructionReference>& references,
    const zima::kernel::ViewerReferenceGeometry& geometry,
    bool marked_only,
    const zima::kernel::Vec3& orientation_origin = {});
[[nodiscard]] int orientation_constraint_remaining_dof(
    const std::vector<ConstructionReference>& references,
    const zima::kernel::ViewerReferenceGeometry& geometry,
    bool marked_only,
    const zima::kernel::Vec3& orientation_origin = {});
// Whether `reference` resolves to a plain point (an Origin/Sketch/other
// container's point, or a solid vertex) rather than an axis/edge or
// plane/face -- shared by resolve_construction()'s "2 points define an
// axis"/"3 points define a plane" shortcut and the UI's row-acceptance
// logic, which both need to recognize the same plain-point references.
[[nodiscard]] bool construction_reference_is_point(
    const ConstructionReference& reference,
    const zima::kernel::ViewerReferenceGeometry& geometry);


struct EdgeTreatmentParameters {
    using FilletMode = zima::kernel::FilletRequest::Mode;
    enum class ChamferMode { EqualDistance, TwoDistances, DistanceAngle };
    enum class CalculationMethod { Automatic, Zima, Occt };
    enum class RouteEndMode { NoCut, Cut, RoundedJoin, RoundedArc };
    // One persisted user route contains every original edge selected by one
    // contour operation. Keeping the grouping in ZIMA data means reopening
    // Properties never has to guess it from current OCCT topology.
    std::vector<std::vector<zima::kernel::EdgeReference>> routes;
    struct RouteEndFaces {
        // Stable semantic endpoints are authored independently of the OCCT
        // orientation of any resolved edge fragment.  A null vertex is valid
        // only for a closed route or while a new selection is still being
        // prepared in Properties.
        zima::kernel::VertexReference first_vertex;
        zima::kernel::VertexReference last_vertex;
        // An empty route slot has no identified physical endpoint and remains
        // NoCut so incomplete command input stays valid. Once the View resolves
        // an open endpoint, Properties assigns the established automatic Cut
        // default. NoCut then represents an explicit user choice.
        RouteEndMode first_mode{RouteEndMode::NoCut};
        RouteEndMode last_mode{RouteEndMode::NoCut};
        // Explicit faces are reserved for an authored exact Up To boundary.
        // They remain authoritative when present and are associated with the
        // matching semantic endpoint geometrically during calculation.
        zima::kernel::FaceReference first;
        zima::kernel::FaceReference last;
        bool operator==(const RouteEndFaces&) const = default;
    };
    // Parallel to routes. Each stored face must contain the corresponding
    // open route endpoint. Closed routes retain two empty references.
    std::vector<RouteEndFaces> route_end_faces;
    // One stable endpoint per route. R1 belongs to this endpoint; R2 belongs
    // to the other end. OCCT may orient its internal spine either way, so the
    // explicit calculation maps this ZIMA intent to OCCT First/LastVertex.
    std::vector<zima::kernel::VertexReference> route_start_vertices;
    FilletMode fillet_mode{FilletMode::Constant};
    ChamferMode chamfer_mode{ChamferMode::EqualDistance};
    double primary_size{1.0};
    double secondary_size{1.0};
    double angle_degrees{45.0};
    // Chamfer FLIP chooses the other one of the two adjacent faces after
    // their stable ZIMA references have been sorted.  Fillet reverse swaps
    // the semantic start/end radii without relying on OCCT enumeration.
    bool flip{};
    bool reverse{};
    CalculationMethod calculation_method{CalculationMethod::Automatic};
    [[nodiscard]] std::vector<zima::kernel::EdgeReference>
    flattened_edges() const {
        std::vector<zima::kernel::EdgeReference> result;
        for (const auto& route : routes) {
            result.insert(result.end(), route.begin(), route.end());
        }
        return result;
    }
    bool operator==(const EdgeTreatmentParameters&) const = default;
};

struct ShellParameters {
    std::vector<zima::kernel::FaceReference> selected_faces;
    double thickness{1.0};
    std::string source_body;
    bool operator==(const ShellParameters&) const = default;
};

// A Hole is one semantic history feature.  Its internal cylindrical cut,
// entrance treatment, drill point and cosmetic thread are implementation
// parts, never independent history operations.  Bore and thread extents are
// deliberately separate: a through bore with a finite threaded length is a
// normal and important case.
struct HoleParameters {
    std::string sketch_id;
    std::string circle_id;
    std::string sketch_serialized;
    std::string chamfer_sketch_id;
    std::string chamfer_sketch_serialized;
    std::array<std::string, 3> chamfer_point_ids;
    std::string chamfer_axis_segment_id;
    std::string tip_sketch_id;
    std::string tip_sketch_serialized;
    std::array<std::string, 3> tip_point_ids;
    std::string tip_axis_segment_id;
    HoleType type{HoleType::Plain};
    double diameter{10.0};
    EndCondition bore_end_condition{EndCondition::Length};
    double bore_length{20.0};
    std::vector<ExtrusionParameters::EndTarget> bore_end_targets;
    double entrance_chamfer{};
    bool drill_point_enabled{};
    double drill_point_angle_degrees{118.0};
    bool exit_chamfer_enabled{};
    double exit_chamfer{};
    bool thread_enabled{};
    bool thread_modeled{};
    double thread_nominal_diameter{10.0};
    double thread_pitch{1.5};
    EndCondition thread_end_condition{EndCondition::Length};
    double thread_length{15.0};
    bool left_hand_thread{};
    bool operator==(const HoleParameters&) const = default;
};

// One opening: bore, optional drill point, internal thread and entrance cut.
struct ThreadParameters {
    bool enabled{true};
    bool modeled{};
    double bore_length{20.0};
    bool chamfer_enabled{};
    double chamfer_depth{1.0};
    double chamfer_angle_degrees{90.0};
    double nominal_diameter{10.0};
    double pitch{1.5};
    double profile_diameter{8.3762};
    bool custom_profile_diameter{};
    ThreadStandard standard{ThreadStandard::Metric};
    ThreadSide side{ThreadSide::Internal};
    std::string designation{"M10"};
    ExtrusionDirection direction{ExtrusionDirection::Forward};
    ProfileExtentMode extent_mode{ProfileExtentMode::OneSide};
    double length_forward{15.0};
    double length_reverse{15.0};
    EndCondition end_condition_forward{EndCondition::Length};
    EndCondition length_end_condition{EndCondition::Length};
    std::vector<ExtrusionParameters::EndTarget> end_targets_forward;
    std::vector<ExtrusionParameters::EndTarget> length_end_targets;
    double runout_pitch_factor{2.0};
    bool left_hand{};
    bool operator==(const ThreadParameters&) const = default;
};

struct ShaftThreadParameters {
    bool modeled{};
    bool left_hand{};
    zima::kernel::FaceReference cylinder;
    zima::kernel::FaceReference start;
    std::optional<zima::kernel::FaceReference> chamfer;
    std::optional<zima::kernel::FaceReference> end;
    ThreadStandard standard{ThreadStandard::Metric};
    std::string designation{"M10"};
    double nominal_diameter{10.0};
    double root_diameter{8.160};
    double pitch{1.5};
    double length{15.0};
    EndCondition end_condition{EndCondition::Length};
    bool runout_enabled{true};
    double runout_pitch_factor{2.0};
    bool operator==(const ShaftThreadParameters&) const = default;
};

struct DrillPointParameters {
    std::vector<zima::kernel::FaceReference> bottom_faces;
    double included_angle_degrees{118.0};
    bool operator==(const DrillPointParameters&) const = default;
};

// An Assembly supplies a native frozen operand in the same history slot as
// an import. Its revision-independent source and material regions travel
// with the operand. Ordinary STEP imports have no Assembly dependency.
struct WeldmentSource;
bool same_weldment(const std::shared_ptr<const WeldmentSource>&,
                   const std::shared_ptr<const WeldmentSource>&);
struct ImportedStepParameters {
    std::string source_path;
    std::string component_path;
    std::shared_ptr<const std::string> frozen_brep;
    zima::kernel::ImmutableVector<zima::kernel::StepRequest::TopologyIdentity> topology;
    std::optional<double> mesh_deflection; // Import-local display mesh choice.
    bool allow_invalid_geometry{};
    std::shared_ptr<const WeldmentSource> weldment;
    // Stable provenance of an optional, self-contained Assembly cutter.
    std::string cut_assembly_id,cut_feature_id;
    bool operator==(const ImportedStepParameters& other) const {
        if(cut_assembly_id!=other.cut_assembly_id||cut_feature_id!=other.cut_feature_id)return false;
        if (!same_weldment(weldment,other.weldment) || source_path != other.source_path ||
            component_path != other.component_path ||
            topology != other.topology || mesh_deflection != other.mesh_deflection ||
            allow_invalid_geometry != other.allow_invalid_geometry) return false;
        if (frozen_brep == other.frozen_brep) return true;
        return frozen_brep && other.frozen_brep &&
            *frozen_brep == *other.frozen_brep;
    }
};

// One profile owned by a 3D Sweep.  The profile has its own stable identity;
// `point_id` and `incoming` identify its derived station independently of
// displayed numbering and of the current radius. Inactive inputs persist.
// Empty station sketches inherit the preceding defined Sweep profile.
[[nodiscard]] bool sweep3d_profile_has_geometry(const zima::sketcher::Sketch& sketch);

struct Sweep3DProfile {
    std::string id;
    std::string point_id;
    std::string sketch_id;
    std::string sketch_serialized;
    bool incoming{};
    std::string correspondence_start_point_id;
    bool correspondence_reversed{};
    bool operator==(const Sweep3DProfile&) const = default;
};

struct Sweep3DCorrespondence {
    std::vector<std::string> point_ids;
    std::vector<zima::kernel::Vec3> positions;
    bool closed{true};
};
[[nodiscard]] Sweep3DCorrespondence sweep3d_profile_correspondence(
    const zima::sketcher::Sketch& sketch, const std::string& start_point_id = {}, bool allow_open = false,
    bool reversed = false);

struct Sweep3DParameters {
    // A complete ordinary Curve3D is embedded in the history feature.  Its
    // child Point IDs and input/output roles identify profile stations.  It is
    // not duplicated in PartDocument::constructions and consequently does
    // not appear as an independent Tree object.
    ConstructionObject path;
    std::vector<Sweep3DProfile> profiles;
    ProfileResultType result_type{ProfileResultType::Solid};
    ThinMode thin_mode{ThinMode::OneSide};
    double thickness{1.0};
    bool operator==(const Sweep3DParameters&) const = default;
};

// Derived stations keep their parent Point identity independently of row numbering.
struct Curve3DStation {
    std::string point_id;
    std::string label;
    zima::kernel::Vec3 origin;
    zima::kernel::Vec3 tangent;
    bool incoming{};
    bool active{true};
};
struct Curve3DRoute {
    std::vector<Curve3DStation> stations;
    std::vector<zima::kernel::Sweep3DRequest::PathSegment> segments;
};
[[nodiscard]] Curve3DRoute curve3d_route(const ConstructionObject& path);
struct HistoryContainer;
[[nodiscard]] std::string sweep3d_cap_key(
    const ConstructionObject& path, std::size_t segment, bool start);
[[nodiscard]] std::string sweep3d_cap_label(
    const HistoryContainer& container, std::string_view key);
// Radius annotations derived from the analytical route using the persisted path placement.
[[nodiscard]] std::vector<zima::kernel::ViewerDimension> curve3d_radius_dimensions(
    const ConstructionObject& path);

// The path owns its plane reference; profile stations belong to persisted
// Sketch points and use the same correspondence contract as 3D Sweep/Loft.
struct Sweep2DParameters {
    std::string path_sketch;
    bool path_reversed{};
    std::optional<ConstructionReference> path_plane;
    std::vector<Sweep3DProfile> profiles;
    std::string& sketch_data(std::size_t stage) {
        return stage==0 ? path_sketch : profiles.at(stage-1).sketch_serialized;
    }
    const std::string& sketch_data(std::size_t stage) const {
        return stage==0 ? path_sketch : profiles.at(stage-1).sketch_serialized;
    }
    auto sketches() {
        return std::views::iota(std::size_t{0},profiles.size()+1) |
            std::views::transform([this](std::size_t i)->std::string& {return sketch_data(i);});
    }
    auto sketches() const {
        return std::views::iota(std::size_t{0},profiles.size()+1) |
            std::views::transform([this](std::size_t i)->const std::string& {return sketch_data(i);});
    }
    ProfileResultType result_type{ProfileResultType::Solid};
    ThinMode thin_mode{ThinMode::Symmetric};
    double thickness{1.0};
    bool reference_valid{true};
    bool operator==(const Sweep2DParameters&) const = default;
};

// Three owned Sketches: base orbit, radial evolution, and normal section.
// Their identities and the explicitly chosen orbit Point survive parameter edits.
struct FlatSpiralParameters {
    double turns{3.};
    double inner_leg{},outer_leg{},bend_radius{1.};
    bool operator==(const FlatSpiralParameters&) const = default;
};
struct HelicalSweepParameters {
    ProfileResultType result_type{ProfileResultType::Solid};
    ThinMode thin_mode{ThinMode::Symmetric};
    double thickness{1.0};
    bool reference_valid{true};
    std::array<std::string, 3> sketches;
    std::string circle_id;
    std::string start_point_id;
    std::string guide_start_point_id;
    double pitch{5.0};
    bool left_handed{};
    bool curve_only{};
    std::optional<FlatSpiralParameters> spiral;
    bool operator==(const HelicalSweepParameters&) const = default;
};


// Resolves a container's origin (from position references, falling back to
// the entered x/y/z when none are set) and orientation (FRONT/TOP reference
// frame composed with the manual rotation_offset_* correction) the same way
// for every container kind (primitive solids, Extrusion, Revolution, ...).
// Returns whether every reference in `placement.references` could be found
// in `geometry`; on failure the previous x/y/z/rotation_* fields are kept as
// the under-constrained fallback.
[[nodiscard]] std::optional<double> measure_placement_reference_offset(const ConstructionReference&,
    const zima::kernel::ViewerReferenceGeometry&, const zima::kernel::Vec3& point);

struct CylindricalAngleFrame {
    zima::kernel::Vec3 axis_origin, axis, zero, radial;
    double radius{};
    const ConstructionReference* cylinder{};
    // Radius at an axial station t is radius + slope*t. Transient exact
    // evaluation data; the native reference still names its authored surface.
    double slope{};
    // An axis attachment rotates the reference frame without moving its origin.
    // Derived from the existing source reference, never persisted separately.
    bool on_axis{};
};
[[nodiscard]] const ConstructionReference* placement_angle_cylinder(
    const std::vector<ConstructionReference>&, const zima::kernel::ViewerReferenceGeometry&);
// Uses the same exact source geometry as placement. No modeling calculation.
[[nodiscard]] std::optional<CylindricalAngleFrame> cylindrical_angle_frame(
    const ConstructionReference&, const std::vector<ConstructionReference>&,
    const zima::kernel::ViewerReferenceGeometry&);
[[nodiscard]] std::optional<double> measure_placement_reference_value(
    const ConstructionReference&, const std::vector<ConstructionReference>&,
    const zima::kernel::ViewerReferenceGeometry&, const zima::kernel::Vec3&);
[[nodiscard]] std::optional<double> measure_placement_frame_angle(
    const ConstructionReference&, const std::vector<ConstructionReference>&,
    const zima::kernel::ViewerReferenceGeometry&, const Placement&);
[[nodiscard]] std::optional<double> measure_placement_frame_angle(
    const ConstructionReference&, const std::vector<ConstructionReference>&,
    const zima::kernel::ViewerReferenceGeometry&, const ConstructionObject&);

// Ordered three-point and edge/plane/point definitions establish the
// container's complete local XY frame.  This query keeps automatic Sketch
// work-plane selection aligned with the shared placement solver without
// reinterpreting persisted single FRONT references.
[[nodiscard]] bool placement_references_define_local_xy_work_plane(
    const std::vector<ConstructionReference>& references,
    const zima::kernel::ViewerReferenceGeometry& geometry);

[[nodiscard]] bool resolve_placement(
    Placement& placement, const zima::kernel::ViewerReferenceGeometry& geometry,
    zima::kernel::Vec3* base_rotation = nullptr,
    bool* orientation_from_reference = nullptr);
// Re-expresses a valid one-direction placement without moving its resolved
// frame. Older definitions could store the remaining free roll in a
// constrained world-Euler component. Current placement data stores that roll
// in the single editable local component (FRONT: RY, TOP: RZ). This helper is
// intentionally explicit so native-format conversion can normalize authored
// factory data without making ordinary regeneration guess at user intent.
[[nodiscard]] bool reparameterize_single_orientation_placement(
    Placement& placement,
    const zima::kernel::ViewerReferenceGeometry& geometry);

// Point-only policy: a plane parallel to the first circular reference has a
// derived distance. Authored offsets remain persisted for a later tilt.
[[nodiscard]] std::vector<std::optional<double>> point_circle_plane_offsets(
    const std::vector<ConstructionReference>&, const kernel::ViewerReferenceGeometry&);
[[nodiscard]] bool resolve_point_placement(Placement&, const kernel::ViewerReferenceGeometry&,
    kernel::Vec3* base_rotation = nullptr, bool* orientation_from_reference = nullptr);

struct HolesParameters {
    std::string sketch_id;
    double diameter{5.0};
    bool operator==(const HolesParameters&) const = default;
};

struct FlatParameters {
    std::string sketch_id;
    bool sheet_attachment{};
    double thickness{1.0};
    bool thickness_override{};
    ExtrusionDirection direction{ExtrusionDirection::Forward};
    bool operator==(const FlatParameters&) const = default;
};

enum class SheetFromBodyFaceRole {
    Skin,
    OppositeSkin,
    Adjacent,
    BendInner,
    BendOuter,
};

enum class SheetFromBodyEdgeRole {
    Boundary,
    Entry,
    Exit,
};

// A source face may keep one topology identity while its analytic support is
// edited. The last calculated support is persisted as comparison and repair
// evidence; it is never a substitute for resolving the topology identity.
struct SheetFromBodySurfaceSignature {
    kernel::SurfaceGeometry::Kind kind{kernel::SurfaceGeometry::Kind::Plane};
    kernel::Vec3 origin;
    kernel::Vec3 axis;
    kernel::Vec3 radial;
    double radius{};
    double axial_min{};
    double axial_max{};
    bool reversed{};
    bool operator==(const SheetFromBodySurfaceSignature&) const = default;
};

struct SheetFromBodyFaceBinding {
    kernel::FaceReference reference;
    SheetFromBodyFaceRole role{SheetFromBodyFaceRole::Skin};
    // Explicit orientation of the source side used by the conversion. This
    // remains meaningful even when the numeric offset is zero.
    int side{1};
    SheetFromBodySurfaceSignature last_valid_surface;
    bool operator==(const SheetFromBodyFaceBinding&) const = default;
};

struct SheetFromBodyEdgeBinding {
    kernel::EdgeReference reference;
    SheetFromBodyEdgeRole role{SheetFromBodyEdgeRole::Boundary};
    int direction{1};
    std::array<kernel::Vec3,2> last_valid_endpoints{};
    bool operator==(const SheetFromBodyEdgeBinding&) const = default;
};

// One generated native Flat or Bend is associated with every source face and
// edge that defines its material region. The stable region ID is authored
// once; neither history row numbers nor OCCT enumeration define ownership.
struct SheetFromBodyChildBinding {
    std::string feature_id;
    std::string region_id;
    bool bend{};
    bool root{};
    bool detached{};
    bool references_valid{true};
    // Nominal attachment belongs to the conversion boundary graph. Keep the
    // ordinary material ancestry separately from the graph reference owner.
    std::string parent_feature_id;
    std::vector<ConstructionReference> ordinary_attachment;
    std::vector<SheetFromBodyFaceBinding> faces;
    std::vector<SheetFromBodyEdgeBinding> edges;
    bool operator==(const SheetFromBodyChildBinding&) const = default;
};

// Non-geometric history boundary for an associative Sheet-from-Body
// conversion. Generated ordinary Flats/Bends follow it in the same Body. The
// boundary owns only their source association; the children keep their normal
// native identities and editable definitions.
struct SheetFromBodyParameters {
    // Ordered display record retained for the existing Tree and inspection
    // paths. Binding identity is stored independently in child_bindings.
    std::vector<std::string> generated_features;
    std::vector<SheetFromBodyChildBinding> child_bindings;
    // Exact native reference packet (analytic supports and native endpoints),
    // authored once per source/RIP generation, never reconstructed from pixels.
    std::string boundary_graph;
    // Exact source-operation fingerprint and authored RIP/frame inputs.
    // Compact packet ordering is not a source geometry change.
    std::string boundary_source_inputs;
    std::string source_body_id;
    SheetFromBodyFaceBinding source_face;
    // Empty keeps the complete connected-sheet behavior. Otherwise these
    // explicitly selected source supports limit conversion to the root and
    // the connecting paths required to reach the included regions.
    std::vector<SheetFromBodyFaceBinding> included_faces;
    // Ordinary Sketches whose non-construction geometry defines local seams.
    // Standalone Sketch features in the conversion Body are owned RIP inputs
    // while children remain bound. They retain their native geometry, frames
    // and calculation order and become ordinary Sketches on complete release.
    std::vector<std::string> rip_sketches;
    double thickness{1.0};
    bool thickness_override{};
    bool replaces_body{};
    bool operator==(const SheetFromBodyParameters&) const = default;
};

// A Sheet Profile owns one open planar Sketch. Its evaluated straight and
// circular spans drive ordinary Flat and Bend history containers immediately
// following this parent. Generated children retain their normal native feature
// identities; this definition is the single source of their linked geometry.
// The persisted Feature extent owns the two stable width sides used by every
// generated material feature.  Side 1 and Side 2 keep their identities when
// the physical direction is reversed, exactly like an ordinary Feature.
// The first generated Flat or Bend remains an ordinary editable master whose
// exact endpoint interval propagates to the other children. An explicit edit
// in Profile Properties resets that master interval from these parent values.
struct SheetProfileParameters {
    std::string sketch_id;
    std::string start_point_id;
    // First authored material span. Its ordinary Sketch dimensions expose the
    // same common width for native downstream editing.
    std::string master_feature_id;
    // Only None/Extrusion and Length/UpTo are meaningful for Profile width.
    // The shared Feature definition deliberately retains the inactive side,
    // symmetry and reversed-side state instead of translating them into one
    // total width.  With symmetry, 50 mm therefore means 50 + 50 mm.
    FeatureParameters width;
    // The first generated Bend owns the editable value. The parent persists
    // its common source so every generated Flat/Bend receives one thickness.
    double thickness{1.0};
    bool thickness_override{};
    // Material lies on this side of the one oriented finished contour (+1
    // left, -1 right, 0 centred for a free Profile). For one-sided material this authored
    // contour is the inner or outer skin of an individual Bend; the opposite
    // skin is always derived by the material-thickness offset.
    int material_side{1};
    bool sheet_attachment{};
    bool operator==(const SheetProfileParameters&) const = default;
};

// Empty values identify an ordinary independent feature. A generated child is
// addressed by the stable curve identity in its owning Sheet Profile Sketch,
// never by its current row number or by OCCT enumeration.
struct SheetProfileBinding {
    std::string parent_id;
    std::string curve_id;
    bool reversed{};
    // Null inherits the group's width. An explicit extent is measured from
    // the driving route frame and retains the ordinary two-side contract.
    std::optional<FeatureParameters> width;
    bool operator==(const SheetProfileBinding&) const = default;
};

// A direct sheet-metal strip whose neutral surface rotates uniformly along a
// straight axis.  The authored identities below are semantic prefixes used by
// the generated profiles; sampling density is calculation data and never part
// of persistent topology identity.
struct TwistedSheetParameters {
    double width{50.0};
    double length{100.0};
    double angle_degrees{90.0};
    double thickness{1.0};
    // Empirical manufacturing correction added to the calculated neutral-
    // surface development. It may be positive or negative.
    double developed_length_correction{};
    bool reverse{};
    bool sheet_attachment{};
    bool thickness_override{};
    // Joining-face material lies on this side of local -X. Independent of
    // the selected endpoint and the authored direction of the twist.
    int attachment_material_side{1};
    bool operator==(const TwistedSheetParameters&) const = default;
};

[[nodiscard]] double twisted_sheet_developed_length(
    const TwistedSheetParameters& parameters);

struct BendParameters {
    std::array<double,2> corner{};
    // Conversion chooses the tangent from the adjacent analytical cylinders.
    // Unattached/manual ends retain the ordinary signed-extension convention.
    std::array<std::optional<bool>,2> corner_reversed{};
    // Present only while a conversion owns the computed allowance. Native
    // endpoint dimensions then express the user's delta from this basis.
    std::optional<std::array<double,2>> conversion_base_extensions;
    std::string sketch_id;
    bool sheet_attachment{};
    // Path and end profile; the start profile is the ordinary owned Sketch.
    std::array<std::string,2> auxiliary_sketches;
    double radius{5.0};
    double angle_degrees{90.0};
    double thickness{1.0};
    double k_factor{0.5};
    bool thickness_override{};
    bool k_factor_override{};
    bool radius_follows_thickness{};
    std::optional<BendingToolRecord> tooling;
    bool operator==(const BendParameters&) const = default;
};

// Deforms an already calculated planar sheet around one ordinary Sketch
// segment. The segment direction and fixed_side retain the two independently
// authored side choices. The Sketch plane side is the physical bend side.
struct LineBendParameters {
    std::string sketch_id;
    std::string segment_id;
    double radius{5.0};
    double angle_degrees{90.0};
    double thickness{1.0};
    double k_factor{0.5};
    bool thickness_override{};
    bool k_factor_override{};
    int fixed_side{1};
    std::optional<BendingToolRecord> tooling;
    bool operator==(const LineBendParameters&) const = default;
};

struct SheetStateParameters {
    bool all{true};
    std::vector<std::string> owners;
    bool operator==(const SheetStateParameters&) const = default;
};
struct SolidStateParameters {
    bool all{true};
    double coefficient{1};
    std::vector<std::string> owners;
    bool operator==(const SolidStateParameters&) const = default;
};
struct SheetTabRim {
    kernel::EdgeReference edge;
    // Last resolved interval on the neutral arc, relative to its full midpoint.
    double lower{},upper{};
    bool missing{};
    bool operator==(const SheetTabRim&) const = default;
};
struct SheetTabParameters {
    std::string source_id;
    bool second_end{true};
    double offset{},width{8},height{8};
    std::optional<SheetTabRim> rim; // Empty for the end-only Part 70 definition.
    bool operator==(const SheetTabParameters&) const = default;
};

struct SheetTransitionParameters {
    std::array<std::string,2> sketches; // Owned serialized Sketches, not external inputs.
    std::string end_origin_id;
    zima::kernel::Vec3 end_position{0,0,150},end_rotation{};
    std::array<unsigned,2> facets{4,4};
    double thickness{1},inside_radius{1},k_factor{.5};
    bool thickness_override{};
    bool end_notches{},short_bend_axes{},rectangle_reliefs{};
    double end_notch_depth{1.5},bend_axis_end_length{20},rectangle_relief_depth{1.5};
    std::set<std::string> relieved_bends; // Recorded group membership; rectangle_reliefs controls both complete corners.
    bool operator==(const SheetTransitionParameters&)const=default;
};
struct BoundaryCurveSource {
    std::string owner_id; // Original source container.
    std::string curve_id; // Empty selects the whole open chain.
    enum class Kind { Curve, Edge };
    Kind kind{Kind::Curve};
    kernel::SurfaceContinuity continuity{kernel::SurfaceContinuity::G0};
    std::optional<kernel::FaceReference> support;
    bool support_reversed{};
    bool operator==(const BoundaryCurveSource&)const=default;
};
struct BoundarySurfaceParameters {
    std::vector<BoundaryCurveSource> boundaries{4};
    bool operator==(const BoundarySurfaceParameters&)const=default;
};
struct SurfaceThickenParameters {
    kernel::FaceReference face;
    double thickness{1.};
    kernel::SurfaceThicknessSide side{kernel::SurfaceThicknessSide::First};
    bool sheet_panel{};
    std::optional<kernel::PanelHem> hem;
    bool operator==(const SurfaceThickenParameters&)const=default;
};
struct SheetFormParameters {
    // Complete independent native Part, including calculated viewer packets.
    // Shared immutable storage avoids copying its payload for dialog drafts.
    std::shared_ptr<const std::string> definition;
    std::array<std::string,4> bodies;
    std::string cut_sketch,flat_sketch,symbol_sketch,source_name;
    kernel::FaceReference surface,support;
    double thickness{1};
    bool operator==(const SheetFormParameters& other)const {
        return (definition==other.definition||(definition&&other.definition&&*definition==*other.definition))&&
            bodies==other.bodies&&cut_sketch==other.cut_sketch&&flat_sketch==other.flat_sketch&&
            symbol_sketch==other.symbol_sketch&&source_name==other.source_name&&surface==other.surface&&
            support==other.support&&thickness==other.thickness;
    }
};
struct SurfaceSewingParameters {
    std::vector<kernel::FaceReference> faces;
    bool operator==(const SurfaceSewingParameters&)const=default;
};
struct SurfaceIntersectionParameters {
    std::array<kernel::FaceReference,2> faces;
    bool operator==(const SurfaceIntersectionParameters&)const=default;
};
struct SurfaceTrimParameters {
    kernel::FaceReference target;
    std::vector<kernel::SurfaceTrimTool> tools;
    kernel::Vec3 seed;
    bool seed_valid{};
    std::string retained_region_key;
    bool operator==(const SurfaceTrimParameters&)const=default;
};
struct GeneralSurfaceBoundary;
struct LoftParameters {
    // Owned planar Sketch identities, with independent parent-local placement.
    std::vector<GeneralSurfaceBoundary> sketches;
    std::vector<std::string> profiles, guides;
    // Authored first point keyed by owned profile Feature identity.
    std::map<std::string,std::string> correspondence_starts;
    std::set<std::string> correspondence_reversed;
    ProfileResultType result_type{ProfileResultType::Solid};
    ThinMode thin_mode{ThinMode::OneSide};
    double thickness{1.};
    bool operator==(const LoftParameters&)const=default;
};
struct GeneralSurfaceBoundary;
struct GeneralSurfaceParameters {
    std::vector<GeneralSurfaceBoundary> boundaries;
    bool operator==(const GeneralSurfaceParameters&)const=default;
};
// Block members are native entries of this Body. Their order is significant:
// a subtractive member also cuts the material preceding the insertion.
// After Explode the retained placement is an independent local Origin.
struct PartBlockParameters {
    std::string source_document, source_body, source_path;
    std::vector<std::string> members;
    std::map<std::string,std::string> identities;
    bool linked{};
    bool cut_tool{};
    bool operator==(const PartBlockParameters&) const = default;
};
struct HistoryContainer {
    std::string id;
    std::string feature_id;
    std::string feature_parent_id;
    std::string name{"Prvek"};
    bool origin_point_visible{};
    bool origin_text_visible{};
    SweepPrecision sweep_precision;
    FeatureKind feature_kind{FeatureKind::Feature};
    ContainerOrigin container_origin;
    CombineMode combine_mode{CombineMode::Add};
    Placement placement;
    DerivedCopyParameters derived_copy;
    ExtrusionParameters extrusion;
    RevolutionParameters revolution;
    FeatureParameters feature;
    Sweep3DParameters sweep3d;
    HelicalSweepParameters helical;
    Sweep2DParameters sweep2d;
    ImportedStepParameters imported_step;
    EdgeTreatmentParameters edge_treatment;
    ShellParameters shell;
    kernel::InfillParameters infill;
    HoleParameters hole;
    HolesParameters holes;
    BendParameters bend;
    LineBendParameters line_bend;
    FlatParameters flat;
    SheetFromBodyParameters sheet_from_body;
    SheetProfileParameters sheet_profile;
    SheetProfileBinding sheet_profile_binding;
    MechKeywayParameters mech_keyway;
    MechGrooveParameters mech_groove;
    MechVPulleyParameters mech_v_pulley;
    MechSplineParameters mech_spline;
    MechGearParameters mech_gear;
    MechKeywayBinding mech_keyway_binding;
    MechKeywayBinding mech_spline_binding;
    MechKeywayBinding mech_gear_binding;
    // One interaction/dependency contract for generated mechanics children.
    // The existing keyway document representation remains unchanged.
    [[nodiscard]] const MechKeywayBinding& mechanics_binding() const {
        if(!mech_gear_binding.parent_id.empty())return mech_gear_binding;
        return mech_spline_binding.parent_id.empty()?mech_keyway_binding:mech_spline_binding;
    }
    TwistedSheetParameters twisted_sheet;
    SheetStateParameters sheet_state;
    SolidStateParameters solid_state;
    SheetTransitionParameters sheet_transition;
    SheetTabParameters sheet_tab;
    BoundarySurfaceParameters boundary_surface;
    SurfaceSewingParameters surface_sewing;
    SurfaceThickenParameters surface_thicken;
    SheetFormParameters sheet_form;
    SurfaceIntersectionParameters surface_intersection;
    SurfaceTrimParameters surface_trim;
    GeneralSurfaceParameters general_surface;
    LoftParameters loft;
    ThreadParameters thread;
    ShaftThreadParameters shaft_thread;
    DrillPointParameters drill_point;
    std::optional<PartBlockParameters> block;
    bool suppressed{};
    std::set<std::string> value_locks;
    [[nodiscard]] bool is_surface_result() const {
        if(feature_kind==FeatureKind::Feature&&feature.type==FeatureType::Projection)
            return feature.projection.output==ProjectionOutput::Surface;
        if(feature_kind==FeatureKind::Feature&&feature.type==FeatureType::Wrapping)
            return feature.wrapping.output==WrappingOutput::Surface;
        return feature_kind==FeatureKind::SurfaceTrim || feature_kind==FeatureKind::BoundarySurface || feature_kind==FeatureKind::SurfaceSewing || feature_kind==FeatureKind::GeneralSurface ||
            (feature_kind==FeatureKind::Shell && shell.thickness==0.) ||
            (feature_kind==FeatureKind::Sweep2D && sweep2d.result_type==ProfileResultType::Surface) ||
            (feature_kind==FeatureKind::Sweep3D && sweep3d.result_type==ProfileResultType::Surface) ||
            (feature_kind==FeatureKind::Loft && loft.result_type==ProfileResultType::Surface) ||
            (feature_kind==FeatureKind::HelicalSweep && helical.result_type==ProfileResultType::Surface) ||
            (feature_kind==FeatureKind::Extrusion && extrusion.result_type==ProfileResultType::Surface) ||
            (feature_kind==FeatureKind::Revolution && revolution.result_type==ProfileResultType::Surface) ||
            (feature_kind==FeatureKind::Feature && feature.type==FeatureType::Modeling && feature.result_type==ProfileResultType::Surface);
    }
    bool operator==(const HistoryContainer&) const = default;
};

struct GeneralSurfaceBoundary {
    // Owned Sketch features have an independent, parent-local placement.
    // Curve3D definitions inherit the Surface frame; their Points are local.
    // List order never defines object identity.
    std::string sketch_serialized;
    std::optional<ConstructionObject> curve;
    std::optional<HistoryContainer> sketch_feature;
    std::string sketch_parent_id;
    // General Surface interior constraint. Owned definition order and identity
    // remain shared with perimeter curves and their ordinary editing lifecycle.
    bool guide{};
    bool operator==(const GeneralSurfaceBoundary&)const=default;
};

[[nodiscard]] zima::kernel::ViewerMesh sweep3d_profiles_viewer_mesh(
    const HistoryContainer& container);
[[nodiscard]] ConstructionObject sweep3d_display_path(const HistoryContainer&);
[[nodiscard]] zima::kernel::ViewerMesh sweep3d_preview_mesh(const HistoryContainer&,bool include_profiles=true);

class PartDocument {
public:
    std::optional<BendingToolRecord> bending_tool_default;
    DimensionIdentifiers dimension_identifiers;
    [[nodiscard]] std::vector<DimensionParameter> dimension_parameters() const;
    void synchronize_dimension_identifiers();
    std::string document_id;
    std::string name{"Nový díl"};
    std::map<std::string, std::string> user_parameters;
    std::vector<std::string> user_parameter_order;
    std::map<std::string, std::map<std::string, std::string>> user_parameter_labels;
    std::map<std::string, std::map<std::string, std::string>> user_parameter_values;
    std::string relations; // Authored UTF-8 source, including comments and whitespace.
    std::map<std::string, std::string> document_units{
        {"Length", "mm"}, {"Angle", "deg"}, {"Mass", "kg"},
        {"Time", "s"}, {"Temperature", "C"}, {"Stress", "MPa"}};
    std::map<std::string, std::string> document_precision{
        {"linear_tolerance", "0.001"}, {"angular_tolerance", "0.001"},
        {"mesh_deflection", "0.1"}, {"decimal_places", "3"}, {"sheet_cut_tolerance", "0.05"}};
    std::map<std::string, std::string> physical_parameters;
    std::map<std::string, std::string> physical_parameter_units;
    std::map<std::string, std::map<std::string, std::string>>
        material_parameter_descriptions;
    zima::document::FamilyDocument family;
    std::vector<zima::document::FeatureGroup> feature_groups;
    std::vector<zima::document::CfdStudy> cfd_studies;
    std::vector<BrakeStudy> brake_studies;
    std::vector<PrintStudy> print_studies;
    TrussStudies sketch_trusses;
    std::string family_table{"{\"bindings\":{},\"columns\":[],\"instances\":[]}"};
    // JSON-encoded array of custom named camera views saved from the
    // "Pohled kolmo" orientation dialog, mirroring Python's
    // document.document_settings["named_views"].
    std::string named_views{"[]"};
    SketchViewStates sketch_views;
    std::vector<zima::document::SectionDefinition> sections;
    std::vector<zima::kernel::SavedMeasurement> measurements;
    std::vector<zima::document::ToleranceStudy> tolerance_studies;
    zima::document::ManufacturingTolerance manufacturing_tolerance;
    std::vector<zima::symbols::Placement> symbol_annotations;
    std::vector<BodyProperties> body_properties;
    std::vector<BodyFlexibilityDefinition> flexibility;
    std::vector<zima::kernel::DimensionLayoutEntry> dimension_layouts;
    // Display colour of the calculated body.  It is presentation metadata;
    // changing it never invalidates or recalculates OCCT geometry.
    std::string body_color{"#B9C2CC"};
    zima::kernel::Appearance appearance;
    // Optional presentation overrides addressed by persisted ZIMA face
    // identity (owner_id + semantic_key), never by OCCT enumeration order.
    std::map<std::string, std::string> face_colors;
    // Manual display overrides for authored surface wires. Calculation and
    // persisted topology references are independent of this presentation data.
    std::map<std::string, bool> surface_wire_visibility;
    BodyHistoryGraph body_history;
    void validate_body_ownership() const;
    void validate_sheet_from_body() const;
    void validate_sheet_profiles() const;
    void validate_mech_keyways() const;
    void validate_mech_splines() const;
    void validate_mech_gears() const;
    [[nodiscard]] zima::kernel::ViewerMesh place_body_mesh(zima::kernel::ViewerMesh mesh, const std::string& body_id) const;
    [[nodiscard]] const BodyHistory* body_owner_for_object(const std::string& id) const;
    // Returns the live associative owner only while the generated Flat/Bend
    // remains bound. Detached children deliberately behave like ordinary
    // native sheet features everywhere else in the application.
    [[nodiscard]] const SheetFromBodyChildBinding*
        sheet_from_body_binding_for_child(const std::string& id,
            const HistoryContainer** parent = nullptr) const;
    [[nodiscard]] bool sheet_from_body_child_bound(
        const std::string& id) const;
    [[nodiscard]] zima::kernel::ViewerReferenceGeometry sketch_reference_geometry_for(
        const zima::sketcher::Sketch& sketch,
        zima::kernel::ViewerReferenceGeometry geometry) const;
    [[nodiscard]] PartDocument body_document(const std::string& body_id) const;
    [[nodiscard]] zima::kernel::ViewerReferenceGeometry body_origin_reference_geometry() const;
    void set_body_history(BodyHistoryGraph graph);
    void synchronize_derived_copy_sources();
    void erase_history_object(const std::string& id);
    std::vector<HistoryContainer> history;
    std::vector<zima::sketcher::Sketch> sketches;
    // Library insertion metadata is embedded in the native Part alongside its
    // editable Body history and participates in Undo/Redo.
    std::optional<std::string> symbol_editor_definition;
    // Native FORM library intent, copied independently with the definition.
    // False retains inward authoring; true offsets the authored skin outward.
    bool form_outward{};
    // Explicit candidate finish intent, independent of offset direction.
    bool form_corner_finish{};
    // Persisted diagnostics from reference evaluation, keyed by history owner.
    std::map<std::string,std::string> reference_errors;
    // Reference definitions retained after source deletion, until explicitly repaired.
    std::map<std::string,std::string> removed_reference_states;
    std::vector<ConstructionObject> constructions;
    std::vector<PartHistoryEntry> history_order;
    std::size_t history_cursor{std::numeric_limits<std::size_t>::max()};

    [[nodiscard]] std::size_t effective_history_cursor() const;
    [[nodiscard]] std::size_t body_operation_count_at_history_cursor() const;
    void set_history_cursor(std::size_t cursor);
    void insert_history_entry(PartHistoryKind kind, std::string id);

    [[nodiscard]] static PartDocument create_default();
    [[nodiscard]] static HistoryContainer create_sketch_container();
    [[nodiscard]] static HistoryContainer create_solid_state_container(bool restore=false);
    [[nodiscard]] static HistoryContainer create_twisted_sheet_container();
    [[nodiscard]] static HistoryContainer create_sheet_from_body_container();
    [[nodiscard]] static HistoryContainer create_sheet_profile_container(
        std::string sketch_id);
    [[nodiscard]] static HistoryContainer create_hole_container();
    [[nodiscard]] static HistoryContainer create_thread_container();
    [[nodiscard]] static HistoryContainer create_shaft_thread_container();
    [[nodiscard]] static zima::kernel::ThreadSurfaceRequest shaft_thread_request(
        const HistoryContainer& container,
        const zima::kernel::ViewerReferenceGeometry* references = nullptr);
    [[nodiscard]] static HistoryContainer create_drill_point_container();
    [[nodiscard]] static ConstructionObject create_construction(
        ConstructionKind kind);
    [[nodiscard]] ConstructionObject* find_construction(const std::string& id);
    [[nodiscard]] const ConstructionObject* find_construction(
        const std::string& id) const;
    // Origin's on-screen size is fixed, independent of model/scene size and
    // camera zoom. Axis arrow tips use the half-extent of the corresponding
    // Origin plane rectangle (see kDocumentOriginPlaneSize in
    // part_document.cpp). `reference_scene_size` is unused and kept only for
    // source compatibility with existing call sites.
    [[nodiscard]] zima::kernel::ViewerMesh origin_viewer_mesh(
        double reference_scene_size = 0.0) const;
    [[nodiscard]] zima::kernel::ViewerReferenceGeometry
        history_origin_reference_geometry_before(
            const std::string& container_id,
            double reference_scene_size = 0.0) const;
    [[nodiscard]] zima::kernel::ViewerReferenceGeometry
        sketch_placement_reference_geometry(const std::string& before = {}) const;
    // A container's own editing-mode Origin likewise has a fixed plane size,
    // the same for every ConstructionKind and distinct from the document's
    // own Origin. Its axis arrow tips use that plane's half-extent as well.
    // `reference_scene_size` is unused and kept only for source compatibility
    // with existing call sites.
    [[nodiscard]] zima::kernel::ViewerMesh construction_viewer_mesh(
        const std::string& editing_object_id = {},
        double reference_scene_size = 0.0,
        bool show_sweep_stations = false,
        const std::set<std::string>& excluded_features = {}) const;
    [[nodiscard]] zima::kernel::ViewerReferenceGeometry
        construction_reference_geometry_for(
            const std::string& object_id,
            zima::kernel::ViewerReferenceGeometry source_geometry) const;
    void resolve_constructions(
        zima::kernel::ViewerReferenceGeometry source_geometry = {});
    void resolve_constructions(zima::kernel::ViewerReferenceGeometry source_geometry,
        const HistoryReferenceViews& boundary_views);
    static void resolve_feature_rotation_axes(HistoryContainer&,const zima::kernel::ViewerReferenceGeometry&,double tolerance=1e-8);
    [[nodiscard]] std::vector<zima::kernel::ViewerEdge> extrusion_preview_edges(
        const HistoryContainer& container, double through_all_span = 1000.0,
        double through_all_reverse_span = 0.0, double draft_angle_degrees = 0.0,
        const PartDocument* reference_document = nullptr, double up_to_path_correction = 0.0,
        bool from_target_surface = false) const;
    [[nodiscard]] std::vector<zima::kernel::ViewerEdge> extrusion_preview_edges(
        const HistoryContainer& container,
        const zima::kernel::ViewerMesh& through_all_input, double draft_angle_degrees = 0.0,
        const PartDocument* reference_document = nullptr, double up_to_path_correction = 0.0,
        bool from_target_surface = false) const;
    // A Body-local command carrier may use the containing Part for native
    // end-reference lookup. The profile and returned wire remain Body-local.
    [[nodiscard]] std::vector<zima::kernel::ViewerEdge> feature_preview_edges(
        const HistoryContainer& container,
        const zima::kernel::ViewerMesh& through_all_input = {},
        const PartDocument* reference_document = nullptr) const;
    // Read-only Projection display from the already calculated target packet.
    // Includes source/result point markers; never supplies native reference data.
    [[nodiscard]] zima::kernel::ViewerMesh wrapping_preview_mesh(
        const HistoryContainer&,const zima::kernel::ViewerMesh&,const PartDocument* owners=nullptr,bool images=false) const;
    [[nodiscard]] zima::kernel::ViewerMesh projection_preview_mesh(
        const HistoryContainer& container, const zima::kernel::ViewerMesh& input,
          const PartDocument* reference_document = nullptr, bool* incomplete = nullptr) const;
    [[nodiscard]] std::vector<zima::kernel::ViewerEdge> primitive_preview_edges(
        const HistoryContainer& container) const;
    [[nodiscard]] std::vector<zima::kernel::ViewerEdge> primitive_preview_edges(
        const HistoryContainer& container,
        const zima::kernel::ViewerMesh& through_all_input) const;
    // Cosmetic thread presentation derived exclusively from persisted Hole
    // data. It is display-only wire geometry: no OCCT topology and no
    // selectable modeling reference is created.
    [[nodiscard]] std::vector<zima::kernel::ViewerEdge> hole_thread_edges(
        const HistoryContainer& container,
        const zima::kernel::ViewerMesh* supporting_body = nullptr,
        bool reverse = false,
        bool external_surface = false) const;
    [[nodiscard]] static double thread_length(const HistoryContainer& container);
    [[nodiscard]] std::vector<zima::kernel::ViewerEdge> thread_edges(
        const HistoryContainer& container,
        const zima::kernel::ViewerMesh* supporting_body = nullptr,
        std::optional<zima::kernel::ViewerAxis>* preview_axis = nullptr) const;
    [[nodiscard]] std::vector<zima::kernel::ViewerEdge> revolution_preview_edges(
        const HistoryContainer& container,
        const ExtrusionParameters::EndTarget* target=nullptr,
        const zima::kernel::ViewerAxis* axis=nullptr) const;
    [[nodiscard]] static HistoryContainer create_extrusion_container(
        std::string sketch_id);
    [[nodiscard]] static HistoryContainer create_feature_container(std::string sketch_id);
    [[nodiscard]] zima::kernel::ViewerMesh feature_result_mesh(const HistoryContainer&) const;
    [[nodiscard]] static HistoryContainer create_revolution_container(
        std::string sketch_id);
    static void resolve_copy_reference(DerivedCopyParameters&,const std::string& container_id,
        const Placement&,const zima::kernel::ViewerReferenceGeometry&);
    [[nodiscard]] static HistoryContainer create_sweep3d_container();
    // Placement belongs to the Sweep container. Its owned path retains native
    // identity and local Points, without applying the container transform again.
    static void set_sweep3d_owned_path(HistoryContainer&, ConstructionObject);
    [[nodiscard]] static HistoryContainer create_sweep2d_container();
    // Adopt a standalone Sketch after its FRONT/TOP references are normalized.
    // Preserve its physical frame while translating the Sketch-specific ROTATE.
    static void set_sweep2d_owned_path(HistoryContainer&, zima::sketcher::Sketch);
    static void reframe_sweep2d_sketches(HistoryContainer&, unsigned through_stage = 1);
    static void reverse_sweep2d_path(HistoryContainer&);
    [[nodiscard]] static Curve3DRoute sweep2d_route(const HistoryContainer&, double tolerance = 0.001);
    static std::size_t ensure_sweep2d_profile(HistoryContainer&, const std::string& point_id, bool incoming);
    static void resolve_sweep2d_planes(HistoryContainer&, const zima::kernel::ViewerReferenceGeometry&);
    [[nodiscard]] static bool sweep2d_accepts_path_plane(const ConstructionReference&, const zima::kernel::ViewerReferenceGeometry&);
    [[nodiscard]] static zima::kernel::Sweep3DRequest sweep2d_request(const HistoryContainer&, std::optional<double> linear_tolerance = std::nullopt);
    [[nodiscard]] static std::vector<zima::kernel::ViewerEdge> sweep2d_sketch_edges(const HistoryContainer& container);
    [[nodiscard]] static zima::kernel::ViewerMesh sweep2d_preview_mesh(const HistoryContainer&);
    [[nodiscard]] static HistoryContainer create_helical_sweep_container();
    static void reframe_helical_sketches(HistoryContainer& container, unsigned through_stage = 2);
    [[nodiscard]] static zima::kernel::Sweep3DRequest helical_sweep_request(const HistoryContainer& container, std::optional<double> linear_tolerance = std::nullopt);
    [[nodiscard]] static std::vector<zima::kernel::ViewerEdge> helical_preview_edges(const HistoryContainer& container);
    [[nodiscard]] static zima::kernel::ViewerMesh helical_curve_geometry(const HistoryContainer& container);
    [[nodiscard]] static zima::kernel::ViewerMesh helical_axis_geometry(const HistoryContainer& container, bool provisional = false);
    [[nodiscard]] static std::vector<zima::kernel::ViewerEdge> helical_sketch_edges(const HistoryContainer& container);

    // Recomputes the selected embedded profile's invisible Sketch frame from
    // its currently assigned path Point.  The Sketch geometry/identity is
    // preserved; only its resolved origin and orthonormal frame change.
    [[nodiscard]] static bool reframe_sweep3d_profile(
        HistoryContainer& container, std::size_t profile_index);
    [[nodiscard]] static HistoryContainer create_fillet_container(
        std::vector<zima::kernel::EdgeReference> edges);
    [[nodiscard]] static HistoryContainer create_chamfer_container(
        std::vector<zima::kernel::EdgeReference> edges);
    [[nodiscard]] static HistoryContainer create_shell_container(
        std::vector<zima::kernel::FaceReference> removed_faces = {});
    [[nodiscard]] static HistoryContainer create_imported_step_container(
        std::filesystem::path source_path, std::string component_path = {},
        std::string component_name = {});
    [[nodiscard]] HistoryContainer* find_container(const std::string& id);
    [[nodiscard]] const HistoryContainer* find_container(const std::string& id) const;
    [[nodiscard]] std::string next_numbered_name(
        std::string_view prefix, std::string_view excluded_id = {}) const;
    [[nodiscard]] std::optional<std::size_t> history_index(
        const std::string& id) const;
    [[nodiscard]] std::vector<zima::kernel::HistoryOperation> kernel_operations(
        bool allow_persisted_external_target = false, bool recover_errors = false) const;
    [[nodiscard]] static PartDocument load(
        const std::filesystem::path& path,
        std::vector<zima::kernel::BodyResult>* calculated_boundaries = nullptr,
        NativeCalculatedCachePtr* native_cache = nullptr);
    [[nodiscard]] nlohmann::json serialized(const std::vector<zima::kernel::BodyResult>& calculated = {}, const DocumentCopyIdentity& copy = {}, bool compact_cache = false, CacheStorageSources* cache_sources = nullptr) const;
    [[nodiscard]] static PartDocument from_serialized(const nlohmann::json&, std::vector<zima::kernel::BodyResult>* calculated = nullptr);
    void save(
        const std::filesystem::path& path,
        const std::vector<zima::kernel::BodyResult>& calculated_boundaries = {},
        const zima::document::DocumentCopyIdentity& copy = {}) const;
    // Returns the exact packed cache written to disk. Strict callers require
    // the same definition; a live session may explicitly prove that only
    // metadata changed while it retained the same immutable calculated packet.
    [[nodiscard]] NativeCalculatedCachePtr save_with_native_cache(
        const std::filesystem::path& path,
        const std::vector<zima::kernel::BodyResult>& calculated_boundaries,
        NativeCalculatedCachePtr reuse,
        const zima::document::DocumentCopyIdentity& copy = {},
        NativeCalculatedCacheReuse reuse_policy =
            NativeCalculatedCacheReuse::ExactDefinition) const;
};

// Calculation-only adapter: preserve exact authored curves and compose the
// resolved Sketch frame, owning Body and machining work frame. No solve/kernel.
[[nodiscard]] kernel::ProjectionRequest cam_sketch_request(const sketcher::Sketch&,
    const Placement& body_frame,const Placement& work_frame,bool bounded_region);

// Bounding-box diagonal of a mesh's vertices/edges/points, matching Python's
// `_scene_diagonal()`. Used to scale the Origin axes/planes proportionally
// to the scene instead of using a fixed size. Origin geometry itself
// (semantic keys starting with "origin:") is excluded from the bounds, same
// as Python treats the origin as a "reference" rather than scene content.
[[nodiscard]] double viewer_mesh_bounds_diagonal(
    const zima::kernel::ViewerMesh& mesh);

}  // namespace zima::document
