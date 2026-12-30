#pragma once
#include <zima/kernel/dimension_layout.hpp>
#include <zima/symbols/placement.hpp>
#include <zima/document/section.hpp>
#include <zima/document/document_copy.hpp>

#include <zima/kernel/geometry_kernel.hpp>
#include <zima/kernel/immutable_vector.hpp>
#include <zima/document/dimension_identifiers.hpp>

#include <zima/sketcher/sketch.hpp>
#include <filesystem>
#include <array>
#include <map>
#include <memory>
#include <utility>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace zima::drawing {

enum class SheetFormat { A4, A3, A2, A1, A0, AnsiA, AnsiB, AnsiC, AnsiD, AnsiE };

// Keep the original ISO indices. Paper geometry is always in mm, regardless
// of model units. A4 and ANSI A are portrait, larger factory sheets landscape.
struct SheetSize { const char* name; double width_mm, height_mm; };
inline constexpr std::array<SheetSize,10> sheet_sizes{{
    {"A4",210,297}, {"A3",420,297}, {"A2",594,420}, {"A1",841,594}, {"A0",1189,841},
    {"ANSI A",215.9,279.4}, {"ANSI B",431.8,279.4}, {"ANSI C",558.8,431.8},
    {"ANSI D",863.6,558.8}, {"ANSI E",1117.6,863.6}
}};
inline constexpr std::optional<SheetFormat> sheet_format(std::string_view name) {
    for(std::size_t i=0;i<sheet_sizes.size();++i)
        if(name==sheet_sizes[i].name)return static_cast<SheetFormat>(i);
    return std::nullopt;
}
inline constexpr const SheetSize& sheet_size(SheetFormat format) {
    return sheet_sizes.at(static_cast<std::size_t>(format));
}
enum class ProjectionMethod { FirstAngle, ThirdAngle };
enum class ViewOrientation { Front, Back, Left, Right, Top, Bottom, Isometric };
enum class DisplayStyle { VisibleEdges, HiddenEdges, ShadedWithEdges, Shaded };
enum class HiddenEdgeStyle { Dashed, Gray };
enum class TangentEdgeStyle { Visible, Thin, Hidden };
enum class ProjectionDirection {
    None, Right, TopRight, Top, TopLeft, Left, BottomLeft, Bottom, BottomRight
};

struct ProjectionCamera {
    // View-local X points right, Y up, and depth towards the observer. The
    // sheet's right-to-left origin placement is independent of this frame.
    zima::kernel::Vec3 horizontal{-1.0, 0.0, 0.0};
    zima::kernel::Vec3 vertical{0.0, 0.0, 1.0};
    zima::kernel::Vec3 depth{0.0, 1.0, 0.0};
    bool operator==(const ProjectionCamera&) const = default;
};

struct Point2 {
    double x{};
    double y{};
    bool operator==(const Point2&) const = default;
};

enum class ModelAnnotationKind { Dimension, Axis, Construction, Symbol };
struct ModelAnnotationReference {
    std::string document_id, owner_id, semantic_id, instance_path;
    bool operator==(const ModelAnnotationReference&) const = default;
    auto operator<=>(const ModelAnnotationReference&) const = default;
};
struct ModelAnnotation {
    ModelAnnotationReference source;
    std::array<double,3> plane_normal{0,0,1};
    ModelAnnotationKind kind{ModelAnnotationKind::Dimension};
    kernel::ViewerDimensionKind dimension_kind{kernel::ViewerDimensionKind::Linear};
    // Last explicit projection, in view model units (not paper mm).
    std::vector<std::vector<Point2>> curves;
    Point2 text_anchor;
    std::string text;
    double value{};
    bool visible{}, unresolved{};
    // User placements in paper mm relative to the view origin. Semantic keys
    // include text, arrow_first and arrow_second; never indexed topology.
    std::map<std::string, Point2> paper_handles;
    std::optional<kernel::ViewerDimension> model_dimension;
    std::optional<std::array<kernel::Vec3,2>> model_axis;
    std::optional<symbols::Placement> model_symbol;
    std::vector<std::string> curve_colors;
    std::vector<bool> curve_centerlines;
    std::vector<bool> curve_filled;
    kernel::ModelEnvelope model_envelope;
    kernel::DimensionLayout model_layout;
    std::optional<kernel::DimensionLayout> view_layout;
    std::array<double,3> handle_camera_horizontal{1,0,0},handle_camera_vertical{0,1,0};
    bool operator==(const ModelAnnotation&) const = default;
};

