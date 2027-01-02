#pragma once
#include <zima/document/family_document.hpp>
#include <zima/document/feature_group.hpp>
#include <zima/document/cfd_study.hpp>
#include <zima/document/measurement_record.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <zima/document/tolerance_study.hpp>
#include <zima/assembly/exploded_view.hpp>
#include <zima/kernel/appearance.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/document/section.hpp>
#include <zima/assembly/fem_study.hpp>
#include <zima/assembly/weld.hpp>
#include <zima/assembly/frame_definition.hpp>
#include <zima/assembly/component_set_definition.hpp>
#include <zima/document/truss_definition.hpp>

#include <array>
#include <algorithm>
#include <cctype>
#include <zima/document/file_path.hpp>
#include <zima/document/document_copy.hpp>

#include <zima/kernel/geometry_kernel.hpp>
#include <zima/document/part_document.hpp>

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <limits>
#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>

namespace zima::assembly {

struct InstancePath {
    std::vector<std::string> occurrence_ids;

    [[nodiscard]] InstancePath child(const std::string& occurrence_id) const;
    [[nodiscard]] std::optional<InstancePath> parent() const;
    [[nodiscard]] std::string encoded() const;
    [[nodiscard]] static InstancePath decode(const std::string& encoded);
    bool operator==(const InstancePath&) const = default;
};

struct ComponentPlacement {
    double x{};
    double y{};
    double z{};
    double rotation_x{};
    double rotation_y{};
    double rotation_z{};
    bool operator==(const ComponentPlacement&) const = default;
};

enum class ComponentSourceKind {
    Part,
    Assembly,
    Pattern, // Assembly-owned group of dependent occurrences.
};

// Snapshot names are source filenames (including extensions) for native components.
// Derived copies retain their Assembly-owned labels.
inline bool is_skeleton_file(const std::filesystem::path& path) {
    auto name = document::path_to_utf8(path.filename());
    std::ranges::transform(name, name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return name.ends_with("_skeleton.prtz");
}

struct OccurrenceSnapshot {
    std::string occurrence_id;
    std::string name;
    std::string source_document_id;
    ComponentSourceKind source_kind{ComponentSourceKind::Part};
    bool manually_suppressed{};
    bool dependency_suppressed{};
    bool visible{true};
    bool grounded{};
    ComponentPlacement placement;
    std::vector<OccurrenceSnapshot> children;
    std::string derived_source_id;
    bool pattern_group{};
    bool source_missing{}; // Runtime availability; not part of persisted hierarchy.
    std::string source_name; // Runtime native model/variant display name.
    bool placement_valid{true};
    bool invalid_imported_geometry{}; // Runtime source diagnostic; never serialized in the hierarchy.
    // Runtime material data paired with the immutable child result. Rebuilt
    // during source hydration, never persisted in the occurrence hierarchy.
    std::optional<double> density_kg_mm3, nested_mass_kg;
    double mass_volume_mm3{};
    bool operator==(const OccurrenceSnapshot&) const = default;
};

enum class MateReferenceKind { Face, Axis, Point, CylinderFace, SphereFace };
[[nodiscard]] constexpr bool is_point_reference(MateReferenceKind kind) {
    return kind == MateReferenceKind::Point || kind == MateReferenceKind::SphereFace;
}
[[nodiscard]] constexpr bool is_axis_reference(MateReferenceKind kind) {
    return kind == MateReferenceKind::Axis || kind == MateReferenceKind::CylinderFace;
}
[[nodiscard]] constexpr bool is_round_surface_reference(MateReferenceKind kind) {
    return kind == MateReferenceKind::SphereFace || kind == MateReferenceKind::CylinderFace;
}
[[nodiscard]] constexpr bool round_plane_pair(MateReferenceKind a, MateReferenceKind b) {
    return (is_round_surface_reference(a) && b == MateReferenceKind::Face) ||
        (is_round_surface_reference(b) && a == MateReferenceKind::Face);
}
inline constexpr std::size_t max_component_mates=4;
[[nodiscard]] constexpr bool point_support_pair(MateReferenceKind a, MateReferenceKind b) {
    using K=MateReferenceKind;
    return (a==K::Point && (b==K::Face || b==K::Axis)) ||
           (b==K::Point && (a==K::Face || a==K::Axis));
}
[[nodiscard]] constexpr bool compatible_reference_kinds(MateReferenceKind a, MateReferenceKind b) {
    return a == b || (is_axis_reference(a) && is_axis_reference(b)) || round_plane_pair(a,b) || point_support_pair(a,b);
}
enum class MateKind {
    PlaneCoincident, AxisCoincident, PointCoincident, PlaneAngle, Tangent, GearTeeth
};
enum class MateStatus { Uncalculated, Valid, MissingReference, UnsupportedGeometry };

struct MateReference {
    MateReferenceKind kind{MateReferenceKind::Face};
    InstancePath instance_path;
    std::string owner_id;
    std::string semantic_key;
    bool operator==(const MateReference&) const = default;
};

// A single placement reference row stored directly on the component that is
// being positioned -- the Python reference design (component.parameters
// ["assembly_mates"]) rather than a separate top-level Mate document object.
// `component_reference` is the moving geometry, picked on the ORIGINAL
// (un-transformed) source body of the occurrence being placed itself;
// `target_reference` is the geometry it is placed against, which may live on
// the assembly's own origin/constructions or on another already-placed
// component. `mate_type`/`offset` select the solving semantics
// (PlaneCoincident/AxisCoincident/PointCoincident distance-or-coincidence,
// PlaneAngle angle). Flip requests opposite directions for coincidence or
// the opposite target plane normal. Signed angles follow the target reference
// orientation; Flip retains the opposite-normal (supplementary) choice.
// It has no effect on a point coincidence.
// Tangent uses one sphere or cylinder and one plane support. Offset is zero, limits are
// absent, and Flip selects the negative side of the plane's oriented normal.
struct ComponentPlacementReference {
    MateKind mate_type{MateKind::PlaneCoincident};
    MateReference component_reference;
    MateReference target_reference;
    double offset{};
    bool flip{};
    std::optional<double> lower_limit;
    std::optional<double> upper_limit;
    bool offset_locked{};
    // Identity belongs to the row, not its index or current geometric support.
    std::string id{zima::kernel::make_stable_id()};
    bool operator==(const ComponentPlacementReference&) const = default;
};

struct PlacementReferenceBinding {
    std::string occurrence_id;
    std::string row_id;
    bool operator==(const PlacementReferenceBinding&) const = default;
};

enum class MechanismJointKind { Revolute, Prismatic, Fixed, Spherical, Cylindrical };
enum class MechanismKinematics { Planar, Spatial };
enum class MechanismCouplingKind { RotationRatio, Screw };
struct MechanismReferencePair {
    MateReference first;
    MateReference second;
    bool operator==(const MechanismReferencePair&) const = default;
};
struct MechanismJoint {
    std::string id{zima::kernel::make_stable_id()};
    std::string name;
    MechanismJointKind kind{MechanismJointKind::Revolute};
    // Exactly one source: reuse an authoritative placement row, or author a
    // pair of native references for a joint (including loop closure).
    std::optional<PlacementReferenceBinding> placement_reference;
    std::optional<MechanismReferencePair> references;
    std::optional<double> lower; // radians or mm, according to joint kind
    std::optional<double> upper;
    // Explicit adoption of the construction coordinate, phase, direction and
    // limits. Its equality is replaced only inside this mechanism's motion.
    std::optional<PlacementReferenceBinding> coordinate_reference;
    bool operator==(const MechanismJoint&) const = default;
};
enum class MechanismPitchTransmissionKind { ParallelGears, OpenVBelt, CrossedVBelt, RollerChain };
struct MechanismPitchSupport {
    std::string source_document_id;
    kernel::EdgeReference reference;
    bool operator==(const MechanismPitchSupport&) const = default;
};
struct MechanismPitchTransmission {
    MechanismPitchTransmissionKind kind{MechanismPitchTransmissionKind::ParallelGears};
    MechanismPitchSupport first,second;
    bool operator==(const MechanismPitchTransmission&) const = default;
};
struct MechanismCoupling {
    std::string id{zima::kernel::make_stable_id()};
    MechanismCouplingKind kind{MechanismCouplingKind::RotationRatio};
    std::string first_joint,second_joint;
    double value{1}; // signed ratio, or positive screw lead in mm/revolution
    int handedness{1};
    // Authoritative native pitch references. When present, motion preparation
    // must resolve these again; value is only the last confirmed display ratio.
    std::optional<MechanismPitchTransmission> pitch_transmission;
    bool operator==(const MechanismCoupling&) const = default;
};
struct MechanismComponent {
    std::string occurrence_id; // immediate member of this owning Assembly
    bool grounded{};
    bool release_grounding{}; // explicit release of construction grounding
    bool operator==(const MechanismComponent&) const = default;
};

// The two fittings follow immediate mechanism members. The construction
// pose defines each mounting offset directly from its native sweep station.
struct MechanismHoseEnds {
    std::string first_occurrence,last_occurrence;
    bool operator==(const MechanismHoseEnds&) const = default;
};
// A Part owns its deformation and native input identity. Only this mechanism
// owns the coordinate association; repeated occurrences remain independent.
struct MechanismFlexibilityBinding {
    std::string occurrence_id,definition_id,input_id,joint_id;
    double ratio{1}; // signed mm/mm or degrees/degrees, relative to construction
    std::string id{zima::kernel::make_stable_id()};
    std::optional<MechanismHoseEnds> hose_ends;
    bool operator==(const MechanismFlexibilityBinding&) const = default;
};
struct MechanismJointPoint {
    std::string joint_id;
    bool second{};
    bool operator==(const MechanismJointPoint&) const = default;
};
struct MechanismBranch {
    std::array<MechanismJointPoint,3> points;
    int side{1}; // oriented triangle in the authored mechanism plane
    bool operator==(const MechanismBranch&) const = default;
};
enum class FollowerContact { Point, Roller, Flat };
struct MechanismFollower {
    std::string point_id,curve_id; // Native Point and Curve3D or Sketch ID
    std::string sketch_entity_id; // empty for an authored 3D route
    std::string carrier_id; // immediate occurrence, empty for an Assembly-fixed path
    // Empty document IDs select Assembly geometry. A Part reference also
    // names its immediate occurrence (carrier_id for the path).
    std::string point_occurrence_id, point_document_id, path_document_id;
    FollowerContact contact{FollowerContact::Point};
    double roller_radius{}; // mm, zero for contacts without a roller
    bool operator==(const MechanismFollower&) const = default;
};
// Program targets are existing Assembly Points. Each visit owns its motion
// and arrival rules. A blank start ID means the construction pose.
struct MechanismProgramStep {
    std::string id{zima::kernel::make_stable_id()};
    std::string target_id;
    std::string path{"line"}; // joints, line, curve
    std::string curve_id, sketch_entity_id;
    bool reverse{};
    int laps{}; // extra full turns before the destination station
    bool by_speed{};
    double timing{1}; // seconds or millimetres per second
    std::string arrival{"stop"}; // stop, pass, blend
    double dwell{}, tolerance{};
    bool keep_orientation{};
    kernel::Vec3 offset{}; // local to the destination frame
    bool operator==(const MechanismProgramStep&) const = default;
};
struct MechanismProgram {
    std::string point_id, start_id;
    std::vector<MechanismProgramStep> steps;
    bool operator==(const MechanismProgram&) const = default;
};
void validate_motion_program(const MechanismProgram&);
struct PlanarMechanismDefinition {
    std::string id{zima::kernel::make_stable_id()};
    std::string name;
    // Exact authored/last-valid frame, retained when a plane reference is lost.
    zima::kernel::Vec3 origin{};
    zima::kernel::Vec3 x_axis{1,0,0};
    zima::kernel::Vec3 y_axis{0,1,0};
    std::optional<MateReference> plane_reference;
    std::vector<MechanismComponent> components;
    std::vector<MechanismJoint> joints;
    std::vector<PlacementReferenceBinding> released_placement_references;
    std::vector<MechanismBranch> branches;
    std::string driven_joint_id;
    double drive_speed{1}; // radians/s or mm/s
    MechanismKinematics kinematics{MechanismKinematics::Planar};
    std::vector<MechanismCoupling> couplings;
    std::vector<MechanismFlexibilityBinding> flexibility;
    std::optional<MechanismFollower> follower;
    std::optional<MechanismProgram> program;
    bool operator==(const PlanarMechanismDefinition&) const = default;
};

struct ComponentConstraintState {
    int remaining_dof{6};
    // Cartesian translations followed by the stored RX/RY/RZ coordinates.
    std::array<bool, 6> coordinate_free{true, true, true, true, true, true};
};

// Full independent mate rows from version 64. Retain the old values only
// when version 63 refers to a row that can no longer be reconstructed.
struct PositionMateValue {
    MateKind kind{};
    double offset{};
    bool flip{};
    bool operator==(const PositionMateValue&) const = default;
};
struct ComponentPosition {
    std::string id{zima::kernel::make_stable_id()};
    std::string name;
    ComponentPlacement placement;
    std::map<std::string,PositionMateValue> mates;
    std::vector<ComponentPlacementReference> references;
    bool operator==(const ComponentPosition&) const = default;
};

struct GearSource;
struct PartOccurrence {
    // Source geometry is hydrated at Open; availability is runtime-only.
    std::string occurrence_id;
    std::string name;
    std::string source_document_id;
    std::filesystem::path source_path;
    ComponentSourceKind source_kind{ComponentSourceKind::Part};
    ComponentPlacement placement;
    bool grounded{};
    bool suppressed{};
    bool visible{true};
    zima::kernel::BodySnapshot calculated_source;
    std::vector<OccurrenceSnapshot> nested_snapshot;
    // Placement references entered directly in this component's own
    // Properties dialog. Populated rows
    // drive calculate_placement_references()'s ComponentPlacement solve.
    std::vector<ComponentPlacementReference> placement_references;
    // Source colour captured when the component is inserted or explicitly
    // regenerated. This preserves the Assembly's last calculated appearance.
    std::string body_color{"#B9C2CC"};
    zima::kernel::Appearance appearance;
    std::optional<zima::kernel::Appearance> appearance_override;
    // Source Part face appearance captured by explicit insertion/regeneration.
    std::map<std::string, std::string> face_colors;
    // Empty means that the occurrence uses the normal silver body colour.
    // A value is an Assembly-owned presentation override for this occurrence.
    std::optional<std::string> body_color_override;
    // A Mirror is an occurrence owned by this Assembly. Its source is another
    // immediate occurrence; the reflected snapshot has no editable history.
    std::optional<zima::document::DerivedCopyParameters> derived_copy;
    zima::document::Placement copy_placement;
    std::set<std::string> value_locks;
    // Material/mass snapshots updated only by explicit insertion/regeneration.
    std::optional<double> density_kg_mm3;
    std::optional<double> nested_mass_kg;
    double mass_volume_mm3{};
    bool source_missing{};
    // Runtime display metadata, hydrated from the native source document.
    std::string source_name;
    bool bom_ignore_variant{};
    // Disposable appearance publication stamp, never serialized. Geometry
    // identity is checked independently when a source is replaced/reopened.
    std::optional<std::uint64_t> source_appearance_generation;
    // An acknowledged unresolved definition keeps its last valid frame.
    bool placement_valid{true};
    std::vector<ComponentPosition> positions;
    std::string active_position_id;
    // Exact, part-local native gear datums hydrated with this source generation.
    // The mate stores only the two persistent face references.
    std::shared_ptr<const GearSource> gear_source;
};

inline bool is_skeleton(const PartOccurrence& value) {
    return value.source_kind == ComponentSourceKind::Part && !value.derived_copy && is_skeleton_file(value.source_path);
}
inline bool is_skeleton(const OccurrenceSnapshot& value) {
    return value.source_kind == ComponentSourceKind::Part && value.derived_source_id.empty() && is_skeleton_file(std::filesystem::u8path(value.name));
}

// Only explicit body operations may call this. Ordinary Assemblies retain
// shared child snapshots and viewer data, not a duplicate compound B-Rep.
[[nodiscard]] kernel::BodyResult calculate_component_body(
    const PartOccurrence& occurrence, const kernel::GeometryKernel& kernel);

// Assembly-owned subtractive feature. `definition` is deliberately the same
// object edited by the Part feature dialog; only ownership and targets differ.
[[nodiscard]] inline bool is_reference_curve_feature(const document::HistoryContainer& value) {
    return value.feature_kind==document::FeatureKind::Feature&&
        ((value.feature.type==document::FeatureType::Projection&&value.feature.projection.output==document::ProjectionOutput::Curves)||
         (value.feature.type==document::FeatureType::Wrapping&&value.feature.wrapping.output==document::WrappingOutput::Curves));
}
struct AssemblyCut {
    zima::document::HistoryContainer definition;
    std::vector<std::string> target_occurrence_ids;
    // Component boundary immediately before this cut, consumed by Properties
    // rollback without OCCT. Native sources own unmodified occurrence geometry;
    // persistence stores its boundary membership and hydration restores sharing.
    // Assembly-owned material retains its independent historical input packet.
    // Share immutable inputs through document/Undo copies, just as occurrences
    // do. A later source or cut calculation publishes a replacement snapshot.
    std::map<std::string, zima::kernel::BodySnapshot> input_component_bodies;
    // Calculated cutter wire in this Assembly's frame, before component
    // subtraction. Presentation only: never component reference topology.
    std::vector<zima::kernel::ViewerEdge> preview_wire;
    // Assembly-owned exact reference curves. Native persistence owns this
    // calculated result independently of all read-only component snapshots.
    zima::kernel::BodySnapshot reference_result;
    bool project_to_parts{};
    // Exact evaluated tool for the current transaction. Native Part history
    // owns a frozen copy in its own coordinates after explicit projection.
    std::optional<kernel::BodySnapshot> calculated_tool;
    bool operator==(const AssemblyCut& other) const {
        return definition == other.definition &&
            target_occurrence_ids == other.target_occurrence_ids && project_to_parts == other.project_to_parts;
    }
};

enum class ComponentDependencyKind {
    PlacementReference,
    ExternalSketchReference,
    DerivedCopyReference,
};

struct ComponentDependency {
    std::string dependency_id;
    std::string dependent_occurrence_id;
    std::string prerequisite_occurrence_id;
    ComponentDependencyKind kind{ComponentDependencyKind::PlacementReference};
    bool operator==(const ComponentDependency&) const = default;
};

struct ResolvedPlane {
    zima::kernel::Vec3 point;
    zima::kernel::Vec3 normal;
};

struct PlaneResolution {
    MateStatus status{MateStatus::MissingReference};
    ResolvedPlane plane;
};

struct ResolvedAxis {
    zima::kernel::Vec3 point;
    zima::kernel::Vec3 direction;
};

struct AxisResolution {
    MateStatus status{MateStatus::MissingReference};
    ResolvedAxis axis;
};

struct PointResolution {
    MateStatus status{MateStatus::MissingReference};
    zima::kernel::Vec3 point;
};

struct SphereResolution {
    MateStatus status{MateStatus::MissingReference};
    zima::kernel::Vec3 center;
    double radius{};
};

struct CylinderResolution {
    MateStatus status{MateStatus::MissingReference};
    ResolvedAxis axis;
    double radius{};
};

class AssemblyDocument {
    struct SceneCache;
    static std::shared_ptr<SceneCache> make_scene_cache();
    // Runtime-only and shared by immutable document snapshots. Every entry
    // validates its complete occurrence inputs; no authored state lives here.
    std::shared_ptr<SceneCache> scene_cache_{make_scene_cache()};
public:
    enum class HistoryKind { Component, Sketch, Cut, Construction, Weld };
    struct HistoryEntry {
        HistoryKind kind{};
        std::string id;
        bool operator==(const HistoryEntry&) const = default;
    };
    std::vector<HistoryEntry> history_order;
    std::size_t history_cursor{std::numeric_limits<std::size_t>::max()};
    [[nodiscard]] std::vector<HistoryEntry> complete_history_order() const;
    [[nodiscard]] std::size_t effective_history_cursor() const;
    [[nodiscard]] bool history_visible(const std::string&) const;
    void synchronize_history();
    void validate_history() const;
    void insert_history_entry(HistoryKind, const std::string&);
    void insert_history_entry(document::PartHistoryKind, const std::string&);
    // A transient authoring view, using retained cut inputs. Full calculated
    // source data and ownership remain in this document.
    [[nodiscard]] AssemblyDocument history_view_document(
        std::optional<std::size_t> cursor = {}) const;
    zima::document::DimensionIdentifiers dimension_identifiers;
    [[nodiscard]] std::vector<zima::document::DimensionParameter> dimension_parameters() const;
    void synchronize_dimension_identifiers();
    std::string document_id;
    std::string name{"Nová sestava"};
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
        {"mesh_deflection", "0.1"}, {"decimal_places", "3"}};
    zima::document::FamilyDocument family;
    std::vector<zima::document::FeatureGroup> feature_groups;
    std::vector<zima::document::CfdStudy> cfd_studies;
    std::string family_table{"{\"bindings\":{},\"columns\":[],\"instances\":[]}"};
    std::string named_views{"[]"};
    zima::document::SketchViewStates sketch_views;
    std::vector<zima::document::SectionDefinition> sections;
    std::vector<zima::document::RenderScene> renders;
    std::vector<zima::kernel::SavedMeasurement> measurements;
    std::vector<zima::document::ToleranceStudy> tolerance_studies;
    std::vector<ExplodedView> exploded_views;
    zima::document::ManufacturingTolerance manufacturing_tolerance;
    std::vector<zima::symbols::Placement> symbol_annotations;
    std::vector<zima::kernel::DimensionLayoutEntry> dimension_layouts;
    std::vector<PartOccurrence> components;
    std::vector<zima::sketcher::Sketch> sketches;
    // Placement owners of standalone Sketches. Cut profiles belong to cuts.
    std::vector<zima::document::HistoryContainer> sketch_containers;
    std::vector<AssemblyCut> cuts;
    std::vector<Weld> welds;
    std::vector<FrameDefinition> frames;
    std::vector<ComponentSet> component_sets;
    // Local occurrence identities only. Dissolved copies have no placement constraint.
    std::map<std::string,std::string> frame_copy_origins;
    // Authored rows for copies that follow whole frames. Ordinary sources
    // and downstream consumers continue to use resolved occurrence IDs.
    std::map<std::string,std::vector<std::string>> frame_copy_sources;
    std::vector<zima::document::ConstructionObject> constructions;
    std::vector<ComponentDependency> dependencies;
    std::vector<PlanarMechanismDefinition> mechanisms;
    std::vector<FemStudy> fem_studies;
    document::TrussStudies sketch_trusses;
    // Structural checks retain unresolved native references for later repair.
    void validate_mechanisms() const;
    [[nodiscard]] const ComponentPlacementReference* find_placement_reference(
        const PlacementReferenceBinding&) const;

    [[nodiscard]] static AssemblyDocument create_default();
    [[nodiscard]] zima::document::HistoryContainer* find_sketch_container(const std::string&);
    [[nodiscard]] const zima::document::HistoryContainer* find_sketch_container(const std::string&) const;
    void insert_sketch(zima::sketcher::Sketch,
        std::optional<zima::document::HistoryContainer> = {});
    void validate_sketch_containers() const;

    [[nodiscard]] static PartOccurrence create_part_occurrence(
        std::string name,
        std::string source_document_id,
        std::filesystem::path source_path,
        zima::kernel::BodySnapshot calculated_source);
    // Keep source-local child packets and occurrence transforms until a scene
    // consumer actually requests a flat packet. Definition/physical-data reads,
    // hidden occurrences and selected-reference resolution need no such copy.
    [[nodiscard]] static PartOccurrence create_assembly_occurrence(
        std::string name,
        std::string source_document_id,
        std::filesystem::path source_path,
        const AssemblyDocument& calculated_document,
        std::string source_fingerprint = {}, bool defer_scene = true);
    [[nodiscard]] const PartOccurrence* find_occurrence(
        const std::string& occurrence_id) const;
    [[nodiscard]] PartOccurrence* find_occurrence(const std::string& occurrence_id);
    [[nodiscard]] AssemblyCut* find_cut(const std::string& container_id);
    [[nodiscard]] const AssemblyCut* find_cut(const std::string& container_id) const;
    [[nodiscard]] static zima::document::ConstructionObject create_construction(
        zima::document::ConstructionKind kind);
    [[nodiscard]] zima::document::ConstructionObject* find_construction(
        const std::string& id);
    [[nodiscard]] const zima::document::ConstructionObject* find_construction(
        const std::string& id) const;
    [[nodiscard]] zima::kernel::ViewerMesh construction_viewer_mesh(
        const std::string& editing_object_id = {}) const;
    // Assembly-owned features consume the ordinary Part feature implementation.
    // This transient carrier contains editing data, not calculated component bodies.
    [[nodiscard]] zima::document::PartDocument feature_document() const;
    [[nodiscard]] zima::kernel::ViewerMesh origin_viewer_mesh() const;
    // Same as above, but scaling the origin axis/plane display size to the
    // supplied scene bounding-box diagonal (matches PartDocument's overload
    // and Python's max(reference_scene_size * 0.12, 4.0) sizing).
    [[nodiscard]] zima::kernel::ViewerMesh origin_viewer_mesh(
        double reference_scene_size) const;
    void resolve_constructions();
    [[nodiscard]] zima::kernel::ViewerReferenceGeometry render_placement_geometry() const;
    void resolve_render_objects();
    [[nodiscard]] zima::kernel::ViewerMesh build_scene() const;
    // Transient Drawing packet: analytic surfaces share the displayed frame.
    // Ordinary scene references retain their persisted leaf-frame contract.
    [[nodiscard]] zima::kernel::ViewerMesh build_drawing_scene() const;
    [[nodiscard]] std::vector<OccurrenceSnapshot> occurrence_snapshot() const;
    [[nodiscard]] zima::kernel::ViewerMesh build_scene_with_part_override(
        const std::string& occurrence_id,
        zima::kernel::BodySnapshot calculated_source) const;
    // A resolver supplies current open-document data without reading stale files.
    using SourceResolver = std::function<bool(PartOccurrence&)>;
    // Optional ownership transfer of closed Parts already read by hydration.
    // The consumer may reuse them while their file stamp remains valid.
    struct LoadedPartSource {
        std::filesystem::path path;
        std::filesystem::file_time_type modified;
        zima::document::PartDocument document;
        std::vector<zima::kernel::BodyResult> boundaries;
        zima::document::NativeCalculatedCachePtr native_cache;
        zima::kernel::BodySnapshot geometry;
    };
    using LoadedPartSink = std::function<void(LoadedPartSource)>;
    struct LoadedAssemblySource;
    using LoadedAssemblySink = std::function<void(LoadedAssemblySource)>;
    [[nodiscard]] static AssemblyDocument load(const std::filesystem::path& path,
        const SourceResolver& resolver = {}, bool resolve_sources = true,
        const LoadedPartSink& retain_part = {}, const LoadedAssemblySink& retain_assembly = {});
    void hydrate_sources(const std::filesystem::path& path, const SourceResolver& resolver = {},
        const LoadedPartSink& retain_part = {}, const LoadedAssemblySink& retain_assembly = {});
    [[nodiscard]] bool owns_component_result(const std::string& occurrence_id) const;
    std::filesystem::path native_source_path; // Runtime context for relative family dependencies.
    [[nodiscard]] nlohmann::json serialized(const zima::document::DocumentCopyIdentity& copy = {}) const;
    [[nodiscard]] static AssemblyDocument from_serialized(const nlohmann::json&);
    void save(const std::filesystem::path& path,
        const zima::document::DocumentCopyIdentity& copy = {},
        const std::filesystem::path& reference_file = {}) const;
    [[nodiscard]] static ComponentDependency create_dependency(
        std::string dependent_occurrence_id,
        std::string prerequisite_occurrence_id,
        ComponentDependencyKind kind);
    void add_dependency(ComponentDependency dependency);
    [[nodiscard]] static double project_linear_drag_value(
        const zima::kernel::Vec3& axis_point,
        const zima::kernel::Vec3& axis_direction,
        const zima::kernel::Vec3& ray_origin,
        const zima::kernel::Vec3& ray_direction);
    [[nodiscard]] static double project_angular_drag_value(
        const zima::kernel::Vec3& center,
        const zima::kernel::Vec3& reference_direction,
        const zima::kernel::Vec3& plane_normal,
        const zima::kernel::Vec3& ray_origin,
        const zima::kernel::Vec3& ray_direction);
    [[nodiscard]] zima::kernel::Vec3 placement_reference_angle_axis(
        const ComponentPlacementReference& reference) const;
    [[nodiscard]] std::optional<double> measure_placement_reference(
        const ComponentPlacementReference& reference) const;
    [[nodiscard]] PlaneResolution resolve_plane(
        const MateReference& reference) const;
    [[nodiscard]] AxisResolution resolve_axis(
        const MateReference& reference) const;
    // Rigid rotation around an authored coaxial reference. Returns no pose when
    // another constraint or coordinate lock prevents the requested rotation.
    [[nodiscard]] std::optional<ComponentPlacement> component_axis_rotation(
        const std::string& occurrence_id,std::size_t reference_index,double degrees) const;
    [[nodiscard]] PointResolution resolve_point(
        const MateReference& reference) const;
    [[nodiscard]] SphereResolution resolve_sphere(
        const MateReference& reference) const;
    [[nodiscard]] CylinderResolution resolve_cylinder(
        const MateReference& reference) const;
    // Solves PartOccurrence::placement_references for every non-grounded
    // component -- the embedded per-component reference-row model (see
    // ComponentPlacementReference).
    void calculate_placement_references();
    void calculate_derived_copies(const zima::kernel::GeometryKernel& kernel);
    [[nodiscard]] const PartOccurrence* derived_source(const std::string& occurrence_id) const;
    [[nodiscard]] ComponentConstraintState component_constraint_state(
        const std::string& occurrence_id) const;
    // Project an origin drag into the translation-only nullspace of the same
    // equations used by the placement solver (in the owning Assembly frame).
    [[nodiscard]] zima::kernel::Vec3 component_drag_translation(
        const std::string& occurrence_id, const zima::kernel::Vec3& delta) const;
    [[nodiscard]] int remaining_degrees_of_freedom(
        const std::string& occurrence_id) const;
    [[nodiscard]] std::unordered_set<std::string>
        effectively_suppressed_occurrences() const;
};

struct AssemblyDocument::LoadedAssemblySource {
    std::filesystem::path path;
    std::filesystem::file_time_type modified;
    AssemblyDocument document;
};

class DependencyGraph {
public:
    [[nodiscard]] bool would_create_cycle(
        const std::string& owner_document_id,
        const std::string& dependency_document_id) const;
    void add_dependency(
        const std::string& owner_document_id,
        const std::string& dependency_document_id);

private:
    std::unordered_map<std::string, std::unordered_set<std::string>> edges_;
    [[nodiscard]] bool reaches(
        const std::string& start,
        const std::string& target,
        std::unordered_set<std::string>& visited) const;
};

}  // namespace zima::assembly
