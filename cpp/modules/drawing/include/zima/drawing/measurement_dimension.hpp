#pragma once
#include <zima/drawing/drawing_document.hpp>
namespace zima::drawing {
enum class MeasurementState { Resolved, Hidden, Unresolved };
struct DimensionEvaluation {
    MeasurementState state{MeasurementState::Unresolved};
    std::string message;
    std::vector<bool> resolved_attachments;
    bool direction_resolved{true};
    std::vector<kernel::ViewerDimension> presentations;
    std::vector<std::size_t> cached_segment_indices;
    std::vector<bool> angular_leaders;
    std::optional<kernel::DimensionLayout> normalized_radius_layout;
};
struct ProjectedMeasurementCurve {
    kernel::EdgeReference source;
    std::vector<Point2> points;
    std::vector<double> parameters;
    double sweep{};
    bool line{}, circular{}, axis{};
    std::optional<Point2> center;
    Point2 cosine_axis, sine_axis;
    // Exact opposite generators of one analytic cylindrical face. Transient:
    // the native Drawing already retains both source curves and their identity.
    std::optional<Point2> diameter_offset;
};
struct MeasurementPickRequest {
    int mode{-1}; // Automatic, or an explicit DimensionAttachmentKind.
    bool circles_only{}, lines_only{};
    bool cylinder_diameters{};
    // First pick of automatic dimension entry may select a circular curve.
    bool automatic_dimension{};
    kernel::EdgeReference intersection_first, parallel_line;
    Point2 tangent_direction{1, 0};
    std::optional<Point2> tangent_origin;
    // Symbol attachment may contact the continuous curve. Ordinary dimension
    // entry retains its characteristic-point/line selection contract.
    bool curve_contacts{};
    int decimal_places{3}; // Angular classification follows the dimension precision.
    bool balloon_contacts{}; // Include physical edges coincident with displayed outlines.
};
struct MeasurementCandidate {
    DimensionAttachment attachment;
    Point2 position;
    double distance{};
    // Transient pick metadata, including characteristic points of a curve.
    bool point_target{};
};
// View-local strokes retain their parent axis and occurrence in the native
// Drawing reference. They never turn an end-on physical 3D axis into a line.
enum class AxisCrossStroke { Horizontal, Vertical };
std::optional<AxisCrossStroke> measurement_axis_cross_stroke(const kernel::EdgeReference&);
bool measurement_candidate_precedes(const MeasurementCandidate&, const MeasurementCandidate&);
// Disposable view-local preparation; checks its actual inputs before reuse.
// Paper position and cursor/command state are deliberately not cached.
class MeasurementPicker {
public:
    void prepare(const DrawingView&,bool balloon_contacts=false);
    std::vector<std::vector<Point2>> contact_geometry(const DrawingView&,const kernel::EdgeReference&,bool balloon_contacts);
    std::vector<MeasurementCandidate> candidates(const DrawingView&, Point2, double tolerance,
                                                const MeasurementPickRequest&);
private:
    struct Data;
    std::shared_ptr<const Data> data_;
};
std::vector<MeasurementCandidate> measurement_candidates(const DrawingView &, Point2, double tolerance,
                                                         const MeasurementPickRequest &);
void capture_measurement_geometry(DrawingView &, const kernel::ViewerMesh &);
// Exact view-local contours consume calculated analytic faces, never OCCT or
// guessed triangle identities. Source topology remains owned by the Part.
kernel::ViewerMesh drawing_profile_mesh(const kernel::ViewerMesh &, const ProjectionCamera &);
std::vector<ProjectedMeasurementCurve> projected_measurement_curves(const DrawingView &);
// Straight support in this camera, retaining the source curve and its parameters.
std::optional<std::pair<Point2,Point2>> measurement_line_support(const ProjectedMeasurementCurve&);
DrawingDimensionKind automatic_dimension_kind(const DrawingView&, const DimensionAttachment&,
                                               const DimensionAttachment* second = nullptr, int decimal_places = 3);
bool dimension_ends_on_axis(const DrawingView&, const DrawingDimension&);
std::optional<DrawingDimension> make_symmetric_dimension(
    const DrawingView&, const DrawingDimension& half, const DimensionAttachment& opposite);
// Exact displayed fragments shared by hover and reference highlighting.
std::vector<std::vector<Point2>> measurement_reference_geometry(
    const DrawingView &, const kernel::EdgeReference &);
std::optional<Point2> resolve_dimension_attachment(const DrawingView &, const DimensionAttachment &,
                                                   Point2 direction = {1, 0});
std::vector<std::pair<Point2, double>> dimension_intersections(const ProjectedMeasurementCurve &,
                                                               const ProjectedMeasurementCurve &);
DimensionEvaluation evaluate_drawing_dimension(const DrawingView &, const DrawingDimension &);
void refresh_drawing_dimension(const DrawingView &, DrawingDimension &);
// Retain an outside dimension's paper clearance when its calculated view changes.
void retain_drawing_dimension_clearance(const DrawingView& before,const DrawingView& after,DrawingDimension&);
void validate_drawing_dimension(const DrawingDimension &);
DrawingDimension make_drawing_dimension(std::string view_id,
                                        DrawingDimensionKind = DrawingDimensionKind::Linear);
void resize_dimension_segments(DrawingDimension &);
void extend_dimension_chain(DrawingDimension &, bool at_first, DimensionAttachment);
bool erase_dimension_branch(const DrawingView&, DrawingDimension&, const std::string& segment_id);
std::string drawing_dimension_text(const DrawingDimension &, const kernel::ViewerDimension &,
                                   bool unresolved = false);
void drag_drawing_dimension(const DrawingView &, DrawingDimension &, std::size_t segment, int handle,
                            Point2 delta);
void place_drawing_dimension(const DrawingView &, DrawingDimension &, std::size_t segment, Point2 point);
std::string serialize_drawing_dimensions(const std::vector<DrawingDimension> &);
std::vector<DrawingDimension> deserialize_drawing_dimensions(const std::string &);
std::string serialize_measurement_geometry(const DrawingView &);
void deserialize_measurement_geometry(DrawingView &, const std::string &);
} // namespace zima::drawing
