#pragma once
#include <zima/kernel/dimension_layout.hpp>
#include <zima/kernel/appearance.hpp>
#include <zima/kernel/rigid_transform.hpp>
#include <span>

#include <zima/kernel/geometry_kernel.hpp>
#include <zima/viewer/picking.hpp>
#include <zima/viewer/dimension_units.hpp>

#include <QColor>
#include <QIcon>
#include <QOpenGLFunctions>
#include <QOpenGLWidget>

#include <memory>
#include <array>
#include <optional>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

class QMouseEvent;
class QPainter;
class QWheelEvent;
class QKeyEvent;
class QPoint;
class QQuaternion;namespace zima::viewer {

struct ContainerSelectionGroup {
    std::string parent_id;
    std::string member_id;
};

enum class DisplayMode {
    Wire,
    HiddenEdges,
    NoHiddenEdges,
    ShadedWithEdges,
    Shaded,
};

enum class ProjectionMode {
    Orthographic,
    Perspective,
};

enum class StandardView {
    Isometric,
    Front,
    Back,
    Left,
    Right,
    Top,
    Bottom,
};

enum class ReferenceVisibility {
    Surfaces,
    Origins,
    Points,
    Axes,
    Planes,
    Sketches,
    Dimensions,
    Symbols,
    AxisPoints,
};

struct SymbolHandles {
    std::string id;
    kernel::Vec3 contact,grip,normal;
};
// Transient mechanism controls. Helpers are presentation strokes, never native
// reference geometry. The command owns exact anchors and the input lifecycle.
struct MotionGrip {kernel::Vec3 point;bool diamond{};std::string label;bool purple{};};
struct MotionControl {
    kernel::Vec3 grip;
    std::vector<std::pair<kernel::Vec3,kernel::Vec3>> guides;
    bool purple_guides{};
    std::optional<kernel::Vec3> center_grip;
    bool azure_grips{};
    bool show_lever{true};
    std::vector<MotionGrip> nodes;
    std::vector<std::pair<kernel::Vec3,kernel::Vec3>> orientation_guides;
    std::vector<std::pair<kernel::Vec3,kernel::Vec3>> joint_guides;
    std::string value_label;
};
// Command-owned screen icons follow an exact scene anchor, while their size
// and orientation remain in logical display pixels. They are not geometry.
struct TransientScreenIcon {
    kernel::Vec3 anchor;
    kernel::EdgeReference reference;
    QIcon icon;
    QSize size{24,24};
    QPoint pixel_offset{};
};
struct ExtentManipulator {
    std::string start_key;
    std::string end_key;
    zima::kernel::Vec3 origin;
    zima::kernel::Vec3 direction;
    double length{};
    // A one-parameter object such as an offset Plane needs the established
    // purple draggable-point language without implying a second endpoint or
    // displaying an extent arrow.
    bool point_only{};
    // Only the coincident plane-offset grip is replaced by origin dragging.
    // Angular grips remain independent, even though they also use one point.
    bool replaced_by_placement_origin{};
};

// Screen-constant operation direction cue. Linear operations use a purple
// segment; angular operations use a purple arc about `axis`. This is purely
// explanatory geometry and never pretends that an Up-to endpoint is a
// draggable model length.
struct OperationDirectionIndicator {
    zima::kernel::Vec3 origin;
    zima::kernel::Vec3 direction;
    zima::kernel::Vec3 radial;
    double angle_degrees{};
    bool angular{};
};

struct InteractiveLabel {
    zima::kernel::Vec3 position;
    std::string text;
    std::string key;
    // A label without a choice is painted like a passive node label and is
    // not interactive.
    bool choice{true};
};

class MeshView final : public QOpenGLWidget, protected QOpenGLFunctions {
public:
    explicit MeshView(QWidget* parent = nullptr);
    ~MeshView() override;
    // Complete frames are operation-local evidence from the exact native
    // Assembly publisher, never inferred from the presence of frame metadata.
    void set_mesh(zima::kernel::ViewerMesh mesh, bool fit_view = true, bool complete_native_frames = false);
    // Continue a rigid translation of an independent material occurrence in a
    // prepared scene. Coordinates and exact reference identities stay current;
    // unchanged shading and silhouette connectivity are reused. Unsupported
    // presentations return false without changing the scene.
    // The optional source span includes unused samples with no triangle tag.
    // The caller must prove its size and the suffix after it in both streams.
    bool translate_prepared_occurrence(const std::string& path, kernel::Vec3 delta,
        std::array<std::size_t,2> occurrence_vertex_count = {},
        std::array<std::size_t,2> following_vertices = {});
    // Replace a private Sketch wire suffix over an unchanged published base.
    // Explicit private context owners retain their own wire/point/axis identity
    // in the same occurrence. They cannot replace an existing base owner.
    // Unsupported packets return false without altering either presentation.
    bool set_editing_sketch_mesh(const std::string& owner, zima::kernel::ViewerMesh mesh,
        const std::string& instance_path = {}, std::vector<std::string> context_owners = {});
    // Exact, frame-dependent face generators used only by Sketch reference
    // entry. They do not replace or reindex the immutable material packet.
    void set_sketch_reference_edges(std::vector<zima::kernel::ViewerEdge> edges);
    void clear_editing_sketch_mesh();
    // Replace app-owned annotation wires and exact datum references over an
    // unchanged material publication. Reject unsupported packets unchanged.
    [[nodiscard]] bool set_scene_annotation_mesh(zima::kernel::ViewerMesh mesh);
    // Keep one outgoing ordinary scene, including its picking indices and GPU
    // buffers. The caller owns validation of the document/source generations.
    // Arming retention does not change the live scene; replacement parks it.
    bool retain_scene_on_replacement(const std::string& key);
    bool restore_retained_scene(const std::string& key, const std::string& retain_replaced_key = {});
    [[nodiscard]] bool has_retained_scene(const std::string& key) const;
    void discard_retained_scene(const std::string& key);
    void set_dimension_layout_resolver(std::function<std::optional<kernel::DimensionLayout>(const kernel::EdgeReference&)>);
    void set_dimension_layout_commit(std::function<void(const kernel::EdgeReference&,kernel::DimensionLayout)>);
    std::optional<kernel::ViewerDimension> dimension_source(const ViewerCandidate&)const;
    kernel::ModelEnvelope dimension_envelope()const;
    void set_dimension_frame_visible(bool);
    void set_dimension_layout_editable(bool,
        std::function<bool(const kernel::EdgeReference&)> filter = {});
    [[nodiscard]] bool dimension_layout_editable(const ViewerCandidate&) const;
    std::optional<QPointF> dimension_handle_position(const ViewerCandidate&,int)const;
    void set_symbol_handle_callbacks(std::function<std::optional<SymbolHandles>()>,
        std::function<void(const std::string&,int,kernel::Vec3,double)>);
    using OriginRayCallback=std::function<void(kernel::Vec3,kernel::Vec3)>;
    void set_placement_origin_callbacks(std::function<std::optional<kernel::Vec3>()> provider,
        std::function<bool(kernel::Vec3,kernel::Vec3)> begin,OriginRayCallback move,
        std::function<void(bool)> finish);
    [[nodiscard]] std::optional<QPointF> placement_origin_handle_position() const;
    void set_motion_control_callbacks(std::function<std::optional<MotionControl>()> provider,
        std::function<bool(kernel::Vec3,kernel::Vec3)> begin,OriginRayCallback move,
        std::function<void(bool)> finish,
        std::function<bool(kernel::Vec3,kernel::Vec3)> center_begin = {},
        std::function<bool(std::size_t,kernel::Vec3,kernel::Vec3)> node_begin = {});
    [[nodiscard]] std::vector<std::optional<QPointF>> motion_node_positions() const;
    [[nodiscard]] std::optional<QPointF> motion_control_handle_position(bool center = false) const;
    // Explicit manual-motion presentation: unchanged material buffers, transient
    // rigid deltas in displayed construction coordinates, control-only picking.
    // Ordinary annotations/inspection resume on end; native mesh stays unchanged.
    // Call after the View has a valid GL context. Paths are disjoint native
    // occurrence prefixes (nested passive context remains stationary).
    [[nodiscard]] bool begin_rigid_motion(std::vector<std::string> paths);
    [[nodiscard]] bool set_rigid_motion_poses(std::span<const kernel::RigidTransform> deltas);
    void end_rigid_motion();
    [[nodiscard]] bool rigid_motion_active() const;
    // Transient deformation of one prepared native-faced region. The caller
    // publishes any display refinement once, then updates only this region's
    // coordinates/normals. Ordinary reference picking is suspended throughout.
    struct DeformationRange {std::size_t vertex{},triangle{},edge{},point{};};
    [[nodiscard]] bool begin_deformation(DeformationRange,const kernel::ViewerMesh& region);
    [[nodiscard]] bool set_deformed_region(const kernel::ViewerMesh& region);
    [[nodiscard]] bool replace_deformation_scene(kernel::ViewerMesh,DeformationRange,const kernel::ViewerMesh& region);
    void end_deformation();
    [[nodiscard]] bool deformation_active() const;
    [[nodiscard]] std::optional<QPointF> symbol_handle_position(int index) const;
    // A completed provider includes every geometric contribution for the
    // supplied mesh, including any aliases it introduced after preparation.
    void set_object_frame_provider(std::function<std::map<kernel::ObjectEnvelopeKey,kernel::ModelEnvelope>(const kernel::ViewerMesh&,bool)>,bool completed=false);