struct ProjectedEdge {
    std::vector<Point2> points;
    zima::kernel::EdgeReference source;
    bool hidden{};
    bool silhouette{};
    bool tangent{};
    bool hatch{};
    int hatch_pattern{};
    bool thread{}; // Conventional thread line, independent of tangent-edge display.
    bool thread_leadin{};
    // Interactive depth-tested strokes retain one depth per display vertex.
    std::vector<double> vertex_depths;
    bool operator==(const ProjectedEdge&) const = default;
};

// Many triangles belong to the same face. Keep the immutable source record
// alive across depth sorting, clipping, detached drawings and Undo snapshots.
class ProjectedFace {
public:
    ProjectedFace()=default;
    explicit ProjectedFace(std::shared_ptr<const kernel::FaceReference> face):face_(std::move(face)){}
    ProjectedFace& operator=(kernel::FaceReference face) {
        face_=std::make_shared<const kernel::FaceReference>(std::move(face));
        return *this;
    }
    [[nodiscard]] const kernel::FaceReference& get() const {
        static const kernel::FaceReference empty;
        return face_?*face_:empty;
    }
    bool operator==(const ProjectedFace& other) const {return get()==other.get();}
private:
    std::shared_ptr<const kernel::FaceReference> face_;
};

struct ProjectedTriangle {
    std::array<Point2, 3> points;
    ProjectedFace source;
    double depth{};
    double light{};
    std::array<double,3> vertex_depths{};
};

// Read-only measuring geometry captured with the explicit view projection.
// Curves and vertices retain their source identity and exact occurrence path.
struct MeasurementCircle {
    kernel::Vec3 center, normal, radial;
    double radius{};
    bool operator==(const MeasurementCircle&) const = default;
};
struct ThreadDesignation {
    std::string text;
    double nominal_diameter{};
    bool operator==(const ThreadDesignation&) const = default;
};
struct MeasurementCurve {
    kernel::EdgeReference source;
    std::vector<kernel::Vec3> points;
    std::optional<MeasurementCircle> circle;
    bool line{};
    std::optional<ThreadDesignation> thread;
    bool operator==(const MeasurementCurve&) const = default;
};
struct MeasurementPoint {
    kernel::EdgeReference source;
    kernel::Vec3 position;
    bool operator==(const MeasurementPoint&) const = default;
};
struct MeasurementGeometry {
    std::vector<MeasurementCurve> curves;
    std::vector<MeasurementPoint> points;
    bool operator==(const MeasurementGeometry&) const = default;
};
[[nodiscard]] std::shared_ptr<const MeasurementGeometry> share_measurement_geometry(MeasurementGeometry);

enum class BreakMark { None, Straight, Zigzag };
struct ViewBreak {
    std::string id;
    bool vertical{};
    double start{}, length{50}, gap{2};
    BreakMark mark{BreakMark::Zigzag};
    bool operator==(const ViewBreak&) const = default;
};

