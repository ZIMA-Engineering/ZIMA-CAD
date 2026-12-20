#pragma once

#include <zima/kernel/dimension_layout.hpp>
#include <zima/sketcher/template_image.hpp>
#include <zima/sketcher/symbol_instance.hpp>
#include <zima/sketcher/embedded_font.hpp>
#include <zima/sketcher/curve_intersection_binding.hpp>

#include <nlohmann/json_fwd.hpp>
#include <filesystem>
#include <map>
#include <array>
#include <optional>
#include <string>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

namespace zima::sketcher {

// A valid relation already implied by the existing constraints. Interactive
// inference may omit it; explicit constraint commands still report it.
class RedundantConstraint : public std::invalid_argument {
public:
    using std::invalid_argument::invalid_argument;
};

enum class SketchPlane { XY, XZ, YZ };
// Converts a signed displacement along the Sketch frame normal into the
// persisted plane-offset convention. XZ uses +Y for increasing offset while
// its right-handed frame normal points toward -Y.
[[nodiscard]] double plane_offset_delta_for_normal_displacement(
    SketchPlane plane, double normal_displacement) noexcept;
enum class ConstraintKind {
    Horizontal, Vertical, Coincident, PointReference,
    Parallel, Perpendicular, EqualLength,
    EqualRadius, PointOnCircle, PointOnLine, MidpointOnLine, Symmetric,
    Midpoint, Concentric, Tangent
};
// Single presentation symbol shared by the Sketch view and every constraint
// list. An empty symbol means that the relation is represented by merged
// topology rather than by a separate in-view marker.
[[nodiscard]] std::string constraint_marker_label(ConstraintKind kind);
enum class DimensionKind {
    Distance, DistanceX, DistanceY, DistancePointLine, DistanceSymmetric,
    DistanceLine,
    Radius, Diameter, Angle, AngleThreePoint,
    AngleBetween,
    // Symmetric line-pair dimensions treat a sketch axis / construction line
    // as a mirror. With one real reference line the value is doubled, as if
    // a mirrored counterpart line existed on the other side of the axis;
    // with two real reference lines the value is their individual
    // angle/distance from the axis summed together. Both kinds drive their
    // owned line(s) independently toward half of the persisted value.
    AngleSymmetric, DistanceLineSymmetric,
    EllipseMajorRadius, EllipseMinorRadius, EllipseRotation
};
[[nodiscard]] DimensionKind classify_linear_dimension(
    const std::array<double, 2>& first,
    const std::array<double, 2>& second,
    const std::array<double, 2>& cursor);
enum class TextHorizontalAlignment { Left, Center, Right };
enum class TextVerticalAlignment { Bottom, Middle, Top };
enum class SketchTextColor { Green, White, Yellow, Red };
enum class ExternalReferenceKind { Edge, Point, Axis, Face, EdgeStart, EdgeEnd, AxisPoint, EdgeMidpoint };

constexpr bool is_external_point_kind(ExternalReferenceKind kind) {
    return kind == ExternalReferenceKind::Point || kind == ExternalReferenceKind::EdgeStart ||
        kind == ExternalReferenceKind::EdgeEnd || kind == ExternalReferenceKind::AxisPoint ||
        kind == ExternalReferenceKind::EdgeMidpoint;
}
constexpr bool is_external_endpoint_kind(ExternalReferenceKind kind) {
    return kind == ExternalReferenceKind::EdgeStart || kind == ExternalReferenceKind::EdgeEnd;
}
constexpr bool is_external_edge_point_kind(ExternalReferenceKind kind) {
    return is_external_endpoint_kind(kind)||kind==ExternalReferenceKind::EdgeMidpoint;
}
enum class SolveStatus { Solved, UnderConstrained, Conflicting, Invalid };
enum class GeometryRole { Profile, Construction, Centerline };

struct SketchPoint {
    std::string id;
    double x{};
    double y{};
    bool fixed{};
    bool construction{};
    bool centerline{};
    bool visible_in_3d{true};
    bool operator==(const SketchPoint&) const = default;
};

struct SketchSegment {
    std::string id;
    std::string first_point_id;
    std::string second_point_id;
    bool construction{};
    // A finite construction curve; its supporting line can still define an axis.
    // `construction && !centerline` is finite auxiliary geometry.
    bool centerline{};
    bool visible_in_3d{true};
    bool operator==(const SketchSegment&) const = default;
};

struct SketchCircle {
    std::string id;
    std::string center_point_id;
    double radius{};
    bool construction{};
    bool centerline{};
    bool visible_in_3d{true};
    bool operator==(const SketchCircle&) const = default;
};

struct SketchArc {
    std::string id;
    std::string center_point_id;
    std::string start_point_id;
    std::string end_point_id;
    double radius{};
    double start_angle{};
    double end_angle{};
    bool construction{};
    bool centerline{};
    bool visible_in_3d{true};
    bool operator==(const SketchArc&) const = default;
};

struct SketchEllipse {
    std::string id;
    std::string center_point_id;
    std::string major_point_id;
    std::string minor_point_id;
    double major_radius{};
    double minor_radius{};
    double rotation{};
    bool construction{};
    bool reversed{};
    bool centerline{};
    bool visible_in_3d{true};
    bool operator==(const SketchEllipse&) const = default;
};

struct SketchEllipticalArc {
    std::string id;
    std::string center_point_id;
    std::string major_point_id;
    std::string minor_point_id;
    std::string start_point_id;
    std::string end_point_id;
    double major_radius{};
    double minor_radius{};
    double rotation{};
    double start_parameter{};
    double end_parameter{};
    bool construction{};
    bool reversed{};
    bool centerline{};
    bool visible_in_3d{true};
    bool operator==(const SketchEllipticalArc&) const = default;
};

struct CurveEquation {
    std::string x, y, start, end, parameters;
    bool operator==(const CurveEquation&) const = default;
};

struct SketchBSpline {
    std::string id;
    std::vector<std::string> control_point_ids;
    unsigned degree{3};
    // False: points are B-spline control vertices. True: the sampled curve
    // interpolates every persisted point in order.
    bool interpolating{};
    bool closed{};
    bool construction{};
    std::vector<double> knots;
    std::vector<double> weights;
    bool centerline{};
    bool visible_in_3d{true};
    std::optional<CurveEquation> equation;
    // Outgoing cubic Bezier handle relative to the interpolation point.
    // The incoming handle is its negative. Absent entries use Catmull-Rom.
    std::map<std::string,std::array<double,2>> handles;
    bool operator==(const SketchBSpline&) const = default;
};

// Supporting geometry survives trimming; visible pieces retain their own IDs.
struct SketchCurveSupport {
    std::string id;
    kernel::BSplineGeometry geometry;
    bool operator==(const SketchCurveSupport&) const = default;
};
struct SketchTrimAnchor {
    std::string curve_id;
    double parameter{};
    bool operator==(const SketchTrimAnchor&) const = default;
};
struct SketchCurveTrim {
    std::string id;
    std::string support_id;
    double start{}, end{1.0};
    std::optional<SketchTrimAnchor> start_anchor, end_anchor;
    bool broken{};
    bool operator==(const SketchCurveTrim&) const = default;
};
struct SketchOffset {
    std::string id;
    std::string source_id;
    double distance{1.0};
    bool flipped{};
    double tolerance{1.0e-5};
    double start{}, end{1.0};
    bool broken{};
    std::optional<SketchTrimAnchor> start_anchor, end_anchor;
    std::string operation_id; // All retained pieces share the same offset parameters.
    bool operator==(const SketchOffset&) const = default;
};

enum class ExternalProfileKind { SourceCurve, Circle, Arc };
struct SketchExternalProfile {
    ExternalProfileKind kind{ExternalProfileKind::SourceCurve};
    bool source_reversed{};
    // The circle's canonical seam survives trimming and later rigid corrections.
    double parameter_origin{};
    bool operator==(const SketchExternalProfile&) const = default;
};

struct SketchImportBlock {
    std::string id;
    std::string name;
    std::string source_path;
    std::vector<std::string> geometry_ids;
    std::vector<std::string> point_ids;
    double translation_x{};
    double translation_y{};
    double rotation{};
    std::optional<SketchExternalProfile> external_profile;
    bool operator==(const SketchImportBlock&) const = default;
};

[[nodiscard]] inline std::optional<std::string> text_id_from_viewer_key(const std::string& key) {
    if(!key.starts_with("text:"))return {};
    auto id=key.substr(5);
    for(const auto* suffix:{":green",":white",":yellow",":red"})if(id.ends_with(suffix)) {
        id.resize(id.size()-std::char_traits<char>::length(suffix));break;
    }
    return id.empty()?std::nullopt:std::optional<std::string>{id};
}

struct SketchText {
    std::string id;
    std::string value{"TEXT"};
    double anchor_x{};
    double anchor_y{};
    double height{10.0};
    TextHorizontalAlignment horizontal{TextHorizontalAlignment::Left};
    TextVerticalAlignment vertical{TextVerticalAlignment::Bottom};
    double angle_degrees{};
    bool flipped{};
    SketchTextColor color{SketchTextColor::Green};
    std::string font{"osifont"};
    EmbeddedFont embedded_font;
    bool font_y_up{};
    std::vector<std::vector<std::array<double, 2>>> contours;
    std::string anchor_point_id; // Optional constrained anchor in a template Sketch.
    bool modeling_geometry{true}; // Annotation text never enters solid profiles.
    bool drawing_keep_readable{}; // Symbol text only: paper-space half-turn around its center.
    bool operator==(const SketchText&) const = default;
};

// The source fields below retain the original face ancestry. This binding
// retains the exact offered fragment and one native intersection branch.
struct SketchIntersectionBinding {
    std::string face_owner_id;
    std::string face_semantic_key;
    std::string branch_key;
    bool operator==(const SketchIntersectionBinding&) const = default;
};

struct SketchExternalReference {
    std::string id;
    ExternalReferenceKind kind{ExternalReferenceKind::Edge};
    bool body_edge{}; // External Geometry follows the calculated body edge, not its untrimmed source.
    std::string source_document_id;
    std::string source_owner_id;
    std::string source_semantic_key;
    std::string source_instance_path;
    std::string context_assembly_document_id;
    std::string context_instance_path;
    std::vector<std::array<double, 2>> cached_points;
    std::vector<std::vector<std::array<double, 2>>> cached_paths;
    bool infinite{};
    bool broken{};
    std::optional<zima::kernel::BSplineGeometry> exact_spline; // Sketch coordinates, z=0.
    std::optional<SketchIntersectionBinding> intersection;
    std::optional<SketchCurveIntersectionBinding> curve_intersection;
    bool operator==(const SketchExternalReference&) const = default;
};

inline bool is_intersection_reference(const SketchExternalReference& reference) {
    return reference.intersection.has_value()||reference.curve_intersection.has_value();
}

// A unique circular reference (circle or arc) in Sketch coordinates: center X/Y, radius.
[[nodiscard]] std::optional<std::array<double, 3>> external_reference_circle(
    const SketchExternalReference& reference);

// A straight persisted reference: origin and direction, never a curved-edge chord.
[[nodiscard]] std::optional<std::pair<std::array<double, 2>, std::array<double, 2>>>
external_reference_line(const SketchExternalReference& reference);
// Derive a source end or the midpoint of a finite straight source edge.
[[nodiscard]] std::optional<std::array<double,2>> external_edge_point_position(
    const SketchExternalReference& source, ExternalReferenceKind point_kind);

struct SketchConstraint {
    std::string id;
    ConstraintKind kind{ConstraintKind::Coincident};
    std::string first_point_id;
    std::string second_point_id;
    bool suppressed{};
    std::string geometry_id;
    std::string second_geometry_id;
    bool tangent_internal{};
    bool operator==(const SketchConstraint&) const = default;
};

struct SketchDimension {
    std::string id;
    DimensionKind kind{DimensionKind::Distance};
    std::string first_point_id;
    std::string second_point_id;
    double value{};
    bool driving{true};
    bool suppressed{};
    std::optional<double> lower_limit;
    std::optional<double> upper_limit;
    // Form and references are independent. A projected X/Y point-pair
    // dimension owns first_point_id + second_point_id and leaves geometry_id
    // empty. A direct coordinate dimension owns first_point_id + the selected
    // sketch_axis:x/y in geometry_id and leaves second_point_id empty.
    std::string geometry_id;
    // Second persisted line owner for line-to-line distance and angle.
    // Built-in sketch axes use the stable IDs sketch_axis:x / sketch_axis:y.
    std::string second_geometry_id;
    // Optional third persisted line owner. Only AngleSymmetric and
    // DistanceLineSymmetric use it, for the two-real-line form of a
    // symmetric line-pair dimension (geometry_id is the mirror axis,
    // second_geometry_id the first real line, third_geometry_id the
    // optional second real line).
    std::string third_geometry_id;
    std::optional<std::array<double, 2>> placement;
    // -1 while interactively choosing a sector, 0 for the directed/base
    // angle sectors, 1 for their supplementary sectors.
    int angle_sector{-1};
    // Solver storage may put a fixed Sketch axis first even when the user
    // selected it second. Presentation preserves the user's input order.
    bool angle_presentation_reversed{};
    // Presentation metadata belongs to the persisted ZIMA dimension, not to
    // a transient viewer label. Tolerance mode is: empty, symmetric,
    // single_deviation, deviations, or basic (theoretically exact, no deviations).
    std::string prefix;
    std::string suffix;
    std::string display_text_override;
    std::string tolerance_mode;
    std::string symmetric_tolerance;
    std::string single_tolerance;
    std::string upper_tolerance;
    std::string lower_tolerance;
    std::string value_unit;
    bool keep_trailing_zeros{};
    int annotation_decimals{3};
    // Locked is an editing policy, independent of solver ownership. Both
    // locked and unlocked driving dimensions constrain geometry. Locking
    // protects direct geometry dragging; intentional numeric Properties edits
    // remain available.
    bool locked{};
    // Unsigned point-to-line and line-to-line distances persist their
    // magnitude in value and their selected normal branch independently.
    // This keeps the displayed value positive while allowing a negative user
    // entry to mean "move to the opposite side".
    int solution_side{1};
    bool operator==(const SketchDimension&) const = default;
};

// Numeric entry policy shared by the Properties dialog and command edits.
// Origin/axis coordinates display and accept signed Feature-Origin coordinates.
// XY uses X/Y, XZ uses X/Z (native 2D Y is -Z), and YZ uses Y/Z.
// Other distances display magnitudes; negative input reverses the current side.
[[nodiscard]] bool is_coordinate_dimension(const SketchDimension&) noexcept;
[[nodiscard]] double dimension_coordinate_sign(const SketchDimension&, SketchPlane) noexcept;
[[nodiscard]] const char* dimension_coordinate_axis(const SketchDimension&, SketchPlane) noexcept;
[[nodiscard]] double dimension_display_value(const SketchDimension&, SketchPlane) noexcept;
[[nodiscard]] double dimension_value_from_input(const SketchDimension&, double, SketchPlane) noexcept;
void set_dimension_input_value(SketchDimension&, double, SketchPlane) noexcept;
void validate_dimension_property_value(const SketchDimension&);

struct SolveResult {
    SolveStatus status{SolveStatus::Invalid};
    std::size_t remaining_degrees_of_freedom{};
    double maximum_residual{};
};

struct RegularPolygonResult {
    std::string support_circle_id;
    std::vector<std::string> segment_ids;
    std::vector<std::string> vertex_ids;
};

struct MirroredGeometryResult {
    std::vector<std::string> geometry_ids;
    std::vector<std::string> point_ids;
};

struct CornerFilletResult {
    std::string arc_id;
    std::string first_tangent_point_id;
    std::string second_tangent_point_id;
};

// A non-destructive corner treatment. Sources retain their shared native vertex
// or explicitly anchored trim junction; viewer/body evaluation derives tangent
// trims and the child arc without merging or moving the authored endpoints.
struct SketchCornerRadius {
    std::string id;
    std::string vertex_id;
    std::string first_segment_id;
    std::string second_segment_id;
    double radius{};
    bool suppressed{};
    bool dimension_visible{};
    std::optional<std::array<double, 2>> dimension_placement;
    std::string equal_radius_group;
    bool operator==(const SketchCornerRadius&) const = default;
};

struct SketchRepeatRegion {
    std::string id;
    double x{}, y{}, width{180.0}, height{10.0};
    std::string direction{"up"};
    double step{10.0};
    std::set<std::string> value_locks;
    bool operator==(const SketchRepeatRegion&) const = default;
};

// Authoring metadata for .frmz/.tblz documents. The ordinary Sketch owns
// editable geometry and constraints; repeat regions are non-printing helpers.
struct SketchTemplateData {
    std::string kind;
    std::map<std::string, std::map<std::string, std::string>> sections;
    std::map<std::string, std::string> pens;
    std::map<std::string, std::string> field_ids;
    std::vector<SketchRepeatRegion> repeat_regions;
    std::vector<TemplateImage> images;
    bool operator==(const SketchTemplateData&) const = default;
};

class Sketch {
public:
    Sketch();
    Sketch(const Sketch&);
    Sketch(Sketch&&) noexcept;
    Sketch& operator=(const Sketch&);
    Sketch& operator=(Sketch&&) noexcept;
    ~Sketch();
    std::string id;
    // The single history container that owns this Sketch. The same owner is
    // retained when the container is transformed in-place into Extrusion or
    // Revolution.
    std::string owner_container_id;
    std::optional<SketchTemplateData> drawing_template;
    // Embedded images remain single authored objects. SVG images explicitly
    // marked as modeling geometry supply exact filled profiles to solid operations.
    std::vector<TemplateImage> reference_images;
    std::string name{"Skica"};
    bool suppressed{};
    SketchPlane plane{SketchPlane::XY};
    bool plane_auto{true}; // Placement FRONT (plane normal or tangent) selects the work plane until overridden.
    double plane_offset{};
    // Persisted: when non-empty, this Sketch's frame is not one of the
    // three fixed `plane`/`plane_offset` planes above -- it instead follows
    // an arbitrary Plane construction container (identified by that
    // container's entity id), inheriting that container's own resolved
    // origin/orientation plus its own "work plane offset", exactly like any
    // other reference to a Plane container (see
    // PartDocument::resolve_constructions()/resolve_sketch_placements()).
    // `plane`/`plane_offset` above are ignored while this is set, but are
    // kept as-is so the Sketch can fall back to them if the reference is
    // ever cleared.
    std::string plane_reference_owner_id{};
    // The resolved frame actually used by world_point()/local_point()/
    // intersect_ray() and by every Feature built from this Sketch (see
    // extrusion_request()/revolution_request() in part_document.cpp).
    // Recomputed from `plane`/`plane_offset` by refresh_default_frame()
    // whenever `plane_reference_owner_id` is empty; overwritten by
    // PartDocument::resolve_constructions() from the referenced Plane
    // container's own resolved placement otherwise. Never edited directly
    // by callers -- always derived, and persisted only so a just-loaded
    // document already has a valid frame before the first resolve pass.
    zima::kernel::Vec3 resolved_origin{};
    zima::kernel::Vec3 resolved_x_axis{1.0, 0.0, 0.0};
    zima::kernel::Vec3 resolved_y_axis{0.0, 1.0, 0.0};
    zima::kernel::Vec3 resolved_normal{0.0, 0.0, 1.0};
    std::vector<SketchPoint> points;
    std::vector<SketchSegment> segments;
    std::vector<SketchCircle> circles;
    std::vector<SketchArc> arcs;
    std::vector<SketchEllipse> ellipses;
    std::vector<SketchEllipticalArc> elliptical_arcs;
    std::vector<SketchBSpline> bsplines;
    std::vector<SketchImportBlock> import_blocks;
    std::vector<SketchCurveSupport> curve_supports;
    std::vector<SketchCurveTrim> curve_trims;
    std::vector<SketchOffset> offsets;
    [[nodiscard]] kernel::BSplineGeometry supporting_curve(const std::string& geometry_id) const;
    [[nodiscard]] const SketchOffset* find_offset(const std::string& geometry_id) const;
    [[nodiscard]] std::string add_offset(const std::string& source_id, double distance, bool flipped);
    void update_offset(const std::string& geometry_id, double distance, bool flipped);
    void free_offset(const std::string& geometry_id);
    void refresh_curve_dependencies();
    [[nodiscard]] std::optional<kernel::BSplineGeometry> external_profile_curve(
        const SketchImportBlock& block) const;
    void validate_curve_dependencies() const;
    [[nodiscard]] std::vector<std::string> retain_curve_intervals(
        const std::string& geometry_id, const std::vector<std::array<double,2>>& intervals);