    [[nodiscard]] const zima::kernel::ViewerMesh& mesh() const;
    void set_dimension_decimal_places(int decimal_places);
    void set_dimension_display_units(DimensionDisplayUnits units);
    [[nodiscard]] QString dimension_label_text(const kernel::ViewerDimension&) const;
    [[nodiscard]] int dimension_decimal_places() const;
    // Read-only viewport ray, using the same camera as the common picker.
    [[nodiscard]] std::optional<std::pair<zima::kernel::Vec3, zima::kernel::Vec3>>
        ray_at(const QPointF& position) const;
    [[nodiscard]] std::array<float, 11> camera_state() const;
    // Shared transient navigation for mouse and external 3D controllers.
    // Positive logarithmic_scale widens the view; pan is in viewport pixels.
    void navigate_camera(const QPointF& pan,const QQuaternion& rotation,
        double logarithmic_scale,const QPointF& zoom_anchor,
        std::optional<kernel::Vec3> orbit_pivot=std::nullopt);
    // Runtime resize anchoring belongs to the displayed document, not to a
    // persisted named camera or its authored physical frame.
    [[nodiscard]] std::array<float, 4> camera_viewport_anchor() const;
    void set_camera_viewport_anchor(const std::array<float, 4>& state);
    void set_camera_state(const std::array<float, 11>& state);
    void set_camera_state(const std::array<float, 11>& state, double field_of_view_degrees);
    [[nodiscard]] double camera_field_of_view() const;
    // Runtime-only composition frame while editing a Render camera.
    void set_camera_output_aspect(std::optional<double> aspect);
    [[nodiscard]] std::optional<QRectF> camera_output_rect() const;
    // Transient view through an authored camera; no document or placement edit.
    void set_camera_frame(const zima::kernel::Vec3& eye,
        const zima::kernel::Vec3& forward,const zima::kernel::Vec3& up,
        ProjectionMode mode,double frame_height,double field_of_view_degrees);
    // Animates a full camera-state restore (orientation, pan, zoom),
    // matching Python's animate_camera_state used to restore custom saved
    // "Pohled kolmo" views.
    void animate_camera_state(const std::array<float, 11>& state);
    void fit_all();
    // Workspace side-panel width changes crop the view without recentering it.
    void set_preserve_screen_position_on_resize(bool enabled);
    // Frame an editing subject while retaining the complete passive scene.
    // A transient command can retain the base navigation frame so restoring
    // camera_state also restores the view after Cancel or a retained scene swap.
    void fit_points(const std::vector<zima::kernel::Vec3>& points,
        bool preserve_navigation_frame = false);
    void set_display_mode(DisplayMode mode);
    // FEM mesh visibility is independent of the ordinary CAD shading preference.
    void set_analysis_mesh_edges(bool visible);
    [[nodiscard]] DisplayMode display_mode() const;
    void set_projection_mode(ProjectionMode mode);
    [[nodiscard]] ProjectionMode projection_mode() const;
    void set_fly_navigation_enabled(bool enabled);
    [[nodiscard]] bool fly_navigation_enabled() const;
    void set_cursor_orbit_enabled(bool enabled);
    [[nodiscard]] bool cursor_orbit_enabled() const;
    void set_standard_view(StandardView view);
    // Apply the startup orientation before fitting a new model in the shared View.
    void reset_model_orientation();
    void set_document_origin(const std::string& owner_id);
    void set_view_direction(const zima::kernel::Vec3& direction);
    void set_view_direction(const zima::kernel::Vec3& direction, float roll_degrees,
        bool preserve_pan = false, int duration_ms = 850);
    void set_dimension_visibility_filter(std::function<bool(const zima::kernel::ViewerDimension&)> filter);
    // A transparent QWidget overlay, excluded from the GL framebuffer and native exports.
    void set_dimension_relations(std::map<std::pair<std::string,std::string>,std::string>);
    void set_reference_visibility(ReferenceVisibility reference, bool visible);
    [[nodiscard]] bool reference_visible(ReferenceVisibility reference) const;
    void set_editing_origin_visible(bool visible);
    // One visibility policy for origin drawing and the common candidate list.
    // Optional broad rejection for paint only. Return true only if the
    // filter rejects every origin with a nonempty occurrence path.
    void set_origin_visibility_filter(std::function<bool(const EdgeKey&)> filter,
                                      std::function<bool()> all_occurrence_origins_hidden = {});
    // Exact persisted origin, offered through the common candidate list and
    // painted with the same 6 px purple marker as Part manipulators.
    void set_component_origin_handle(std::optional<EdgeKey> reference,
        std::vector<std::pair<kernel::Vec3,kernel::Vec3>> guides = {},std::string value_label = {});
    void set_selection_contract(std::vector<CandidateKind> allowed_kinds);
    // Command-scoped visible reference picking; reset by a new contract.
    void set_visible_reference_selection(bool enabled, bool prefer_faces = false);
    // Placement only. Promote visible details within the cursor's inner radius.
    void set_placement_reference_selection();
    // Temporarily gate the current picker without rebuilding its scene or
    // discarding command filters. Installing a new contract ends suspension.
    void set_selection_suspended(bool suspended);
    void set_placement_route_offers(bool enabled);
    void set_placement_midpoint_offers(bool enabled);
    void set_selection_filter(SelectionFilter filter);
    [[nodiscard]] SelectionFilter selection_filter() const;
    [[nodiscard]] std::vector<CandidateKind> selection_contract() const;
    [[nodiscard]] std::function<bool(const ViewerCandidate&)> candidate_filter() const;
    [[nodiscard]] bool advances_selection_on_hover() const;
    [[nodiscard]] bool sketch_hv_swapped(const std::string& owner_id,
        const std::string& instance_path = {}) const;
    [[nodiscard]] std::string sketch_hv_label(std::string label,
        const std::string& owner_id, const std::string& instance_path = {}) const;
    void set_sketch_hv_changed_callback(std::function<void()> callback);
    struct SplineMarkers {
        std::vector<std::string> fit_points;
        struct Polygon { std::string curve; std::vector<std::string> points; };
        std::vector<Polygon> polygons;
        std::set<std::string> tangent_contacts;
    };
    // The pending curve and grips are in the same local frame as transient Sketch edges.
    struct TangentPreview {
        std::string owner,curve;
        std::vector<kernel::Vec3> wire;
        std::array<kernel::Vec3,2> grips;
    };
    void set_tangent_preview(std::optional<TangentPreview> preview);
    [[nodiscard]] std::array<std::optional<QPointF>,2> tangent_grip_positions() const;
    void set_editing_control_polygon(std::string curve);
    void set_active_sketch_owner(std::string owner_id, bool reference_entry = false,
                                 SplineMarkers markers = {});
    void set_geometry_editing_presentation(bool editing,
        const std::string& curve_owner = {}, const std::string& instance_path = {});
    void set_candidate_filter(
        std::function<bool(const ViewerCandidate&)> candidate_filter,
        bool advance_on_hover = true);
    void set_thread_pick_bands(std::vector<ThreadPickBand> bands);
    void set_candidate_priority(
        std::function<int(const ViewerCandidate&)> candidate_priority);
    // Offer an authored group immediately before its hit child in the shared
    // hover/left-click/right-click cycle. An empty result keeps ordinary picking.
    void set_container_selection_parent_provider(
        std::function<std::optional<ContainerSelectionGroup>(const ViewerCandidate&)> provider);
    // Visual inspection does not latch the picker; dimensions remain editable.
    // Read an already calculated authored contribution, without changing picking.
    // An authoritative provider may intentionally return an empty wire;
    // never replace it with unrelated result edges in that case.
    void set_container_preview_provider(std::function<std::vector<zima::kernel::ViewerEdge>(
        const std::string&, const std::string&)> provider,
        std::function<bool(const std::string&, const std::string&)> authoritative = {});
    void set_container_inspection(const std::string& owner_id,
        const std::string& instance_path = {});
    void set_container_inspection_wire(std::vector<zima::kernel::ViewerEdge> wire);
    [[nodiscard]] const std::vector<zima::kernel::ViewerEdge>& container_inspection_wire() const;
    void confirm_container(const std::string& owner_id);
    void confirm_container_component(const std::string& owner_id,
        const std::string& component, std::set<std::size_t> edge_indices,
        const std::string& instance_path = {});
    [[nodiscard]] std::set<std::size_t> confirmed_component_edge_indices() const;
    void confirm_container_component_wire(const std::string& owner_id,
        const std::string& component, std::vector<zima::kernel::ViewerEdge> wire,
        const std::string& instance_path = {});
    [[nodiscard]] std::vector<zima::kernel::ViewerEdge> confirmed_component_wire() const;
    void confirm_occurrence(const std::string& instance_path);
    void confirm_result_body();
    void confirm_origin(const std::string& owner_id,
        const std::string& instance_path);
    void confirm_reference(const std::string& owner_id,
        const std::string& semantic_key, const std::string& instance_path,
        CandidateKind kind);
    void clear_selection();
    void set_confirmation_callback(
        std::function<void(const ViewerCandidate&)> callback);
    // Modifiers of the confirming input, valid during the callback.
    [[nodiscard]] Qt::KeyboardModifiers confirmation_modifiers() const;
    void set_empty_confirmation_callback(std::function<void()> callback);
    void set_dimension_lock_query(std::function<std::optional<bool>(const zima::kernel::EdgeReference&)> query) { dimension_lock_query_=std::move(query); update(); }
    void set_context_menu_callback(
        std::function<void(const ViewerCandidate&, const QPoint&)> callback);
    void set_world_click_callback(std::function<bool(
        const zima::kernel::Vec3&, const zima::kernel::Vec3&)> callback);
    void set_world_pointer_callback(std::function<void(
        const zima::kernel::Vec3&, const zima::kernel::Vec3&)> callback);
    void set_command_gesture_callbacks(
        std::function<bool(
            const std::optional<ViewerCandidate>&,
            const zima::kernel::Vec3&, const zima::kernel::Vec3&)> begin,
        std::function<void(
            const zima::kernel::Vec3&, const zima::kernel::Vec3&)> update,
        std::function<void()> end);
    void set_short_middle_click_callback(std::function<bool()> callback);
    void set_double_middle_click_callback(std::function<bool()> callback);
    void set_sketch_box_selection(
        bool enabled,
        std::function<void(std::vector<ViewerCandidate>, bool)> callback = {});
    [[nodiscard]] std::vector<ViewerCandidate> sketch_selection() const;
    // Re-resolve existing Sketch identities after a presentation-only rebuild.
    void restore_sketch_selection(const std::vector<ViewerCandidate>&);
    // Executes the same command confirmation path as a short middle click at
    // the last View pointer position. Used by view-focused Enter.
    bool confirm_current_pointer();
    bool refresh_current_pointer_preview();
    [[nodiscard]] QPoint last_pointer_position() const;
    [[nodiscard]] std::optional<double> candidate_dimension_value(
        const ViewerCandidate& candidate) const;
    [[nodiscard]] std::optional<QPoint> candidate_dimension_label_position(
        const ViewerCandidate& candidate) const;
    void set_dimension_placement_cycle_callback(std::function<bool()> callback);
    void set_empty_right_click_callback(std::function<bool()> callback);
    void set_single_candidate_right_click_callback(
        std::function<bool(const ViewerCandidate&)> callback);
    void set_candidate_right_click_callback(
        std::function<bool(const ViewerCandidate&, std::size_t, std::size_t)> callback);
    void reset_candidate_cycle();
    void set_double_confirmation_callback(
        std::function<void(const ViewerCandidate&)> callback);
    void set_candidate_drag_callbacks(
        std::function<bool(const ViewerCandidate&, const zima::kernel::Vec3&,
            const zima::kernel::Vec3&)> begin,
        std::function<void(const zima::kernel::Vec3&, const zima::kernel::Vec3&)> update,
        std::function<void()> end);
    void set_transient_point_transform(
        std::function<zima::kernel::Vec3(const zima::kernel::Vec3&)> transform);
    void set_transient_edges(std::vector<zima::kernel::ViewerEdge> edges);
    [[nodiscard]] const std::vector<zima::kernel::ViewerEdge>& transient_edges() const;
    void set_transient_screen_icons(std::vector<TransientScreenIcon> icons);
    [[nodiscard]] const std::vector<TransientScreenIcon>& transient_screen_icons() const;
    // Read-only command context (Origin axes/planes and draft markers) is
    // painted above the already uploaded model. It deliberately contributes
    // no picking geometry; command inputs continue to use the persisted base
    // scene and their explicit selection contracts.
    void set_transient_context_mesh(zima::kernel::ViewerMesh mesh);
    [[nodiscard]] const zima::kernel::ViewerMesh& transient_context_mesh() const;
    // Explicit, command-owned Curve references: exact native routes and Point
    // Origins only. Uses the current transient frame and exact occurrence.
    // Cleared by the next context/base publication. Unsupported packets return
    // false so the caller can use ordinary scene publication.
    [[nodiscard]] bool set_command_reference_mesh(zima::kernel::ViewerMesh mesh,
        const std::string& instance_path);
    // Read-only profile guides in scene coordinates. Independent of live Sketch
    // drawing/drag overlays; never added to the picker or model GPU packet.
    void set_read_only_profile_context(zima::kernel::ViewerMesh mesh);
    [[nodiscard]] const zima::kernel::ViewerMesh& read_only_profile_context() const;
    // Already indexed document/Body origins in scene coordinates. Activation
    // changes their presentation without replacing material or reference data.
    void set_document_origin_context(zima::kernel::ViewerMesh mesh);
    // Live feature dimensions are a lightweight overlay. Updating them must
    // not invalidate or upload the (potentially very large) base body mesh.
    void set_transient_dimensions(
        std::vector<zima::kernel::ViewerDimension> dimensions);
    [[nodiscard]] std::size_t base_mesh_revision() const;
    [[nodiscard]] std::size_t reference_mesh_build_count() const;
    // Active Sketch input points are deliberately separate from model points:
    // they are transient, non-pickable and always rendered in inference orange.
    void set_transient_points(std::vector<zima::kernel::Vec3> points);
    [[nodiscard]] const std::vector<zima::kernel::Vec3>& transient_points() const;
    // Passive native draft geometry retains ordinary point roles and colours.
    void set_transient_model_points(std::vector<kernel::ViewerPoint> points);
    [[nodiscard]] const std::vector<kernel::ViewerPoint>& transient_model_points() const;
    // Command-owned points participate in the same hover/click candidate list.
    void set_command_snap_points(std::vector<zima::kernel::ViewerPoint> points, bool visible = false,
        std::map<EdgeKey, QColor> colors = {});
    // Evaluate cursor-dependent draft points before the common picker runs.
    // The resulting packet also supplies candidate_point() on confirmation.
    void set_command_snap_point_provider(std::function<std::vector<kernel::ViewerPoint>(
        const kernel::Vec3&,const kernel::Vec3&)> provider);
    void set_transient_labels(std::vector<std::pair<zima::kernel::Vec3,
        std::string>> labels);
    [[nodiscard]] const std::vector<std::pair<kernel::Vec3,std::string>>& transient_labels() const;
    // Command-owned purple labels.  They are not model candidates and can
    // only consume a left double-click while their explicit callback exists.
    void set_interactive_labels(std::vector<InteractiveLabel> labels,
        std::function<bool(const std::string&,const QPoint&)> double_click = {},
        bool scene_coordinates = false);
    bool activate_interactive_label(const std::string& key,const QPoint& global_position);
    [[nodiscard]] const std::vector<InteractiveLabel>& interactive_labels() const;
    [[nodiscard]] std::optional<QPoint> interactive_label_position(
        const std::string& key) const;
    // Sketch placement cursor: white in free space, orange when a persisted
    // candidate or inference will create a relation on confirmation.
    void set_sketch_cursor(std::optional<zima::kernel::Vec3> point,
        bool snapped = false, std::string relation_label = {});
    void set_extent_manipulator(std::optional<ExtentManipulator> manipulator);
    void set_extent_manipulators(std::vector<ExtentManipulator> manipulators);
    [[nodiscard]] const std::vector<ExtentManipulator>& extent_manipulators() const;
    void set_operation_direction_indicator(
        std::optional<OperationDirectionIndicator> indicator);
    void set_operation_direction_indicators(
        std::vector<OperationDirectionIndicator> indicators);
    [[nodiscard]] const std::vector<OperationDirectionIndicator>&
        operation_direction_indicators() const;
    void set_extent_manipulator_callbacks(
        std::function<void(const std::string&)> begin,
        std::function<void(const std::string&, double)> update,
        std::function<void()> end);
    // Per-edge highlight priority state, mirroring the Python widget's
    // frozenset-based bookkeeping (zima_cad/viewer.py _edge_display_color /
    // _edge_is_highlighted). Highest priority first: selected > object
    // overlay > hovered > feature preview > color override > base color.
    void set_edge_treatment_selection_edges(std::set<EdgeKey> edges);
    void set_feature_hover_edges(std::set<EdgeKey> edges);
    void set_feature_selected_edges(std::set<EdgeKey> edges);
    // Fillet/Chamfer presentation addresses exact occurrences in the current
    // display mesh. Several result edges may legitimately share one stable
    // model reference, so EdgeKey is not a unique rendering identity here.
    void set_feature_hover_edge_indices(std::set<std::size_t> edges);
    void set_feature_selected_edge_indices(std::set<std::size_t> edges);
    void set_feature_preview_owners(std::set<std::string> owner_ids);
    void set_sketch_relation_highlights(std::set<EdgeKey> references);
    void set_constraint_reference_highlights(
        std::set<std::string> owner_ids, std::set<EdgeKey> edges);
    void remember_reference_face(const ViewerCandidate& candidate);
    void set_assembly_reference_edges(std::set<EdgeKey> edges);
    void set_selected_container_contents(std::set<std::string> owner_ids);
    void set_object_overlay_main_edges(std::set<EdgeKey> edges);
    void set_edge_color_override(std::optional<QColor> color);
    void set_body_surface_styles(zima::kernel::SurfaceStyle base,
        std::map<std::string,zima::kernel::SurfaceStyle> instances = {},
        std::map<std::string,zima::kernel::SurfaceStyle> owners = {},
        std::map<std::string,zima::kernel::SurfaceStyle> faces = {});
    // Appearance command only: offer final faces without changing reference ownership.
    void set_result_face_selection(bool enabled);
    // Sketch external references select persisted source faces, including
    // regions removed from the displayed result by later body operations.
    void set_original_face_selection(bool enabled);
    // Command-only selection of original solid containers. Faces/edges keep
    // their normal reference contract; ordinary selection remains leaf-first.
    void set_original_container_selection(bool enabled);
    void set_inspected_faces(std::vector<ViewerCandidate> faces);
    void set_body_surface_colors(QColor default_color,
        std::map<std::string, QColor> instance_colors = {},
        std::map<std::string, QColor> face_colors = {});
    // Transient analysis presentation; never changes mesh/reference identity.
    // Empty values clear it. Publishing a different scene also clears it.
    // A solved mesh can occupy one contiguous part of an Assembly scene.
    // Fields, displacements and ResultHit indices remain local to that range;
    // surrounding geometry retains ordinary material, depth and picking rules.
    struct ResultMeshRange {
        std::size_t first_triangle{},triangle_count{},first_vertex{},vertex_count{};
        bool operator==(const ResultMeshRange&) const = default;
    };
    void set_result_mesh_range(ResultMeshRange);
    [[nodiscard]] ResultMeshRange result_mesh_range() const;
    void set_triangle_scalar_field(std::vector<double> values,QString label={},double minimum=0,double maximum=0);
    [[nodiscard]] const std::vector<double>& triangle_scalar_field() const;
    // Analysis-only deformation of the already solved mesh (base positions
    // include one displacement). Animation updates a uniform, never the mesh.
    struct ResultMarker { kernel::Vec3 position,displacement; QString label; };
    struct ResultPatch { std::array<std::uint32_t,3> nodes; double value; };
    void set_result_patches(std::vector<ResultPatch>);
    [[nodiscard]] std::size_t result_patch_count() const;
    struct ResultHit { std::size_t triangle{},node{}; kernel::Vec3 position; };
    void set_result_displacements(std::vector<kernel::Vec3>);
    void set_result_deformation(double factor,bool original);
    [[nodiscard]] double result_deformation_factor() const;
    [[nodiscard]] std::optional<ResultHit> result_hit_at(const QPointF&) const;
    void set_result_probe(std::function<void(const ResultHit&)>);
    void set_result_markers(std::vector<ResultMarker>);
    [[nodiscard]] const std::vector<ResultMarker>& result_markers() const;
    void set_result_caption(QString);
    [[nodiscard]] std::optional<ViewerCandidate> confirmed_candidate() const;
    [[nodiscard]] std::optional<ViewerCandidate> hovered_candidate() const;
    // Candidate selected from the current ordered offer list, even while an
    // older confirmed candidate still exists. Command world-click handlers
    // use this during LMB press, before ordinary confirmation runs.
    [[nodiscard]] std::optional<ViewerCandidate> offered_candidate() const;
    [[nodiscard]] std::vector<ViewerCandidate> selection_candidates_at(
        const QPointF& position) const;
    [[nodiscard]] std::optional<zima::kernel::ViewerEdge> candidate_edge(
        const ViewerCandidate& candidate) const;
    // Returns an already-calculated display edge by its stable ZIMA identity.
    // Used by lightweight analytical previews; it never reconstructs OCCT
    // topology or changes the common picking candidate list.
    [[nodiscard]] std::optional<zima::kernel::ViewerEdge> display_edge(
        const zima::kernel::EdgeReference& reference) const;
    // One persisted edge may have several visible calculated fragments after
    // a Boolean. Fillet/Chamfer previews must cover every exact occurrence.
    [[nodiscard]] std::vector<zima::kernel::ViewerEdge> display_edges(
        const zima::kernel::EdgeReference& reference) const;
    [[nodiscard]] std::optional<zima::kernel::ViewerPoint> candidate_point(
        const ViewerCandidate& candidate) const;
    [[nodiscard]] std::optional<zima::kernel::ViewerAxis> candidate_axis(
        const ViewerCandidate& candidate) const;
    [[nodiscard]] std::vector<zima::kernel::EdgeReference> tangent_edge_route(
        const ViewerCandidate& seed) const;
    [[nodiscard]] std::set<std::size_t> edge_treatment_boundary_edge_indices(
        const std::string& owner_id,
        const std::string& instance_path = {}) const;
    // Outward unit normal of a Face candidate's triangle, in the same
    // document-space coordinates as candidate_edge/candidate_point. Used by
    // the perpendicular-to-face ("Pohled kolmo") view orientation command.
    [[nodiscard]] std::optional<zima::kernel::Vec3> candidate_face_normal(
        const ViewerCandidate& candidate) const;
    [[nodiscard]] std::vector<zima::kernel::Vec3> candidate_face_triangles(
        const ViewerCandidate& candidate) const;
    [[nodiscard]] double world_tolerance_for_pixels(double pixels) const;
    // World length parallel to the screen at the anchor's depth, in logical pixels.
    [[nodiscard]] double world_length_for_pixels_at(kernel::Vec3 anchor,double pixels) const;

protected:
    bool event(QEvent*) override;
    void initializeGL() override;
    void resizeGL(int width, int height) override;
    void paintGL() override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    void paint_transient_screen_icons(QPainter&) const;
    void finish_motion_control(bool cancel);
    [[nodiscard]] std::optional<QPointF> project_motion_control_point(kernel::Vec3) const;
    std::optional<kernel::AnnotationStroke> symbol_handle_annotation() const;
    [[nodiscard]] std::optional<std::string> interactive_label_at(
        const QPointF& position) const;
    void update_annotation_presentation() const;
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::unique_ptr<Impl> retained_scene_;
    std::unique_ptr<Impl> pending_scene_;
    std::string retained_scene_key_, pending_scene_key_;
    std::size_t pending_scene_revision_{};
    bool retained_upload_borrowed_{};
    void park_retained_scene();
    void apply_prepared_occurrence_translation(kernel::Vec3 displacement);
    void retire_scene(std::unique_ptr<Impl> scene);
    std::function<std::optional<bool>(const zima::kernel::EdgeReference&)> dimension_lock_query_;
    void upload_mesh();
    void upload_rigid_motion();
    void paint_motion_control(QPainter& painter) const;
    [[nodiscard]] std::vector<ViewerCandidate> selection_candidates_at_impl(
        const QPointF& position, bool first_only, bool* complete = nullptr) const;
    void update_candidates(const QPointF& position, bool complete = false);
    void notify_confirmation(Qt::KeyboardModifiers modifiers = Qt::NoModifier);
    void animate_orientation_to(const QQuaternion& target, bool preserve_pan = false, int duration_ms = 850);
    // Animates a full camera-state restore (orientation, pan, zoom),
    // matching Python's animate_camera_state used to restore custom saved
    // "Pohled kolmo" views (as opposed to animate_orientation_to, which only
    // handles the 7 built-in standard/normal views and eases pan to zero).

};

}  // namespace zima::viewer