enum class ViewCropShape { Circle, Ellipse, Spline };
struct ViewCrop {
    ViewCropShape shape{ViewCropShape::Circle};
    // Displayed view coordinates, before paper scale; independent of sheet position.
    Point2 anchor;
    // Circle/ellipse: one positive radius pair. Spline: periodic interpolation points.
    std::vector<Point2> points;
    bool operator==(const ViewCrop&) const = default;
};
enum class ViewDescriptionKind { Name, Scale, Text };
struct ViewDescriptionRow {
    ViewDescriptionKind kind{ViewDescriptionKind::Name};
    bool visible{true};
    std::string text;
    double height{5.0}; // Paper millimetres, independent of model/view scale.
    std::string color{"#ffffff"};
    bool operator==(const ViewDescriptionRow&) const = default;
};
struct DrawingView {
    std::vector<ViewBreak> breaks;
    bool inherit_parent_breaks{};
    std::string id;
    std::string name{"Pohled"};
    std::string source_document_id;
    std::filesystem::path source_path;
    std::string parent_view_id;
    ViewOrientation orientation{ViewOrientation::Front};
    ProjectionCamera camera;
    ProjectionDirection projection_direction{ProjectionDirection::None};
    DisplayStyle display_style{DisplayStyle::HiddenEdges};
    HiddenEdgeStyle hidden_edge_style{HiddenEdgeStyle::Dashed};
    TangentEdgeStyle tangent_edge_style{TangentEdgeStyle::Hidden};
    bool show_thread_leadins{};
    std::string section_id, section_parent_id;
    std::optional<zima::document::SectionDefinition> section_snapshot;
    // Last calculated side, persisted with the projection for trace arrows.
    bool section_display_reversed{};
    // Styles belong to the source Section; only visibility belongs to a view.
    std::set<std::string> hidden_hatch_components;
    double x{100.0};
    double y{100.0};
    double scale{1.0};
    bool use_sheet_scale{true};
    std::optional<ViewCrop> crop;
    bool detail_view{};
    bool show_detail_boundary{true}, show_detail_label{true};
    // Underline centre in paper millimetres relative to the parent view origin.
    std::optional<Point2> detail_label_position;
    // Intersections inherited from the parent; crop is this detail's boundary.
    std::vector<ViewCrop> inherited_crops;
    // Drawing-only limits for hatch ink; source Section definitions are unchanged.
    std::map<std::string,ViewCrop> section_hatch_crops;
    bool show_caption{};
    std::vector<ViewDescriptionRow> description_rows{
        {ViewDescriptionKind::Name,true,"",5.0,"#ffffff"},
        {ViewDescriptionKind::Scale,false,"",3.5,"#00ff00"},
        {ViewDescriptionKind::Text,false,"",3.5,"#00ff00"}};
    bool show_section_label{true};
    // Optional paper-mm offsets from the view origin: right/up, independent
    // of model scale. Unset labels follow the top of the calculated bounds.
    std::optional<Point2> caption_position, section_label_position;
    // Explicitly selected cutting traces, snapshotted from this view's source.
    std::vector<zima::document::SectionDefinition> section_markers;
    std::map<std::string,std::array<double,2>> section_marker_offsets;
    bool show_dimension_guides{};
    double dimension_guide_offset{8.0}, dimension_guide_spacing{8.0};
    int dimension_guide_count{4};
    std::vector<ModelAnnotation> model_annotations;
    // Published calculated geometry is shared by previews, documents and Undo.
    // Reprojection publishes new arrays; changing view placement does not.
    kernel::ImmutableVector<ProjectedEdge> projected_edges;
    kernel::ImmutableVector<ProjectedTriangle> projected_triangles;
    // Immutable native snapshot for deferred vector output; never a sidecar.
    std::shared_ptr<const kernel::ViewerMesh> output_source;
    std::shared_ptr<const MeasurementGeometry> measurement_geometry=
        share_measurement_geometry({});
    std::set<std::string> value_locks;
    std::string explosion_id, explosion_step_id;
    bool before_explosion_step{};
};

void refresh_view_geometry(DrawingView&, const zima::kernel::ViewerMesh&);
void prepare_interactive_view(DrawingView&,std::shared_ptr<const kernel::ViewerMesh>);
void prepare_output_view(DrawingView&);

struct SectionTraceLayout {
    // View-relative paper millimetres, X right and Y up.
    std::vector<std::array<Point2,2>> chain, accents;
    std::array<Point2,2> arrow_tips, arrow_directions;
    std::array<double,2> end_offsets{}, minimum_offsets{};
};
std::optional<SectionTraceLayout> section_trace_layout(const DrawingView&, const zima::document::SectionDefinition&,
    std::span<const DrawingView* const> section_views = {});
// Upright letter bounding box, attached to its outward end. Clearance is in
// paper mm; line obstacles include the model, all traces and their arrows.
Point2 section_letter_position(const SectionTraceLayout&,std::size_t end,Point2 text_size,
    const std::vector<std::array<Point2,2>>& obstacles,double clearance);

// The renderer and dimension picker share the same visibility contract.
inline bool drawing_edge_visible(const DrawingView& view,const ProjectedEdge& edge) {
    if(edge.thread_leadin&&!view.show_thread_leadins)return false;
    if(edge.hatch)return !edge.hidden;
    if(view.display_style==DisplayStyle::Shaded)return false;
    if(edge.tangent&&(edge.hidden||view.tangent_edge_style==TangentEdgeStyle::Hidden))return false;
    return !edge.hidden||view.display_style==DisplayStyle::HiddenEdges;
}