    std::vector<SketchText> texts;
    std::vector<SymbolInstance> symbols;
    std::vector<SketchExternalReference> external_references;
    std::vector<SketchConstraint> constraints;
    std::vector<SketchDimension> dimensions;
    std::vector<kernel::DimensionLayoutEntry> dimension_layouts;
    std::vector<SketchCornerRadius> corner_radii;

    [[nodiscard]] static Sketch create_default();
    [[nodiscard]] static SketchPoint create_point(double x, double y);
    [[nodiscard]] static SketchSegment create_segment(
        std::string first_point_id, std::string second_point_id,
        bool construction = false);
    [[nodiscard]] SketchPoint* find_point(const std::string& point_id);
    [[nodiscard]] const SketchPoint* find_point(const std::string& point_id) const;
    void validate() const;
    [[nodiscard]] SolveResult solve(std::size_t maximum_iterations = 100);
    [[nodiscard]] bool set_dimension_value(
        const std::string& dimension_id, double value);
    [[nodiscard]] bool set_dimension_placement(
        const std::string& dimension_id, double x, double y);
    void set_point_fixed(const std::string& point_id, bool fixed);
    bool geometry_is_centerline(const std::string&) const;
    std::optional<GeometryRole> geometry_role(const std::string&) const;
    void set_geometry_role(const std::vector<std::string>&, GeometryRole);
    bool geometry_visible_in_3d(const std::string&) const;
    void set_geometry_centerline(const std::string&, bool);
    void set_geometry_visible_in_3d(const std::string&, bool);
    void filter_hidden_3d_geometry(zima::kernel::ViewerMesh&, bool construction_only=false) const;
    void set_geometry_construction(
        const std::string& geometry_id, bool construction);
    void set_segment_centerline(const std::string& segment_id, bool centerline);
    [[nodiscard]] bool move_point(
        const std::string& point_id, double x, double y);
    // Outline gesture in the Sketch frame. Segments retain their length;
    // circles change radius. Rejected and unchanged gestures are atomic.
    [[nodiscard]] bool drag_contour(const std::string& geometry_id,
        const std::array<double, 2>& press, const std::array<double, 2>& target);
    [[nodiscard]] bool translate_selection(
        const std::vector<std::string>& point_ids,
        const std::vector<std::string>& geometry_ids,
        double translation_x, double translation_y);
    [[nodiscard]] std::string add_point(
        double x, double y, double snap_tolerance = 1.0e-6,
        bool construction = false);
    [[nodiscard]] std::string add_segment(
        double first_x, double first_y, double second_x, double second_y,
        double snap_tolerance = 1.0e-6, bool construction = false,
        bool reuse_first_point = true, bool reuse_second_point = true);
    [[nodiscard]] std::string add_segment_constraint(
        const std::string& segment_id, ConstraintKind kind);
    [[nodiscard]] std::string add_point_pair_constraint(
        const std::string& reference_point_id,
        const std::string& driven_point_id, ConstraintKind kind);
    // Point-point coincidence is a topology operation: every reference to
    // absorbed_point_id is rewired to reference_point_id and the absorbed
    // point is removed. No persistent Coincident equation or View marker is
    // created.
    [[nodiscard]] std::string merge_points(
        const std::string& reference_point_id,
        const std::string& absorbed_point_id);
    // A read-only external point (Sketch origin, projected point or generated
    // curve keypoint) cannot become a native graph vertex. Keep that special
    // anchor as an explicit reference equation, without presenting it as the
    // point-on-geometry C relation.
    [[nodiscard]] std::string add_point_reference_constraint(
        const std::string& native_point_id,
        const std::string& reference_point_id);
    [[nodiscard]] std::string add_segment_pair_constraint(
        const std::string& first_segment_id, const std::string& second_segment_id,
        ConstraintKind kind);
    [[nodiscard]] std::string add_equal_radius_constraint(
        const std::string& reference_geometry_id,
        const std::string& driven_geometry_id);
    [[nodiscard]] std::string add_point_on_circle_constraint(
        const std::string& point_id, const std::string& circle_id,
        bool retain_redundant_contact = false);
    [[nodiscard]] std::optional<std::array<double, 2>> project_point_to_curve(
        const std::string& geometry_id, double x, double y) const;
    [[nodiscard]] std::optional<double> circular_radius(
        const std::string& geometry_id) const;
    // Cheap selection eligibility only; creation validates the live geometry.
    [[nodiscard]] bool derived_circle_tangent_pair(
        const std::string& first_id, const std::string& second_id) const;
    [[nodiscard]] std::optional<std::array<double, 2>> curve_tangent_at_point(
        const std::string& geometry_id, double x, double y) const;
    [[nodiscard]] std::string add_common_tangent_segment(
        const std::string& first_curve_id,
        const std::array<double, 2>& first_hint,
        const std::string& second_curve_id,
        const std::array<double, 2>& second_hint);
    // Pure persisted-geometry query shared by inference and confirmation.
    [[nodiscard]] std::optional<std::pair<std::array<double, 2>, std::array<double, 2>>>
    circle_common_tangent_contacts(const std::string& first_curve_id,
        const std::array<double, 2>& first_hint, const std::string& second_curve_id,
        const std::array<double, 2>& second_hint) const;
    [[nodiscard]] std::vector<std::array<double, 2>> curve_line_intersections(
        const std::string& geometry_id,
        const std::array<double, 2>& line_origin,
        const std::array<double, 2>& line_direction,
        bool line_bounded) const;
    // A common circular support is not a finite set of polyline crossings.
    // Shared by read-only inference and trimming; never invokes the kernel.
    [[nodiscard]] bool coincident_circular_support(
        const std::string& first_geometry_id,const std::string& second_geometry_id) const;
    [[nodiscard]] std::string add_external_point_segment_constraint(
        const std::string& reference_id, const std::string& segment_id, bool midpoint);
    [[nodiscard]] std::string add_point_on_line_constraint(
        const std::string& point_id, const std::string& line_id,
        bool retain_redundant_contact = false);
    [[nodiscard]] std::vector<std::string>
    add_segment_on_external_line_constraint(
        const std::string& segment_id, const std::string& line_id);
    [[nodiscard]] std::string add_midpoint_on_line_constraint(
        const std::string& segment_id, const std::string& line_id);
    [[nodiscard]] std::string add_symmetric_constraint(
        const std::string& source_point_id,
        const std::string& mirrored_point_id,
        const std::string& axis_id);
    [[nodiscard]] std::string add_midpoint_constraint(
        const std::string& point_id, const std::string& segment_id);
    [[nodiscard]] std::string add_concentric_constraint(
        const std::string& reference_geometry_id,
        const std::string& driven_geometry_id);
    [[nodiscard]] std::optional<std::string> spline_tangent_contact(
        const std::string& first, const std::string& second) const;
    [[nodiscard]] std::string add_tangent_constraint(
        const std::string& reference_geometry_id,
        const std::string& driven_geometry_id,
        const std::string& contact_point_id = {});
    void remove_constraint(const std::string& constraint_id);
    void remove_dimension(const std::string& dimension_id);
    void remove_geometry(const std::string& geometry_id);
    // Retire precisely these temporary helpers without changing native geometry
    // or other references. Retain projected native curves and their IDs;
    // retire only the selected external contacts and dimensions.
    void retire_external_references(const std::vector<std::string>& reference_ids);
    void remove_point(const std::string& point_id);
    [[nodiscard]] std::vector<std::string> add_rectangle(
        double first_x, double first_y, double second_x, double second_y,
        double snap_tolerance = 1.0e-6);
    [[nodiscard]] std::vector<std::string> add_slot(
        double first_x, double first_y, double second_x, double second_y,
        double radius, double snap_tolerance = 1.0e-6);
    [[nodiscard]] std::vector<std::string> add_oriented_rectangle(
        double first_x, double first_y, double guide_x, double guide_y,
        const std::string& symmetry_axis_id,
        double snap_tolerance = 1.0e-6);
    [[nodiscard]] RegularPolygonResult add_regular_polygon(
        double center_x, double center_y, double rim_x, double rim_y,
        unsigned sides, double snap_tolerance = 1.0e-6);
    // Keep supported editable native sources from mixed View/Tree selections.
    // External references and unsupported objects remain read-only context.
    [[nodiscard]] std::vector<std::string> mirror_source_geometry_ids(
        const std::vector<std::string>& entity_ids) const;
    [[nodiscard]] MirroredGeometryResult mirror_geometry(
        const std::vector<std::string>& entity_ids,
        const std::string& axis_id,
        double snap_tolerance = 1.0e-6);
    [[nodiscard]] std::string add_circle(
        double center_x, double center_y, double radius,
        bool construction = false, double snap_tolerance = 1.0e-6);
    [[nodiscard]] std::string add_arc(
        double center_x, double center_y, double start_x, double start_y,
        double end_x, double end_y, bool construction = false,
        double snap_tolerance = 1.0e-6, bool clockwise = false);
    [[nodiscard]] std::string add_tangent_arc(
        const std::string& start_point_id,
        double end_x, double end_y,
        const std::string& tangent_geometry_id,
        bool reverse = false,
        bool construction = false,
        double snap_tolerance = 1.0e-6);
    [[nodiscard]] CornerFilletResult add_corner_fillet(
        const std::string& first_segment_id,
        const std::string& second_segment_id,
        double radius,
        double snap_tolerance = 1.0e-6);
    [[nodiscard]] Sketch evaluated_profile_sketch(bool allow_broken_axis_points = false) const;
    [[nodiscard]] std::optional<std::pair<std::array<double, 2>,
        std::array<double, 2>>> visible_segment_endpoints(
            const std::string& segment_id) const;
    [[nodiscard]] std::string add_ellipse(
        double center_x, double center_y, double major_x, double major_y,
        double minor_x, double minor_y, bool construction = false,
        double snap_tolerance = 1.0e-6);
    [[nodiscard]] std::string add_elliptical_arc(
        double center_x, double center_y, double major_x, double major_y,
        double minor_x, double minor_y, double start_x, double start_y,
        double end_x, double end_y, bool reversed = false,
        bool construction = false, double snap_tolerance = 1.0e-6);
    [[nodiscard]] std::string add_bspline(
        const std::vector<std::array<double, 2>>& control_points,
        unsigned degree = 3, bool closed = false, bool construction = false,
        double snap_tolerance = 1.0e-6, bool interpolating = false);
    // Properties editing preserves the curve identity, pole IDs, exact knots and
    // weights. Source-driven curves are read-only; fixed points and constraints
    // remain authoritative. A rejected edit leaves the Sketch untouched.
    void edit_bspline_properties(const std::string& spline_id, unsigned degree,
        bool closed, const std::vector<std::array<double, 2>>& points);
    [[nodiscard]] bool bspline_properties_read_only(const std::string& spline_id) const;
    [[nodiscard]] std::string add_import_block(
        std::string name, std::string source_path,
        std::vector<std::string> geometry_ids,
        std::vector<std::string> point_ids);
    [[nodiscard]] static SketchText create_text();
    void add_text(SketchText text);
    void update_text(SketchText text);
    void add_symbol(SymbolInstance symbol);
    void update_symbol(SymbolInstance symbol);
    void remove_symbol(const std::string& symbol_id);
    void refresh_symbol_anchors();
    [[nodiscard]] static SketchExternalReference create_external_reference(
        ExternalReferenceKind kind);
    void add_external_reference(SketchExternalReference reference);
    // Every finite open projected edge exposes its two source endpoints as
    // independent read-only point references. Closed and infinite curves do
    // not invent endpoints. Existing endpoints are reused by source identity
    // so Reference and Reference -> Outline share one contract. A finite
    // straight edge also seeds one independently removable midpoint reference;
    // the returned IDs remain the two endpoints.
    [[nodiscard]] std::vector<std::string> add_external_edge_endpoints(
        const std::string& reference_id);
    [[nodiscard]] std::string add_external_profile_geometry(
        const std::string& reference_id);
    [[nodiscard]] std::optional<zima::kernel::BSplineGeometry> project_external_spline(
        const zima::kernel::ViewerEdge& edge) const;
    [[nodiscard]] bool refresh_external_references(
        const std::string& source_document_id,
        const zima::kernel::ViewerReferenceGeometry& source_geometry,
        bool axis_points_only = false,
        const zima::kernel::ViewerReferenceGeometry* body_geometry = nullptr,
        bool remove_unresolvable = false,
        const std::vector<SketchExternalReference>* calculated_intersections = nullptr);
    [[nodiscard]] std::optional<std::vector<std::array<double, 2>>>
        project_external_axis(const zima::kernel::ViewerAxis& axis) const;
    [[nodiscard]] std::optional<std::vector<std::array<double, 2>>>
        project_external_axis_point(const zima::kernel::ViewerAxis& axis) const;
    // Whole cylindrical faces use their complete analytic circular support
    // when the Sketch is perpendicular to the axis, regardless of face trims.
    [[nodiscard]] bool cache_external_cylinder_support(
        SketchExternalReference& reference,
        const zima::kernel::ViewerReferenceGeometry& source_geometry) const;
    // Orthographically projects the selected face boundary and apparent
    // contour into this Sketch frame, independently of normal displacement.
    // Consumes only calculated source geometry; never invokes the solid kernel.
    [[nodiscard]] std::optional<std::vector<std::vector<std::array<double, 2>>>>
        external_face_reference_paths(
            const zima::kernel::ViewerReferenceGeometry& source_geometry,
            const zima::kernel::FaceReference& face) const;
    [[nodiscard]] std::optional<std::vector<std::vector<std::array<double, 2>>>>
        intersect_external_face(
            const zima::kernel::ViewerReferenceGeometry& source_geometry,
            const zima::kernel::FaceReference& face) const;
    [[nodiscard]] std::optional<std::vector<std::vector<std::array<double, 2>>>>
        project_external_face(
            const zima::kernel::ViewerReferenceGeometry& source_geometry,
            const zima::kernel::FaceReference& face) const;
    void transform_import_block(
        const std::string& block_id, double translation_x,
        double translation_y, double rotation);
    [[nodiscard]] SketchDimension create_segment_dimension(
        const std::string& segment_id, DimensionKind kind = DimensionKind::Distance) const;
    [[nodiscard]] SketchDimension create_point_dimension(
        const std::string& first_point_id, const std::string& second_point_id,
        DimensionKind kind = DimensionKind::Distance) const;
    [[nodiscard]] SketchDimension create_three_point_angle_dimension(
        const std::string& first_point_id, const std::string& vertex_point_id,
        const std::string& second_point_id) const;
    [[nodiscard]] SketchDimension create_point_line_angle_dimension(
        const std::string& first_point_id, const std::string& second_point_id,
        const std::string& reference_line_id) const;
    [[nodiscard]] SketchDimension create_four_point_angle_dimension(
        const std::string& first_point_id, const std::string& second_point_id,
        const std::string& third_point_id,
        const std::string& fourth_point_id) const;
    [[nodiscard]] SketchDimension create_axis_dimension(
        const std::string& point_id,
        const std::string& sketch_axis_id) const;
    [[nodiscard]] SketchDimension create_point_line_dimension(
        const std::string& point_id,
        const std::string& line_id) const;
    [[nodiscard]] SketchDimension create_symmetric_dimension(
        const std::string& first_point_id,
        const std::string& second_point_id,
        const std::string& axis_id) const;
    [[nodiscard]] SketchDimension create_line_pair_dimension(
        const std::string& reference_line_id,
        const std::string& driven_line_id,
        DimensionKind kind) const;
    [[nodiscard]] SketchDimension create_line_symmetric_dimension(
        const std::string& axis_id,
        const std::string& first_line_id,
        const std::string& second_line_id,
        DimensionKind kind) const;
    void apply_dimension(SketchDimension dimension);
    [[nodiscard]] SketchDimension create_circle_radius_dimension(
        const std::string& circle_id) const;
    [[nodiscard]] SketchDimension create_circle_diameter_dimension(
        const std::string& circle_id) const;
    [[nodiscard]] SketchDimension create_arc_radius_dimension(
        const std::string& arc_id) const;
    [[nodiscard]] SketchDimension create_arc_diameter_dimension(
        const std::string& arc_id) const;
    [[nodiscard]] SketchDimension create_ellipse_radius_dimension(
        const std::string& ellipse_id, bool major) const;
    [[nodiscard]] SketchDimension create_ellipse_rotation_dimension(
        const std::string& ellipse_id) const;
    // Interaction keypoints and curve intersections are required for ordinary
    // picking, but not while an already selected handle is being dragged.
    // Omitting only those derived candidates keeps the authored geometry,
    // references, constraints and dimensions visually identical while the
    // mouse is captured.
    [[nodiscard]] zima::kernel::ViewerMesh viewer_mesh(
        bool include_interaction_points = true) const;
    [[nodiscard]] zima::kernel::ViewerReferenceGeometry placement_reference_geometry() const;
    // Recomputes resolved_origin/resolved_x_axis/resolved_y_axis/
    // resolved_normal from `plane`/`plane_offset`. Call after changing
    // either field directly (e.g. from the properties dialog) whenever
    // `plane_reference_owner_id` is empty -- when it is non-empty, the
    // owning PartDocument overwrites the resolved frame instead and this
    // call would be immediately discarded on the next resolve pass.
    void refresh_default_frame();
    // Live-computed the same way as world_point()/local_point(): from
    // `plane`/`plane_offset` while plane_reference_owner_id is empty, from
    // the resolved_* cache otherwise. Feature builders (extrusion/
    // revolution direction, see part_document.cpp) must use these instead
    // of switching on `plane` directly, so they automatically follow an
    // arbitrary Plane container reference.
    [[nodiscard]] zima::kernel::Vec3 normal() const;
    [[nodiscard]] zima::kernel::Vec3 x_axis() const;
    [[nodiscard]] zima::kernel::Vec3 y_axis() const;
    [[nodiscard]] zima::kernel::Vec3 world_point(double x, double y) const;
    // Returns a forward ray normal to the active resolved Sketch plane and
    // passing through the requested local point. This is the canonical ray
    // for visual snapping on arbitrarily referenced or placed Sketch planes.
    [[nodiscard]] std::pair<zima::kernel::Vec3, zima::kernel::Vec3>
        normal_ray(double x, double y) const;
    [[nodiscard]] std::array<double, 2> local_point(
        const zima::kernel::Vec3& point) const;
    [[nodiscard]] std::optional<std::array<double, 2>> intersect_ray(
        const zima::kernel::Vec3& origin,
        const zima::kernel::Vec3& direction) const;
    // Native containers can embed the validated packet without a text round trip.
    [[nodiscard]] nlohmann::json serialized_json() const;
    [[nodiscard]] static Sketch from_serialized_json(const nlohmann::json&);
    [[nodiscard]] std::string serialized() const;
    [[nodiscard]] static Sketch from_serialized(const std::string& value);
    void save(const std::filesystem::path& path) const;
    [[nodiscard]] static Sketch load(const std::filesystem::path& path);

private:
    void remove_geometry_impl(const std::string& geometry_id,bool remove_external_endpoints);
    [[nodiscard]] SolveResult solve_impl(
        std::size_t maximum_iterations, bool calculate_degrees_of_freedom,
        const std::vector<std::string>& preferred_point_ids = {},
        const std::string& preferred_radius_id = {});
    // Non-persisted exact-state cache. The key is the complete current ZIMA
    // Sketch serialization, so direct public-vector edits invalidate it too.
    std::string solved_rank_cache_key_;
    std::optional<SolveResult> solved_rank_cache_result_;
    mutable bool point_lookup_active_{};
    mutable std::unordered_map<std::string, std::size_t> point_lookup_indices_;
};

}  // namespace zima::sketcher