// View placement deliberately shows only lightweight physical foreground
// edges and silhouettes. Hidden strokes, hatches and conventional thread
// graphics return only after the view is committed and rendered normally.
inline bool drawing_placement_edge_visible(const DrawingView& view,
        const ProjectedEdge& edge) {
    return !edge.hidden&&!edge.thread&&!edge.thread_leadin&&!edge.hatch&&
        !(edge.tangent&&view.tangent_edge_style==TangentEdgeStyle::Hidden);
}

enum class DrawingDimensionKind { Linear, Radius, Diameter, Chain, Angular };
enum class DimensionAttachmentKind { Point, CurvePoint, Line, Center, Tangent, Intersection };
enum class DimensionDirection { Automatic, Horizontal, Vertical, Parallel };
struct DimensionAttachment {
    DimensionAttachmentKind kind{DimensionAttachmentKind::CurvePoint};
    kernel::EdgeReference reference, other_reference;
    // Normalized position on the persisted source curve, also the branch
    // selector for an intersection. Tangency uses an explicit support side.
    double parameter{};
    int side{1};
    bool operator==(const DimensionAttachment&) const = default;
};
using DrawingDimensionStyle=kernel::DimensionTextStyle;
enum class WitnessEditKind { Jog, Break };
struct WitnessEdit {
    std::string id;
    WitnessEditKind kind{WitnessEditKind::Break};
    int side{};
    // Fractions along the original witness; offset is in paper millimetres.
    double first{.25}, last{.5}, offset{};
    bool operator==(const WitnessEdit&) const = default;
};
struct DrawingDimensionSegment {
    std::string id;
    kernel::DimensionLayout layout;
    // Last valid presentation keeps a broken reference selectable for repair.
    // Unresolved dimensions retain this last value and are drawn in red.
    std::optional<kernel::ViewerDimension> last_presentation;
    bool last_angular_leaders{};
    std::vector<WitnessEdit> witness_edits;
    bool operator==(const DrawingDimensionSegment&) const = default;
};
struct DrawingDimension {
    std::string id, view_id;
    DrawingDimensionKind kind{DrawingDimensionKind::Linear};
    std::vector<DimensionAttachment> attachments;
    DimensionDirection direction{DimensionDirection::Automatic};
    kernel::EdgeReference parallel_reference;
    // Both measured supports remain authoritative. The axis certifies symmetry
    // and selects the shortened, one-arrow presentation, never a doubled guess.
    std::optional<kernel::EdgeReference> symmetry_axis;
    std::optional<Point2> chain_direction;
    // Independent dimensions share only their datum, direction and spine.
    // Each member retains its own two attachments, text style and stable ID.
    std::string chain_group;
    // Datum-only chains retain two direction inputs and one datum layout,
    // but have no measured branch until the next attachment is added.
    bool chain_datum_only{};
    DrawingDimensionStyle style;
    std::size_t anchor_attachment{};
    std::vector<DrawingDimensionSegment> segments;
    bool operator==(const DrawingDimension&) const = default;
};

// A BOM balloon is attached to original projected geometry in one exact
// occurrence. Presentation sizes and position are view-relative paper mm.
struct DrawingBalloon {
    std::string id, view_id;
    DimensionAttachment attachment;
    Point2 position{25,25};
    double diameter{16}, text_height{5};
    std::optional<Point2> last_anchor; // View model units, retained for repair.
    int item_number{};
    bool unresolved{};
    bool visible{true};
    bool operator==(const DrawingBalloon&) const = default;
};

enum class DrawingPen { White, Green, Yellow, Red };
struct TemplateLine { Point2 first; Point2 second; DrawingPen pen{DrawingPen::Green}; bool centerline{}; std::string field_id; };
struct TemplateCircle { Point2 center; double radius{}; DrawingPen pen{DrawingPen::Green}; };
struct TemplateText {
    std::string text; Point2 position; double height{2.5};
    DrawingPen pen{DrawingPen::Green}; std::string alignment{"left"};
    std::string vertical_alignment{"bottom"}; double angle{}; bool flipped{true};
    std::string font{"osifont"};
    std::string field_id; // Transient drawing hit identity, assigned by title_block_layout.
};
struct DrawingText { std::string id; TemplateText presentation; };
struct TitleBlockField {
    std::string id; std::string expression; std::string value;
    Point2 position; double height{2.5}; bool editable{};
    DrawingPen pen{DrawingPen::Green};
    std::string alignment{"left"};
    std::string vertical_alignment{"middle"};
    double box_width{};
    double box_height{};
    std::string format;
    bool write_back{};
    bool anchor_position{}; double angle{}; bool flipped{true}; std::string font{"osifont"};
    std::map<std::string,std::string> action_settings;
};
struct BomRow {
    int item_number{}; int quantity{1}; std::string name;
    std::string designation; std::string material;
    std::string file_stem;
    std::map<std::string,std::string> parameters;
    std::map<std::string,std::map<std::string,std::string>> parameter_values;
    std::map<std::string,std::string> parameter_aliases;
    std::string mass_unit{"kg"};
    std::string source_document_id;
    std::filesystem::path source_path;
    // Length-prefixed immediate occurrence paths; grouped quantities retain all.
    std::vector<std::string> occurrence_paths;
};

// The original geometry identity lives in Placement::reference. This locator
// only supplies the projected view and normalized position on that geometry.
struct SymbolContact {
    std::string view_id;
    double parameter{};
    bool operator==(const SymbolContact&) const = default;
};
struct DrawingSheet {
    std::string id;
    std::string name{"List 1"};
    SheetFormat format{SheetFormat::A4};
    ProjectionMethod projection_method{ProjectionMethod::FirstAngle};
    double default_scale{1.0};
    double thick_line_mm{0.5};
    double thin_line_mm{0.25};
    double red_line_mm{0.7};
    std::vector<DrawingView> views;
    std::vector<DrawingDimension> dimensions;
    std::vector<DrawingText> texts;
    std::vector<TemplateLine> frame_lines;
    bool frame_trimming_marks{};
    std::vector<TemplateText> frame_texts;
    std::vector<TemplateLine> title_block_lines;
    std::vector<TemplateText> title_block_texts;
    std::vector<TitleBlockField> title_block_fields;
    std::vector<BomRow> bom_rows;
    std::string bom_source_document_id;
    // Chooser/navigation state is independent of the source captured by a title block.
    std::string selected_source_document_id;
    std::vector<DrawingBalloon> balloons;
    std::vector<TemplateCircle> frame_circles, title_block_circles;
    std::vector<zima::sketcher::SketchRepeatRegion> repeat_regions;
    std::vector<zima::sketcher::TemplateImage> title_block_images;
    std::vector<zima::sketcher::SymbolInstance> title_block_symbols;
    std::vector<zima::symbols::Placement> symbol_annotations;
    std::map<std::string,SymbolContact> symbol_contacts;
    std::string title_block_locale{"cs"};
    std::string title_block_definition, title_block_variant;
    std::string frame_definition, frame_variant;
    // Derived geometry arrays carry explicit per-Sketch repeat membership.
    std::map<std::string,std::vector<std::string>> title_block_repeat_bindings;
    std::map<std::string, std::string> local_parameters;

    [[nodiscard]] double width_mm() const;
    [[nodiscard]] double height_mm() const;
};

inline double drawing_pen_width_mm(const DrawingSheet& sheet,DrawingPen pen) {
    if(pen==DrawingPen::White)return sheet.thick_line_mm;
    if(pen==DrawingPen::Red)return sheet.red_line_mm;
    return sheet.thin_line_mm;
}

struct DrawingSource {
    std::string document_id;
    std::filesystem::path source_path;
    std::string name;
};

class DrawingDocument {
public:
    // Explicitly registered files also survive without any projected views.
    std::vector<DrawingSource> sources;
    [[nodiscard]] std::vector<DrawingSource> data_sources() const;
    [[nodiscard]] std::filesystem::path data_source_path(const std::string& id) const;
    void add_data_source(DrawingSource source);
    // Removes every variant, dependent view and view-owned annotation.
    [[nodiscard]] std::vector<std::string> remove_data_source(const std::string& id);
    zima::document::DimensionIdentifiers dimension_identifiers;
    [[nodiscard]] std::vector<zima::document::DimensionParameter> dimension_parameters() const;
    void synchronize_dimension_identifiers();
    std::string document_id;
    std::string name{"Nový výkres"};
    // The model document whose Tree-header VÝKRES command created this
    // drawing.  This relationship exists before the first view is inserted,
    // so DÍL/SESTAVA navigation never has to infer ownership from a view.
    std::string source_document_id;
    std::filesystem::path source_path;
    std::string source_name;
    std::vector<DrawingSheet> sheets;

    [[nodiscard]] static DrawingDocument create_default();
    [[nodiscard]] static DrawingView create_view(
        std::string source_document_id, std::filesystem::path source_path,
        const zima::kernel::ViewerMesh& source_mesh,
        ViewOrientation orientation = ViewOrientation::Front);
    [[nodiscard]] DrawingSheet* find_sheet(const std::string& id);
    [[nodiscard]] const DrawingSheet* find_sheet(const std::string& id) const;
    [[nodiscard]] DrawingView* find_view(const std::string& id);
    [[nodiscard]] const DrawingView* find_view(const std::string& id) const;
    void refresh_view(const std::string& view_id,
                      const zima::kernel::ViewerMesh& source_mesh);
    [[nodiscard]] static DrawingDocument load(const std::filesystem::path& path);
    void save(const std::filesystem::path& path,
        const zima::document::DocumentCopyIdentity& copy = {}) const;
};

// Mirrors Python's zima_cad.title_block context: the model-level values a
// title-block text field's "&token" expressions may resolve against.
// scope() classifies a token exactly as Python's title_block_token_scope()
// does: "drawing"/"local" prefixes are per-sheet local values, "document"/
// "sheet"/"bom" prefixes are system-computed values, everything else is a
// model (user) parameter.
struct TitleBlockContext {
    std::string file_stem;
    std::string mass_unit{"kg"};
    std::map<std::string, std::string> parameters;
    std::map<std::string, std::map<std::string, std::string>> parameter_values;
    std::map<std::string, std::string> parameter_aliases;
    std::map<std::string, std::string> local_parameters;
    int bom_item_number{};
    int bom_quantity{};
    bool has_bom_row{};
    int sheet_index{};
    int sheet_count{1};
    std::map<std::string,std::map<std::string,std::string>> parameter_labels;
    std::vector<std::string> parameter_order;
    std::string length_unit;
    std::string manufacturing_tolerance;
};

struct TitleBlockTextTarget {
    std::string expression;
    std::optional<std::size_t> bom_row;
};

struct TemplateLayout {
    // Transient picking targets; edits change source parameters, never the layout.
    std::map<std::string,TitleBlockTextTarget> edit_targets;
    std::vector<zima::sketcher::TemplateImage> images;
    std::vector<TemplateLine> lines;
    std::vector<TemplateText> texts;
    std::vector<TemplateCircle> circles;
};
[[nodiscard]] TemplateLayout title_block_layout(const DrawingSheet&, const TitleBlockContext&);
void load_template_details(DrawingSheet&, const std::filesystem::path&, bool title_block);

[[nodiscard]] std::vector<std::string> title_block_tokens(const std::string& text);
[[nodiscard]] std::string title_block_token_scope(const std::string& token);
[[nodiscard]] std::string title_block_parameter_key(
    const std::string& token, const TitleBlockContext& context);
[[nodiscard]] std::string resolve_title_block_text(
    const TitleBlockField& field, const TitleBlockContext& context,
    const DrawingSheet& sheet);

[[nodiscard]] std::vector<ProjectedEdge> project_edges(
    const zima::kernel::ViewerMesh& mesh, ViewOrientation orientation);
[[nodiscard]] std::vector<ProjectedTriangle> project_triangles(
    const zima::kernel::ViewerMesh& mesh, ViewOrientation orientation);
[[nodiscard]] ProjectionCamera standard_camera(ViewOrientation orientation);
[[nodiscard]] ProjectionCamera rotated_camera(const ProjectionCamera&, double horizontal_degrees, double vertical_degrees, double roll_degrees = 0);
[[nodiscard]] ProjectionCamera projected_camera(
    const ProjectionCamera& parent, ProjectionDirection direction,
    ProjectionMethod method);
[[nodiscard]] std::vector<ProjectedEdge> project_edges(
    const zima::kernel::ViewerMesh& mesh, const ProjectionCamera& camera);
void load_frame_template(DrawingSheet& sheet, const std::filesystem::path& path);
void load_title_block_template(DrawingSheet& sheet, const std::filesystem::path& path);
[[nodiscard]] std::vector<ProjectedTriangle> project_triangles(
    const zima::kernel::ViewerMesh& mesh, const ProjectionCamera& camera);

}  // namespace zima::drawing
