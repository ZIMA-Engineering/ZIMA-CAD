#include <zima/viewer/result_palette.hpp>
#include <zima/kernel/figure_display.hpp>
#include "render_marker_presentation.hpp"
#include <zima/kernel/placement_route.hpp>
#include <span>
#include <zima/kernel/edge_midpoint_reference.hpp>
#include <zima/viewer/assembly_midpoints.hpp>
#include <zima/kernel/appearance_resolution.hpp>
#include <zima/viewer/sweep_axis_route.hpp>
#include <zima/kernel/transition_edge_display.hpp>
#include <zima/kernel/axis_display.hpp>
#include <zima/kernel/feature_side_identity.hpp>
#include <zima/kernel/state_display.hpp>
#include <zima/kernel/solid_state_ancestry.hpp>
#include "../../../common/datum_display.hpp"
#include "../../../common/interaction_colors.hpp"
#include <zima/kernel/tangent_edge_route.hpp>
#include "../../../common/technical_font.hpp"
#include <zima/viewer/dimension_presentation.hpp>
#include <zima/kernel/annotation_layout.hpp>
#include <zima/viewer/fem_symbol.hpp>
#include <zima/viewer/dimension_text_layer.hpp>
#include <QApplication>
#include <QHelpEvent>
#include <QToolTip>
#include <zima/viewer/view_theme.hpp>
#include <zima/viewer/annotation_arrow.hpp>
#include <zima/viewer/infinite_line.hpp>
#include <zima/viewer/sketch_hv.hpp>
#include <zima/viewer/sketch_pick_priority.hpp>
#include <QTimer>
#include <QOpenGLPaintDevice>
#include <zima/viewer/mesh_view.hpp>
#include <zima/kernel/surface_results.hpp>
#include <zima/viewer/embedded_image.hpp>
#include <zima/viewer/picking.hpp>
#include <zima/viewer/reference_face_packet.hpp>
#include "command_reference_layer.hpp"
#include <zima/viewer/feature_ownership.hpp>
#include <zima/viewer/shading.hpp>
#include <zima/viewer/shading_prefix.hpp>
#include <zima/viewer/assembly_shading.hpp>
#include <zima/viewer/face_triangle_index.hpp>
#include <cstring>
#include <zima/viewer/silhouette.hpp>

#include <QMatrix4x4>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QScopedValueRollback>
#include <QFontMetricsF>
#include <QOpenGLBuffer>
#include <QOpenGLShaderProgram>
#include <QOpenGLTexture>
#include <QOpenGLPixelTransferOptions>
#include <zima/kernel/surface_texture.hpp>
#include <QOpenGLVertexArrayObject>
#include <QPainter>
#include <QPainterPath>
#include <QDebug>
#include <QRectF>
#include <QQuaternion>
#include <QEasingCurve>
#include <QVariantAnimation>
#include <QVector3D>
#include <QVector4D>
#include <QWheelEvent>
#include <QElapsedTimer>
#include <QCryptographicHash>
#include <QThreadPool>
#include <cstdio>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <iterator>
#include <future>
#include <thread>
#include <limits>
#include <map>
#include <optional>
#include <numbers>
#include <set>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace zima::viewer {

namespace {

struct RetiredViewerGeometry {
    zima::kernel::ViewerMesh display;
    std::optional<zima::kernel::ViewerMesh> surface_source;
    zima::kernel::ViewerMesh persisted_references;
    zima::kernel::ViewerMesh sheet_container_pick;
    zima::kernel::ViewerMesh sketch_interaction;
    std::optional<zima::viewer::PickingIndex> display_index;
    std::optional<zima::viewer::PickingIndex> reference_index;
    std::optional<zima::viewer::PickingIndex> sheet_index;
};

bool has_viewer_storage(const zima::kernel::ViewerMesh& mesh) {
    return !mesh.vertices.empty() || !mesh.triangles.empty() ||
        !mesh.triangle_references.empty() || !mesh.edges.empty() ||
        !mesh.points.empty() || !mesh.axes.empty() ||
        !mesh.dimensions.empty() || !mesh.constraint_markers.empty() ||
        !mesh.images.empty() || !mesh.annotation_frames.empty() ||
        !mesh.original_references.vertices.empty() ||
        !mesh.original_references.triangles.empty() ||
        !mesh.original_references.edges.empty() ||
        !mesh.original_references.points.empty() ||
        !mesh.original_references.axes.empty();
}

class RelationMarkLayer final : public QWidget {
public:
    std::vector<DimensionTextLabel> labels;
    explicit RelationMarkLayer(QWidget* parent):QWidget(parent) {
        setObjectName("relationMarkLayer");setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);painter.setRenderHint(QPainter::TextAntialiasing);
        for(const auto& label:labels) {
            painter.save();painter.translate(label.baseline);painter.rotate(label.angle);
            painter.setFont(label.font);painter.setPen(label.color);
            painter.drawText(QPointF(-QFontMetricsF(label.font).horizontalAdvance("fx "),0),"fx");painter.restore();
        }
    }
};

bool is_sketch_wire_edge(const zima::kernel::ViewerEdge& edge) {
    const auto& key = edge.reference.semantic_key;
    return key.starts_with("segment:") || key.starts_with("trim_piece:") ||
        key.starts_with("circle:") || key.starts_with("arc:") ||
        key.starts_with("corner_radius:") || key.starts_with("ellipse:") ||
        key.starts_with("elliptical_arc:") || key.starts_with("bspline:") ||
        key.starts_with("text:") || key.starts_with("external_edge:") ||
        key.starts_with("external_axis:") || key.starts_with("external_face:") ||
        key.starts_with("repeat_region:") || key.starts_with("symbol:");
}

bool is_projection_wire_edge(const zima::kernel::ViewerEdge& edge) {
    const auto& key=edge.reference.semantic_key;
    return key.starts_with("projection:curve:")||key.starts_with("projection:preview:")||
        (edge.overlay&&(key.starts_with("wrap:sketch:")||key.starts_with("wrap:preview:")));
}

bool is_fem_wire_edge(const zima::kernel::ViewerEdge& edge) {
    return edge.reference.semantic_key.starts_with("fem:mark:")||
        edge.reference.semantic_key.starts_with("fem:region:");
}

template<class Project> void paint_normal_text(QPainter& painter,
    const std::vector<zima::kernel::ViewerEdge>& edges,
    const std::vector<std::size_t>& text_edges,
    const std::vector<zima::kernel::ViewerEdge>& preview,Project project,bool visible,bool symbols_visible) {
    const auto foreground=view_theme(qApp->palette()).foreground;
    std::map<zima::viewer::EdgeKey,std::pair<QPainterPath,QColor>> paths;
    const auto append=[&](const auto& edge,bool transient) {
        if(edge.filled_text && !edge.points.empty()) {
            if(!transient && !(edge.reference.semantic_key.starts_with("symbol:")?symbols_visible:visible))return;
            auto& [path,color]=paths[zima::viewer::edge_key(edge.reference)];
            path.setFillRule(Qt::OddEvenFill);path.moveTo(project(edge.points.front()));
            for(std::size_t i=1;i<edge.points.size();++i)path.lineTo(project(edge.points[i]));
            path.closeSubpath();
            const auto& key=edge.reference.semantic_key;
            color=transient?interaction::selected:!edge.color.empty()?QColor(QString::fromStdString(edge.color)):
                key.ends_with(":red")?QColor(255,0,0):key.ends_with(":yellow")?QColor(245,205,80):key.ends_with(":white")?QColor(255,255,255):QColor(77,216,17);
        }
    };
    for(const auto index:text_edges)append(edges[index],false);
    for(const auto& edge:preview)append(edge,true);
    for(const auto& [key,item]:paths)painter.fillPath(item.first,item.second==QColor(Qt::white)?foreground:item.second);
}


constexpr float kPerspectiveFieldOfViewDegrees = 45.0F;

QQuaternion default_camera_orientation() {
    return QQuaternion::fromAxisAndAngle(1.0F, 0.0F, 0.0F, -45.0F) *
        QQuaternion::fromAxisAndAngle(0.0F, 0.0F, 1.0F, 215.264F);
}

bool is_screen_constant_plane(const std::string& semantic_key) {
    return semantic_key == "border" || semantic_key == "plane:end" ||
        semantic_key.starts_with("origin:plane:");
}

void draw_circular_marker(QPainter& painter, const QPointF& center,
    const QColor& color, double radius = 4.5) {
    QPolygonF polygon;
    constexpr int segments = 32;
    polygon.reserve(segments);
    for (int segment = 0; segment < segments; ++segment) {
        const double angle = 2.0 * std::numbers::pi * segment / segments;
        polygon.push_back(center + QPointF(
            std::cos(angle) * radius, std::sin(angle) * radius));
    }
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawPolygon(polygon);
}

void draw_external_reference_cross(QPainter& painter,const QPointF& center,
    const QColor& color,double radius=5.25,double width=2.0) {
    painter.setPen(QPen(color,width,Qt::SolidLine,Qt::RoundCap));
    painter.setBrush(Qt::NoBrush);
    painter.drawLine(center+QPointF(-radius,-radius),
        center+QPointF(radius,radius));
    painter.drawLine(center+QPointF(-radius,radius),
        center+QPointF(radius,-radius));
}

}  // namespace

struct MeshView::Impl {
    RelationMarkLayer* relation_marks{};
    std::map<std::pair<std::string,std::string>,std::string> dimension_relations;
    zima::kernel::ViewerMesh mesh;
    std::optional<zima::kernel::ViewerMesh> surface_source_mesh;
    bool show_surfaces{true};
    // Picking traverses this compact view on every pointer move. Build it once
    // when the scene changes instead of copying all persisted geometry for
    // every hover sample.
    zima::kernel::ViewerMesh persisted_reference_mesh;
    std::optional<CommandReferenceLayer> command_references;
    void clear_command_references() {
        if(!command_references)return;
        rigid_translation_preview.reset();
        command_references->truncate(mesh.original_references);command_references.reset();
        candidates.clear();has_candidates_position=false;confirmed_candidate.reset();
        face_boundaries.clear();++picker_overlay_revision;
    }
    struct ScaledReferenceHelper {
        std::size_t source_edge,target;
        kernel::Vec3 center;
    };
    std::vector<ScaledReferenceHelper> scaled_reference_edges,scaled_reference_faces;
    std::vector<std::size_t> scaled_reference_axes;
    std::optional<double> reference_helper_scale;
    bool reference_has_local_display_faces{};
    std::size_t reference_mesh_build_count{};
    // Pick-only authored sheet regions. Later coplanar Boolean merging keeps
    // the oldest face identity, so these source skins preserve which Flat or
    // Bend produced a visible area without changing topology or rendering it.
    zima::kernel::ViewerMesh sheet_container_pick_mesh;
    std::optional<PickingIndex> display_picking_index;
    std::optional<PickingIndex> reference_picking_index;
    std::optional<PickingMetadata> picking_metadata;
    std::optional<PickingIndex> sheet_container_picking_index;
    struct FaceBoundarySegment {
        kernel::Vec3 first,second;
        std::size_t uses{};
        std::array<QVector3D,2> normals{};
    };
    std::size_t picker_overlay_revision{};
    FaceTriangleIndex display_face_triangles,original_face_triangles;
    std::map<std::tuple<CandidateGeometry,CandidateKind,EdgeKey>,std::vector<FaceBoundarySegment>> face_boundaries;
    std::map<std::pair<std::string, std::string>, std::vector<std::size_t>>
        original_container_edge_indices;
    std::map<std::pair<std::string, std::string>, std::vector<std::size_t>>
        edge_treatment_boundary_edge_indices;
    // Active Sketcher picking never needs to traverse the displayed result
    // body's faces/edges. Keep a tiny owner-filtered packet with maps back to
    // the base mesh so candidate identities remain unchanged.
    zima::kernel::ViewerMesh sketch_interaction_mesh;
    bool sketch_interaction_covers_annotations{};
    std::vector<std::size_t> sketch_edge_indices;
    std::vector<std::size_t> sketch_point_indices;
    std::vector<std::size_t> sketch_axis_indices;
    std::vector<std::size_t> sketch_dimension_indices;
    std::vector<std::size_t> sketch_constraint_indices;
    QOpenGLShaderProgram program;
    QOpenGLShaderProgram decal_program;
    struct Decal {QOpenGLBuffer vertices{QOpenGLBuffer::VertexBuffer};std::unique_ptr<QOpenGLTexture> texture;GLsizei count{};float opacity{1};std::string instance_path;};
    std::vector<std::unique_ptr<Decal>> decals;
    bool decals_dirty{true};
    QOpenGLBuffer vertices{QOpenGLBuffer::VertexBuffer};
    QOpenGLBuffer transparent_triangles{QOpenGLBuffer::IndexBuffer};
    QOpenGLBuffer scalar_colors{QOpenGLBuffer::VertexBuffer};
    std::vector<double> scalar_values;
    std::optional<MeshView::ResultMeshRange> result_range;
    QString scalar_label;
    double scalar_minimum{},scalar_maximum{};
    bool scalar_colors_dirty{};
    std::vector<kernel::Vec3> result_displacements;
    kernel::ModelEnvelope result_base_bounds,result_vector_bounds,result_display_bounds;
    std::vector<MeshView::ResultMarker> result_markers;
    std::vector<MeshView::ResultPatch> result_patches;
    std::vector<std::pair<std::uint32_t,std::uint32_t>> result_patch_border;
    QString result_caption;
    std::function<void(const MeshView::ResultHit&)> result_probe;
    double result_factor{1};
    bool result_original{},result_dirty{},result_wire_dirty{true};
    QOpenGLBuffer result_vectors{QOpenGLBuffer::VertexBuffer};
    QOpenGLBuffer result_wire{QOpenGLBuffer::IndexBuffer};
    QOpenGLBuffer lines{QOpenGLBuffer::VertexBuffer};
    QOpenGLBuffer selected_source_lines{QOpenGLBuffer::VertexBuffer};
    using SourceWireKey=std::tuple<std::string,std::string,std::size_t>;
    std::optional<SourceWireKey> selected_source_key;
    // Retain the exact authored packet together with its GPU batch. Ordinary
    // repaint/navigation must not ask an Assembly or Part document to publish
    // the same preview again merely to reconstruct the CPU-side Sketch stroke
    // and point-marker inputs.
    std::vector<kernel::ViewerEdge> selected_source_wire;
    std::size_t inspection_wire_revision{};
    GLsizei selected_source_vertex_count{};
    bool selected_source_native_sketch{};
    std::vector<float> selected_source_data;
    // A sheet-state result remains a separate calculated presentation from
    // the authored preview above.  These ranges point into the already
    // uploaded display-line buffer, so revealing the corresponding developed
    // material never calculates or uploads a second copy of result geometry.
    using SheetStateWireKey=std::pair<std::string,std::string>;
    std::optional<SheetStateWireKey> selected_sheet_state_key;
    std::vector<std::pair<GLint,GLsizei>> selected_sheet_state_ranges;
    GLsizei selected_sheet_state_vertex_count{};
    QOpenGLBuffer silhouette{QOpenGLBuffer::VertexBuffer};
    QOpenGLVertexArrayObject vertex_array;
    std::vector<std::pair<GLint, GLsizei>> line_ranges;
    // Index in mesh.edges for every line_ranges entry. Read colour and
    // identity from that owned packet instead of duplicating every edge's
    // coordinates and strings. Refresh these indices on packet replacement,
    // including equal-upload replacements whose overlay slots may differ.
    // A stable topology reference is not a unique identity after an edge split.
    std::vector<std::size_t> line_mesh_edge_indices;
    std::vector<std::size_t> display_helper_line_indices;
    static bool is_display_helper_line(const kernel::ViewerEdge& edge) {
        const auto& key=edge.reference.semantic_key;
        return (!edge.reference.valid()&&!edge.color.empty())||key.starts_with("render:marker:")||
            key.starts_with("hole:cosmetic-thread:")||key.starts_with("thread:wire:");
    }
    GLsizei line_vertex_count{};
    // Private command context uses the ordinary model-wire GL pass, but its
    // small buffer never replaces the immutable material edge publication.
    QOpenGLBuffer editing_sketch_lines{QOpenGLBuffer::VertexBuffer};
    std::size_t editing_sketch_wire_generation{},uploaded_editing_sketch_wire_generation{};
    // Candidate internal triangulation edges eligible to become silhouettes
    // (shared by exactly two triangles of the same owning face, not already
    // a real topological edge). Rebuilt only when the mesh changes; the
    // visible segments are re-selected only when that mesh or the exact
    // camera direction changes. The completed line buffer survives repaint,
    // highlighting, pan and zoom.
    struct SilhouetteCandidate {
        QVector3D first;
        QVector3D second;
        QVector3D normal_a;
        QVector3D normal_b;
        bool smooth_face{};
        std::size_t source_triangle{};
        bool operator==(const SilhouetteCandidate&)const=default;
    };
    std::vector<SilhouetteCandidate> silhouette_candidates;
    std::vector<std::size_t> faceted_silhouette_indices;
    std::vector<float> silhouette_data;
    std::vector<SmoothSilhouetteTriangle> smooth_silhouette_triangles;
    AssemblyShading assembly_shading;
    std::vector<SmoothSilhouetteBlock> smooth_silhouette_blocks;
    struct SilhouetteSource {
        std::size_t first_triangle{},second_triangle{},first_side{};
        std::size_t first_address{},second_address{},face_key{};
    };
    struct SilhouetteConnectivity {
        bool faceted_only{};
        std::vector<std::size_t> vertex_addresses;
        std::vector<std::uint32_t> triangles;
        std::vector<std::pair<std::size_t,std::string>> face_runs;
        std::map<std::string,std::vector<std::pair<std::size_t,std::size_t>>,std::less<>> topology;
        std::vector<std::string> face_keys;
        // All exactly paired triangle sides, including those currently hidden
        // by a topological edge. Recheck that exclusion against each upload.
        std::vector<SilhouetteSource> sources;
    };
    std::optional<SilhouetteConnectivity> silhouette_connectivity;
    std::optional<SilhouetteConnectivity> previous_silhouette_connectivity;
    struct RigidTranslationPreview {
        struct TopologySeparation {
            using Point=std::array<double,3>;
            using Segment=std::pair<Point,Point>;
            struct Hash {
                std::size_t operator()(const Segment& segment) const {
                    std::size_t hash=0;
                    for(const auto& point:{segment.first,segment.second})for(const double value:point)
                        hash^=std::hash<double>{}(value)+0x9e3779b9+(hash<<6)+(hash>>2);
                    return hash;
                }
            };
            std::unordered_set<Segment,Hash> stationary;
            std::vector<std::pair<kernel::Vec3,kernel::Vec3>> moving;
            static Segment key(kernel::Vec3 first,kernel::Vec3 second) {
                // Exactly the ordinary silhouette topology's rounding/order.
                const auto rounded=[](kernel::Vec3 p)->Point {
                    return {std::round(p.x*1e7)/1e7,std::round(p.y*1e7)/1e7,std::round(p.z*1e7)/1e7};
                };
                auto a=rounded(first),b=rounded(second);if(b<a)std::swap(a,b);
                return {a,b};
            }
            bool separated(kernel::Vec3 displacement) const {
                const auto shift=[&](kernel::Vec3 p) {
                    if(displacement.x==0&&displacement.y==0&&displacement.z==0)return p;
                    return kernel::Vec3{p.x+displacement.x,p.y+displacement.y,p.z+displacement.z};
                };
                return std::ranges::none_of(moving,[&](const auto& segment) {
                    return stationary.contains(key(shift(segment.first),shift(segment.second)));
                });
            }
        };
        std::string path;
        std::size_t serial{},publication{};
        std::array<std::size_t,2> vertex_count{},following_vertices{};
        kernel::Vec3 displacement;
        std::vector<std::pair<kernel::Vec3*,kernel::Vec3>> points;
        std::vector<std::pair<QVector3D,QVector3D>> silhouette_points;
        std::vector<float> triangles,lines;
        std::vector<std::size_t> moving_lines;
        std::vector<std::pair<std::size_t,std::size_t>> triangle_ranges,line_ranges;
        std::vector<TopologySeparation> topology_separations;
    };
    std::optional<RigidTranslationPreview> rigid_translation_preview;
    struct RigidMotion {
        std::vector<std::string> paths;
        // Slot zero is stationary context. Native occurrence identity, not a
        // source object ID, determines the slot for every retained draw vertex.
        std::vector<kernel::RigidTransform> poses;
        std::vector<std::size_t> triangles;
        std::vector<kernel::ModelEnvelope> source_bounds;
        // In combined motion, bounds of material outside the deforming region
        // remain reusable. The region may span several distinct occurrences.
        std::vector<kernel::ModelEnvelope> stationary_source_bounds;
        kernel::ModelEnvelope bounds;
        QOpenGLBuffer triangle_slots{QOpenGLBuffer::VertexBuffer},line_slots{QOpenGLBuffer::VertexBuffer};
        std::unique_ptr<QOpenGLTexture> texture;
        std::vector<std::array<float,16>> uploaded;
        struct SmoothGroup {std::size_t slot;std::vector<SmoothSilhouetteBlock> blocks;};
        std::vector<SmoothGroup> smooth_groups;
        bool resume_selection{};
        std::size_t slot(std::string_view path) const {
            for(std::size_t i=0;i<paths.size();++i)if(path.starts_with(paths[i]))return i+1;
            return 0;
        }
        kernel::Vec3 point(std::size_t triangle,kernel::Vec3 p)const{return poses[triangles[triangle]].point(p);}
        QVector3D direction(std::size_t triangle,QVector3D d)const {
            const auto v=poses[triangles[triangle]].inverse_direction({d.x(),d.y(),d.z()});return {float(v.x),float(v.y),float(v.z)};
        }
    };
    std::unique_ptr<RigidMotion> rigid_motion;
    struct Deformation {
        MeshView::DeformationRange range;
        kernel::ViewerMesh nominal;
        kernel::ModelEnvelope stationary_bounds;
        std::vector<std::pair<std::size_t,std::size_t>> lines,smooth;
        std::vector<std::size_t> blocks;
        bool resume_selection{};
    };
    std::unique_ptr<Deformation> deformation;
    std::size_t rigid_translation_sequence{};
    // A rigid translation can restore its exact initial coordinates from the
    // prepared point records. This token owns no second mesh or GL allocation.
    std::size_t retained_translation_serial{};
    kernel::Vec3 retained_translation_displacement;
    std::set<std::pair<std::string,std::string>> curve3d_point_owners;
    // Profile-centroid labels are presentation owned by the Feature's Text
    // switch.  The calculated axis/path stays unchanged; these two indices
    // connect its real endpoint ancestry to the already published Feature
    // marker without asking the kernel to calculate anything.
    std::set<std::pair<std::string,std::string>> profile_text_owners;
    std::set<EdgeKey> profile_centroid_text_axes;
    std::map<std::pair<std::string,std::string>,std::pair<ReferenceVisibility,EdgeKey>> marker_parents;
    std::optional<std::array<float, 3>> silhouette_view_direction;
    GLsizei silhouette_vertex_count{};
    std::vector<std::size_t> silhouette_source_triangles;
    std::optional<EdgeKey> silhouette_color_key;
    std::vector<std::pair<GLint,GLsizei>> silhouette_highlight_ranges;
    std::vector<CandidateKind> allowed_kinds{CandidateKind::Container};
    std::optional<std::vector<CandidateKind>> suspended_selection_kinds;
    SelectionFilter selection_filter{SelectionFilter::All};
    bool visible_reference_selection{};
    bool visible_reference_faces_first{};
    bool placement_reference_selection{};
    bool sketch_reference_entry{};
    std::function<bool(const ViewerCandidate&)> candidate_filter;
    bool offer_result_faces{};
    bool offer_original_faces{};
    bool offer_original_containers{};
    bool advance_selection_on_hover{true};
    bool offer_placement_routes{};
    bool offer_placement_midpoints{};
    std::map<std::pair<std::string,std::string>,bool> sketch_hv_mapping;
    std::function<void()> sketch_hv_changed;
    bool sketch_hv_notification_pending{};
    std::vector<ThreadPickBand> thread_bands;
    std::function<int(const ViewerCandidate&)> candidate_priority;
    std::function<std::optional<ContainerSelectionGroup>(const ViewerCandidate&)> container_selection_parent;
    std::vector<ViewerCandidate> candidates;
    // Position at which `candidates` was last (re)computed. RMB cycling
    // reuses the list as-is instead of forcing a redundant recompute when the
    // pointer is still within picking tolerance of this position, so the
    // first RMB press after a stationary hover advances the cycle instead of
    // merely re-stabilizing an already-correct list.
    QPointF candidates_position;
    bool has_candidates_position{};
    bool candidates_complete{true};
    std::size_t active_candidate{};
    std::optional<ViewerCandidate> confirmed_candidate;
    std::optional<ViewerCandidate> component_candidate;
    std::set<std::size_t> component_edge_indices;
    std::vector<zima::kernel::ViewerEdge> component_wire;
    std::string selected_container_origin_id;
    std::function<void(const ViewerCandidate&)> confirmation_callback;
    Qt::KeyboardModifiers confirmation_modifiers{Qt::NoModifier};
    std::function<void()> empty_confirmation_callback;
    std::function<void(const ViewerCandidate&)> double_confirmation_callback;
    std::function<bool(const ViewerCandidate&, const zima::kernel::Vec3&,
        const zima::kernel::Vec3&)> drag_begin_callback;
    std::function<void(const zima::kernel::Vec3&, const zima::kernel::Vec3&)>
        drag_update_callback;
    std::function<void()> drag_end_callback;
    bool drag_active{};
    std::optional<ViewerCandidate> pending_dimension_drag;
    QPointF dimension_drag_press_position;
    std::function<void(const ViewerCandidate&, const QPoint&)> context_menu_callback;
    std::function<bool(const zima::kernel::Vec3&, const zima::kernel::Vec3&)>
        world_click_callback;
    std::function<void(const zima::kernel::Vec3&, const zima::kernel::Vec3&)>
        world_pointer_callback;
    std::function<bool(
        const std::optional<ViewerCandidate>&,
        const zima::kernel::Vec3&, const zima::kernel::Vec3&)>
        command_gesture_begin_callback;
    std::function<void(const zima::kernel::Vec3&, const zima::kernel::Vec3&)>
        command_gesture_update_callback;
    std::function<void()> command_gesture_end_callback;
    bool command_gesture_active{};
    std::function<bool()> short_middle_click_callback;
    std::function<bool()> double_middle_click_callback;
    bool sketch_box_selection_enabled{};
    std::optional<QPointF> sketch_box_start;
    std::optional<QPointF> sketch_box_end;
    std::function<void(std::vector<ViewerCandidate>, bool)>
        sketch_box_selection_callback;
    std::vector<ViewerCandidate> sketch_box_selected_candidates;
    std::function<bool()> dimension_placement_cycle_callback;
    std::function<bool()> empty_right_click_callback;
    std::function<bool(const ViewerCandidate&)>
        single_candidate_right_click_callback;
    std::function<bool(const ViewerCandidate&, std::size_t, std::size_t)>
        candidate_right_click_callback;
    bool middle_dragged{};
    bool middle_double_clicked{};
    QPoint middle_press_position;
    bool cursor_orbit_enabled{};
    std::optional<QVector3D> middle_orbit_pivot;
    std::vector<zima::kernel::ViewerEdge> transient_edges;
    std::vector<TransientScreenIcon> transient_screen_icons;
    zima::kernel::ViewerMesh transient_context_mesh;
    zima::kernel::ViewerMesh document_origin_context;
    zima::kernel::ViewerMesh read_only_profile_context;
    std::vector<zima::kernel::ViewerDimension> transient_dimensions;
    std::vector<zima::kernel::ViewerPoint> command_snap_points;
    std::map<EdgeKey,QColor> command_snap_point_colors;
    std::function<std::vector<kernel::ViewerPoint>(const kernel::Vec3&,const kernel::Vec3&)> command_snap_point_provider;
    bool command_snap_points_visible{};
    std::vector<zima::kernel::Vec3> transient_points;
    std::vector<kernel::ViewerPoint> transient_model_points;
    std::vector<std::pair<zima::kernel::Vec3, std::string>> transient_labels;
    std::vector<InteractiveLabel> interactive_labels;
    std::function<bool(const std::string&,const QPoint&)>
        interactive_label_double_click;
    std::string hovered_interactive_label_key;
    std::optional<zima::kernel::Vec3> sketch_cursor;
    bool sketch_cursor_snapped{};
    std::string sketch_cursor_label;
    std::vector<ExtentManipulator> extent_manipulators;
    std::vector<OperationDirectionIndicator> operation_direction_indicators;
    std::optional<ExtentManipulator> dragged_extent_manipulator;
    std::string dragged_extent_key;
    std::string hovered_extent_key;
    std::function<void(const std::string&)> extent_begin_callback;
    std::function<void(const std::string&, double)> extent_update_callback;
    std::function<void()> extent_end_callback;
    std::function<zima::kernel::Vec3(const zima::kernel::Vec3&)>
        transient_point_transform;
    // Per-edge highlight priority state. Mirrors the frozenset bookkeeping in
    // zima_cad/viewer.py's MeshView (_edge_display_color/_edge_is_highlighted):
    // selected > object overlay > hovered > feature preview > color override
    // > base color. Populated via the set_*_edges/owners setters below.
    std::set<EdgeKey> edge_treatment_selection_edges;
    std::set<EdgeKey> feature_hover_edges;
    std::set<EdgeKey> feature_selected_edges;
    std::vector<zima::kernel::ViewerEdge> container_inspection_wire;
    std::function<std::vector<kernel::ViewerEdge>(const std::string&,const std::string&)> container_preview_provider;
    std::function<bool(const std::string&,const std::string&)> container_preview_authoritative;
    std::optional<ViewerCandidate> inspected_container;
    std::optional<EdgeKey> container_color_key;
    std::vector<bool> container_color_edges;
    std::vector<std::pair<GLint,GLsizei>> container_selected_ranges,container_other_ranges;
    bool wire_has_individual_colors{};
    std::set<std::size_t> feature_hover_edge_indices;
    std::set<std::size_t> feature_selected_edge_indices;
    std::set<std::string> feature_preview_owner_ids;

    std::string active_sketch_owner_id;
    std::set<std::string> fit_points,control_points,tangent_contacts;
    std::vector<SplineMarkers::Polygon> control_polygons;
    std::optional<TangentPreview> tangent;
    std::string editing_polygon;
    bool geometry_editing_presentation{};
    std::string editing_curve_owner;
    std::string editing_curve_path;
    std::set<std::string> constraint_reference_owner_ids;
    std::set<EdgeKey> constraint_reference_edges;
    std::set<EdgeKey> sketch_relation_highlights;
    std::set<EdgeKey> assembly_reference_edges;
    std::set<std::string> selected_container_content_ids;
    std::set<EdgeKey> object_overlay_main_edge_keys;
    std::optional<QColor> edge_color_override;
    QColor body_surface_color{"#B9C2CC"};
    std::map<std::string, QColor> body_surface_instance_colors;
    zima::kernel::SurfaceStyle surface_style;
    std::map<std::string,zima::kernel::SurfaceStyle> instance_styles, owner_styles, face_styles;
    // Face identities are stable across camera changes; source/reference changes invalidate them.
    bool reference_faces_dirty{true};
    std::vector<ViewerCandidate> reference_faces;
    std::vector<ViewerCandidate> confirmed_reference_faces;
    void prepare_reference_faces() {
        if(!reference_faces_dirty)return;
        reference_faces=inspected_face_candidates(mesh,constraint_reference_edges,confirmed_reference_faces);
        reference_faces_dirty=false;
    }
    struct SurfaceBatch {
        std::size_t first, count;
        zima::kernel::SurfaceStyle style;
        QColor color;
        bool technological_thread;
        std::array<std::array<double,4>,2> texture_rows{};
    };
    bool surface_batches_dirty{true};
    std::vector<SurfaceBatch> surface_batches;
    std::map<std::string,std::unique_ptr<QOpenGLTexture>> surface_images;
    double surface_alpha(std::size_t triangle) const {
        const auto at=std::upper_bound(surface_batches.begin(),surface_batches.end(),triangle,
            [](std::size_t slot,const auto& batch){return slot<batch.first;});
        return at==surface_batches.begin()?1.:std::prev(at)->color.alphaF();
    }
    void prepare_surface_batches() {
        if (!surface_batches_dirty) return;
        const bool profile=qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND");
        QElapsedTimer timer;if(profile)timer.start();
        std::size_t style_lookups{};
        surface_batches.clear();
        const std::size_t triangle_count = mesh.triangles.size() / 3;
        const auto triangle_style = [&](std::size_t triangle) {
            auto style=surface_style;
            if(triangle>=mesh.triangle_references.size())return style;
            const auto& r=std::as_const(mesh.triangle_references)[triangle];
            if(const auto it=instance_styles.find(r.instance_path);it!=instance_styles.end())style=it->second;
            const auto prefix=r.instance_path+"\x1f";
            if(const auto* inherited=kernel::copied_face_style(r.owner_id,r.semantic_key,
                    [&](const auto& owner,const auto& key)->const kernel::SurfaceStyle* {
                        const auto found=face_styles.find(prefix+owner+"\x1f"+key);
                        return found==face_styles.end()?nullptr:&found->second;
                    },[&](const auto& owner)->const kernel::SurfaceStyle* {
                        const auto found=owner_styles.find(prefix+owner);
                        return found==owner_styles.end()?nullptr:&found->second;
                    }))style=*inherited;
            if(r.owner_id=="figure-preview" && r.semantic_key.starts_with("#"))style={r.semantic_key,0.,.75};
            if(r.semantic_key.empty()&&r.owner_id.starts_with("assembly-weld:"))style={"#D5A361",.48,.65};
            if(r.semantic_key.starts_with("thread:surface:"))style={"#8F969D",.5,.65};
            if(r.surface_result)style={zima::kernel::surface_result_color,0.0,.55};
            return style;
        };
        const kernel::FaceReference* previous{};
        for (std::size_t triangle = 0; triangle < triangle_count; ++triangle) {
            const auto* current=triangle<mesh.triangle_references.size()
                ?&std::as_const(mesh.triangle_references)[triangle]:nullptr;
            // These are all inputs to triangle_style. Reuse its lookup only
            // within this publication: source/style edits still rebuild it.
            if(previous&&current&&(previous==current||
                    (previous->owner_id==current->owner_id&&previous->semantic_key==current->semantic_key&&
                     previous->instance_path==current->instance_path&&previous->surface_result==current->surface_result))) {
                ++surface_batches.back().count;previous=current;continue;
            }
            previous=current;++style_lookups;
            const auto style = triangle_style(triangle);
            const bool thread = triangle < mesh.triangle_references.size() &&
                std::as_const(mesh.triangle_references)[triangle].semantic_key.starts_with("thread:surface:");
            if (!surface_batches.empty() && surface_batches.back().style == style &&
                surface_batches.back().technological_thread == thread) {
                ++surface_batches.back().count;
            } else {
                surface_batches.push_back({triangle, 1, style,
                    QColor(QString::fromStdString(style.color)), thread,
                    style.texture?kernel::texture_uv_rows(*style.texture):std::array<std::array<double,4>,2>{}});
            }
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SURFACE_BATCH_EQUIVALENCE")) {
            for(const auto& batch:surface_batches)for(std::size_t triangle=batch.first;triangle<batch.first+batch.count;++triangle) {
                const bool thread=triangle<mesh.triangle_references.size()&&
                    std::as_const(mesh.triangle_references)[triangle].semantic_key.starts_with("thread:surface:");
                if(triangle_style(triangle)!=batch.style||thread!=batch.technological_thread)
                    throw std::runtime_error("Prepared surface batch differs from per-triangle style lookup");
            }
            std::fprintf(stderr,"Viewer surface batch equivalence passed: %zu triangles\n",triangle_count);
        }
        surface_batches_dirty = false;
        if(profile)std::fprintf(stderr,"Viewer surface batches: %.3f ms style_lookups=%zu triangles=%zu\n",
            timer.nsecsElapsed()/1e6,style_lookups,triangle_count);
    }
    std::vector<ViewerCandidate> inspected_faces;
    std::map<std::string, QColor> body_surface_face_colors;
    QPoint last_pointer;
    QVector3D center;
    QVector3D orbit_center_offset;
    QPointF pan_pixels;
    QPointF resize_shift_pixels;
    int viewport_width{};
    bool preserve_screen_position_on_resize{};
    float radius{1.0F};
    float view_scale{1.4F};
    float reference_view_scale{1.4F};
    // Once a baseline reference_view_scale has been established (first fit
    // of a brand-new document, or restored from a saved camera state), later
    // fit_all() calls must NOT overwrite it. reference_view_scale is the
    // fixed "screen-constant" anchor that keeps the Origin's (and every
    // container's own origin) apparent size in the View identical no matter
    // how far the camera has to zoom out to fit newly added geometry -- see
    // fit_all()'s comment for the full reasoning.
    bool reference_view_scale_initialized{false};
    QQuaternion orientation = default_camera_orientation();
    // Mirrors Python's animate_standard_view/animate_view_normal: a running
    // QVariantAnimation slerps orientation and lerps pan/zoom back to the
    // resting state, matching zima_cad/viewer.py's camera transition feel
    // instead of a hard jump cut.
    QVariantAnimation* camera_animation{};
    ProjectionMode projection_mode{ProjectionMode::Orthographic};
    bool fly_navigation_enabled{};
    QVector3D fly_position;
    DisplayMode display_mode{DisplayMode::ShadedWithEdges};
    bool analysis_mesh_edges{};
    int dimension_decimal_places{3};
    DimensionDisplayUnits dimension_units;
    bool show_origins{true};
    bool show_points{true};
    bool show_axes{true};
    // Axis endpoints are command helpers, not permanent model markers.  They
    // remain available through the exact persisted references when a command
    // explicitly requests vertices/axes, but ordinary View never shows them.
    bool show_axis_points{false};
    bool show_planes{true};
    bool show_sketches{true};
    bool show_dimensions{true};
    bool show_symbols{true};
    std::map<kernel::ObjectEnvelopeKey,bool> annotation_sides;
    std::function<std::optional<kernel::Vec3>()> placement_origin;
    std::function<bool(kernel::Vec3,kernel::Vec3)> placement_origin_begin;
    OriginRayCallback placement_origin_move;
    std::function<void(bool)> placement_origin_finish;
    bool placement_origin_dragging{};
    QPointF placement_origin_press;
    std::function<std::optional<MotionControl>()> motion_control;
    std::function<bool(kernel::Vec3,kernel::Vec3)> motion_center_begin;
    std::function<bool(std::size_t,kernel::Vec3,kernel::Vec3)> motion_node_begin;
    std::function<bool(kernel::Vec3,kernel::Vec3)> motion_control_begin;
    OriginRayCallback motion_control_move;
    std::function<void(bool)> motion_control_finish;
    bool motion_control_dragging{},motion_control_moved{};
    QPointF motion_control_press;
    std::function<std::optional<SymbolHandles>()> symbol_handles;
    std::function<void(const std::string&,int,kernel::Vec3,double)> symbol_handle_move;
    struct SymbolDrag {std::string id;kernel::AnnotationStroke annotation;kernel::Vec3 right,up,normal,anchor;bool left;int index;};
    std::optional<SymbolDrag> symbol_drag;
    bool symbol_contact_drag{},symbol_contact_moved{};QPointF symbol_contact_drag_start;
    std::function<std::map<kernel::ObjectEnvelopeKey,kernel::ModelEnvelope>(const kernel::ViewerMesh&,bool)> object_frame_provider;
    bool object_frame_provider_completed{};
    std::map<kernel::ObjectEnvelopeKey,kernel::ModelEnvelope> object_envelopes(const kernel::ViewerMesh& packet,bool complete_native_frames=false) const {
        auto frames=object_frame_provider?object_frame_provider(packet,complete_native_frames):std::map<kernel::ObjectEnvelopeKey,kernel::ModelEnvelope>{};
        return object_frame_provider&&object_frame_provider_completed?std::move(frames):kernel::object_envelopes(packet,std::move(frames));
    }
    kernel::ModelEnvelope dimension_bounds;
    std::map<kernel::ObjectEnvelopeKey,kernel::ModelEnvelope> object_bounds;
    bool show_dimension_frame{};
    bool dimension_layout_editable{true};
    std::function<bool(const kernel::EdgeReference&)> dimension_layout_edit_filter;
    struct LayoutDrag {ViewerCandidate candidate;kernel::ViewerDimension source,shown;kernel::ModelEnvelope bounds;kernel::DimensionLayout initial,current;QPointF start;int handle{};bool moved{};};
    std::optional<LayoutDrag> layout_drag;

    std::vector<kernel::ViewerDimension> source_dimensions,source_transient_dimensions;
    std::function<std::optional<kernel::DimensionLayout>(const kernel::EdgeReference&)> dimension_layout_resolver;
    std::function<void(const kernel::EdgeReference&,kernel::DimensionLayout)> dimension_layout_commit;

    std::function<bool(const zima::kernel::ViewerDimension&)> dimension_visibility_filter;
    bool editing_origin_visible{};
    std::string document_origin_id;
    QColor origin_point_color(const zima::kernel::ViewerPoint& point) const {
        return point.reference.owner_id==document_origin_id && point.reference.instance_path.empty()
            ? QColor(0,0,0) : interaction::axis;
    }
    std::function<bool(const EdgeKey&)> origin_visibility_filter;
    std::function<bool()> all_occurrence_origins_hidden;
    bool origin_visible(const EdgeKey& key) const {
        // The selected component's manipulation point is a command control,
        // independent of the global datum visibility switch.
        if(component_origin_handle && key==*component_origin_handle)return true;
        // Component placement must respect the user's Origins switch even
        // while reference entry or the purple drag handle requests datums.
        if (component_origin_handle && !show_origins &&
            (key.semantic_key == "origin" || key.semantic_key.starts_with("origin:"))) return false;
        // The explicitly selected component's drag handle is independently
        // offered; this does not reveal its axes or planes.
        return (key.semantic_key != "origin" && !key.semantic_key.starts_with("origin:")) ||
            !origin_visibility_filter || origin_visibility_filter(key);
    }
    bool origin_reference_visible(const auto& reference) const {
        // Ordinary topology never participates in Origin visibility. Avoid
        // allocating three identity strings per displayed edge/point/frame.
        return (reference.semantic_key!="origin"&&!reference.semantic_key.starts_with("origin:")) ||
            origin_visible({reference.owner_id,reference.semantic_key,reference.instance_path});
    }
    bool active_sketch_geometry(const auto& reference) const {
        return !active_sketch_owner_id.empty()&&reference.owner_id==active_sketch_owner_id&&
            reference.instance_path==editing_curve_path;
    }
    bool passive_sketch_axis(const kernel::ViewerEdge& edge) const {
        return is_sketch_wire_edge(edge)&&edge.construction&&edge.dash_dot&&!active_sketch_geometry(edge.reference);
    }
    bool sketch_axis_entry_requested() const {
        return std::ranges::any_of(allowed_kinds,[](auto kind){return kind==CandidateKind::Axis||kind==CandidateKind::SketchAxis;});
    }
    bool sketch_axis_visible(const kernel::ViewerEdge& edge) const {
        const auto key=edge_key(edge.reference);
        return show_axes||sketch_axis_entry_requested()||constraint_reference_edges.contains(key)||
            assembly_reference_edges.contains(key)||constraint_reference_owner_ids.contains(edge.reference.owner_id)||
            feature_preview_owner_ids.contains(edge.reference.owner_id);
    }
    bool sketch_wire_visible(const kernel::ViewerEdge& edge) const {
        return passive_sketch_axis(edge)?sketch_axis_visible(edge):
            edge.reference.semantic_key.starts_with("symbol:")?show_symbols:show_sketches;
    }
    bool passive_sketch_axis_point(const kernel::ViewerPoint& point) const {
        // The Sketch publishes real point incidence: an axis-only point has
        // construction=true; a point shared with a profile retains its profile
        // role. This uses no position matching or invented reference identity.
        return point.construction&&point.reference.semantic_key.starts_with("point:")&&
            !point.reference.semantic_key.starts_with("point:from:")&&!active_sketch_geometry(point.reference);
    }
    bool helper_point_visible(const kernel::ViewerPoint& point,bool picking=false) const {
        // Standalone datum Points (including spring attachments) are visible
        // entities, but still belong to the Points display category. Their
        // always_visible flag distinguishes them from dormant Axis/Plane
        // helper markers; it does not override the user's category switch.
        if(point.always_visible&&point.reference.semantic_key=="point") {
            const EdgeKey key{point.reference.owner_id,point.reference.semantic_key,point.reference.instance_path};
            const bool entry=std::ranges::any_of(allowed_kinds,[](auto kind){
                return kind==CandidateKind::Vertex||kind==CandidateKind::SketchPoint;
            });
            return show_points||entry||constraint_reference_edges.contains(key)||assembly_reference_edges.contains(key)||
                constraint_reference_owner_ids.contains(point.reference.owner_id)||
                feature_preview_owner_ids.contains(point.reference.owner_id)||
                (!point.display_owner_id.empty()&&feature_preview_owner_ids.contains(point.display_owner_id))||
                point.reference.owner_id==selected_container_origin_id;
        }
        if(active_sketch_geometry(point.reference)&&point.construction&&
            point.reference.semantic_key.starts_with("point:")&&
            !point.reference.semantic_key.starts_with("point:from:")) {
            // Active Sketch points are authored, editable geometry. They are
            // independent of passive 3D Axis endpoint markers and remain
            // visible after their circle/arc/segment becomes auxiliary or a
            // centerline. The command picker already uses the same point.
            return true;
        }
        if(passive_sketch_axis_point(point)) {
            const bool explicit_entry=sketch_axis_entry_requested()||std::ranges::any_of(allowed_kinds,[](auto kind){
                return kind==CandidateKind::Vertex||kind==CandidateKind::SketchPoint;});
            return (show_axes&&show_axis_points)||(picking&&explicit_entry)||constraint_reference_owner_ids.contains(point.reference.owner_id)||
                constraint_reference_edges.contains({point.reference.owner_id,point.reference.semantic_key,point.reference.instance_path})||
                assembly_reference_edges.contains({point.reference.owner_id,point.reference.semantic_key,point.reference.instance_path});
        }
        auto axis_key=kernel::axis_endpoint_parent_key(point.reference.semantic_key);
        // Unified Feature Axis endpoints keep their real Start/End ancestry.
        // They are not the older construction-axis presentation keys.
        constexpr std::string_view side_point="point:from:";
        const bool side_marker=point.display_owner_id==point.reference.owner_id&&
            point.reference.semantic_key.starts_with(side_point)&&
            kernel::feature_side_parent(std::string_view(point.reference.semantic_key).substr(side_point.size()));
        const bool defining_marker=point.reference.semantic_key=="point"||point.reference.semantic_key=="preview:plane-offset-point";
        if(axis_key.empty()&&!defining_marker&&!side_marker)return true;
        const auto parent=marker_parents.find({point.reference.owner_id,point.reference.instance_path});
        if(axis_key.empty()&&side_marker&&parent!=marker_parents.end()&&parent->second.first==ReferenceVisibility::Axes&&
            parent->second.second.semantic_key=="axis")
            axis_key="axis";
        // A unified Feature publishes its own origin marker with the Feature
        // owner in both reference and display ownership.  Profile axes of the
        // same Feature used to make marker_parents misclassify that marker as
        // an axis endpoint, so the Point checkbox appeared to do nothing.
        // Construction Axis/Plane markers use their nested Origin owner and
        // retain the helper-point rules below.
        if(axis_key.empty()&&point.reference.semantic_key=="point"&&
            !point.display_owner_id.empty()&&
            point.display_owner_id==point.reference.owner_id&&
            !curve3d_point_owners.contains({point.display_owner_id,
                point.reference.instance_path}))return true;
        if(axis_key.empty()&&(!defining_marker||parent==marker_parents.end()))return true;
        const auto category=axis_key.empty()?parent->second.first:ReferenceVisibility::Axes;
        const auto reference=axis_key.empty()?parent->second.second:EdgeKey{point.reference.owner_id,axis_key,point.reference.instance_path};
        const bool explicit_entry=std::ranges::any_of(allowed_kinds,[category](auto kind){
            return kind==CandidateKind::Vertex||kind==CandidateKind::SketchPoint||
                (category==ReferenceVisibility::Axes&&(kind==CandidateKind::Axis||kind==CandidateKind::SketchAxis))||
                (category==ReferenceVisibility::Planes&&kind==CandidateKind::Plane);
        });
        const bool explicitly_pickable=picking&&explicit_entry;
        const bool referenced=constraint_reference_owner_ids.contains(point.reference.owner_id)||
            constraint_reference_owner_ids.contains(reference.owner_id)||
            constraint_reference_edges.contains(reference)||
            constraint_reference_edges.contains(EdgeKey{point.reference.owner_id,point.reference.semantic_key,point.reference.instance_path})||
            assembly_reference_edges.contains(reference)||
            assembly_reference_edges.contains(EdgeKey{point.reference.owner_id,point.reference.semantic_key,point.reference.instance_path});
        if(category==ReferenceVisibility::Axes)
            return (show_axes&&show_axis_points)||explicitly_pickable||referenced;
        return show_planes||explicitly_pickable||editing_origin_visible||referenced||
            feature_preview_owner_ids.contains(point.reference.owner_id)||
            feature_preview_owner_ids.contains(reference.owner_id);
    }
    std::optional<EdgeKey> component_origin_handle;
    std::vector<std::pair<kernel::Vec3,kernel::Vec3>> component_origin_guides;
    std::string component_origin_value_label;
    bool gpu_dirty{true};
    std::size_t base_mesh_revision{};
    // Classification depends only on this packet's keys/presentation flags.
    // Camera/selection changes still evaluate visibility and colour below.
    std::vector<std::pair<std::size_t,bool>> presentation_curve_edges;
    std::vector<std::size_t> presentation_plane_edges,presentation_annotation_edges,presentation_sketch_edges;
    std::vector<std::size_t> presentation_text_edges,presentation_result_wires,presentation_section_edges,presentation_render_markers;
    std::vector<std::size_t> presentation_origin_points,presentation_external_points;
    // These are ordered subsets of the existing packet, never a second
    // geometry source. Visibility is decided at paint time, even on tab restore.
    struct OverlaySubsets {
        std::vector<std::size_t> local_planes,local_axes,local_origins,ordinary_points,repeat_regions;
    } subsets;
    bool has_point_containers{},has_always_visible_points{};
    bool has_curve3d_edges{};

    struct EditingSketchLayer {
        std::string owner,instance_path;
        std::array<std::size_t,6> counts;
        std::optional<PickingIndex> base_index;
        kernel::ModelEnvelope bounds;
        std::map<kernel::ObjectEnvelopeKey,kernel::ModelEnvelope> object_bounds;
        std::function<void()> restore_presentation;
        std::optional<bool> covers_annotations;
        std::vector<std::string> context_owners;
        std::vector<float> wire_data;
        std::vector<std::pair<GLint,GLsizei>> wire_ranges;
        std::vector<std::size_t> wire_edge_indices;
        std::size_t wire_generation{};
    };
    std::optional<EditingSketchLayer> editing_sketch_layer;
    struct SceneAnnotationLayer {
        EditingSketchLayer display;
        CommandReferenceLayer references;
        std::map<kernel::ObjectEnvelopeKey,std::optional<kernel::ModelEnvelope>> displaced_frames;
    };
    std::optional<SceneAnnotationLayer> scene_annotation_layer;
    std::optional<std::size_t> sketch_reference_edge_begin;
    kernel::ViewerMesh sketch_reference_curves;

    // Only packet-derived state travels between document tabs. Interaction,
    // callbacks, camera, application visibility and the OpenGL context remain
    // owned by this View. Swapping owning containers preserves index storage.
    auto scene_fields() {
        return std::tie(mesh,editing_sketch_layer,scene_annotation_layer,sketch_reference_edge_begin,sketch_reference_curves,document_origin_context,surface_source_mesh,persisted_reference_mesh,
            scaled_reference_edges,scaled_reference_faces,scaled_reference_axes,
            reference_helper_scale,reference_has_local_display_faces,sheet_container_pick_mesh,display_picking_index,
            reference_picking_index,picking_metadata,sheet_container_picking_index,
            display_face_triangles,original_face_triangles,face_boundaries,
            original_container_edge_indices,edge_treatment_boundary_edge_indices,
            sketch_interaction_mesh,sketch_interaction_covers_annotations,sketch_edge_indices,sketch_point_indices,
            sketch_axis_indices,sketch_dimension_indices,sketch_constraint_indices,
            vertices,lines,silhouette,line_ranges,line_mesh_edge_indices,
            display_helper_line_indices,line_vertex_count,wire_has_individual_colors,
            silhouette_candidates,faceted_silhouette_indices,silhouette_data,
            smooth_silhouette_triangles,smooth_silhouette_blocks,silhouette_connectivity,
            previous_silhouette_connectivity,silhouette_view_direction,
            silhouette_vertex_count,silhouette_source_triangles,silhouette_color_key,
            silhouette_highlight_ranges,curve3d_point_owners,profile_text_owners,
            profile_centroid_text_axes,marker_parents,center,radius,dimension_bounds,object_bounds,
            source_dimensions,presentation_curve_edges,presentation_plane_edges,
            presentation_annotation_edges,presentation_sketch_edges,presentation_text_edges,
            presentation_result_wires,presentation_section_edges,presentation_render_markers,presentation_origin_points,
            presentation_external_points,subsets,has_point_containers,has_always_visible_points,
            has_curve3d_edges,gpu_dirty,surface_batches,surface_batches_dirty);
    }

    // The exact upload inputs can stay identical while points, overlays and
    // reference packets change. One scene may borrow these owning buffers and
    // their adjacency from the retained scene; no shared mutable GL handle is
    // created. Edge-index mappings and surface styles remain scene-local.
    auto upload_fields() {
        return std::tie(vertices,lines,silhouette,line_ranges,line_vertex_count,
            wire_has_individual_colors,silhouette_candidates,
            faceted_silhouette_indices,silhouette_data,smooth_silhouette_triangles,
            smooth_silhouette_blocks,silhouette_connectivity,
            previous_silhouette_connectivity,silhouette_view_direction,
            silhouette_vertex_count,silhouette_source_triangles,silhouette_color_key,
            silhouette_highlight_ranges,gpu_dirty);
    }

    auto presentation_fields() {
        return std::tie(presentation_curve_edges,has_curve3d_edges,presentation_plane_edges,
            presentation_annotation_edges,presentation_sketch_edges,presentation_text_edges,
            presentation_result_wires,presentation_section_edges,presentation_render_markers,curve3d_point_owners,
            profile_text_owners,presentation_origin_points,presentation_external_points,subsets,
            has_point_containers,has_always_visible_points,profile_centroid_text_axes,marker_parents);
    }

    void rebuild_edge_presentation(std::size_t begin=0) {
    if(begin==0) {
    presentation_curve_edges.clear();has_curve3d_edges=false;
    subsets.local_planes.clear();subsets.repeat_regions.clear();
    presentation_plane_edges.clear();presentation_annotation_edges.clear();presentation_sketch_edges.clear();
    presentation_text_edges.clear();presentation_result_wires.clear();presentation_section_edges.clear();presentation_render_markers.clear();
    }
    for(std::size_t index=begin;index<mesh.edges.size();++index) {
        const auto& edge=mesh.edges[index];
        const auto& key=edge.reference.semantic_key;
        if(key=="border"||key=="plane:end"||key.starts_with("origin:plane:")) {
            presentation_plane_edges.push_back(index);
            if(edge.reference.instance_path.empty()||!key.starts_with("origin:plane:"))
                subsets.local_planes.push_back(index);
        }
        if(key.starts_with("repeat_region:"))subsets.repeat_regions.push_back(index);
        if(edge.annotation)presentation_annotation_edges.push_back(index);
        if(is_sketch_wire_edge(edge))presentation_sketch_edges.push_back(index);
        if(edge.filled_text)presentation_text_edges.push_back(index);
        if(is_projection_wire_edge(edge)||is_fem_wire_edge(edge))presentation_result_wires.push_back(index);
        if(edge.overlay&&key=="section:sketch")presentation_section_edges.push_back(index);
        if(key.starts_with("render:marker:"))presentation_render_markers.push_back(index);
        std::string source_storage;
        const bool centerline=kernel::construction_source_key(edge.reference.semantic_key,source_storage).starts_with("centerline:from:");
        const bool curve3d=is_curve3d_edge(edge.reference.semantic_key);
        has_curve3d_edges|=curve3d;
        if(centerline||curve3d)presentation_curve_edges.emplace_back(index,centerline);
    }
    }

    void rebuild_point_presentation(const std::array<std::size_t,6>* tail=nullptr) {
    if(!tail)curve3d_point_owners.clear();
    for(const auto& edge:std::span(mesh.edges).subspan(tail?(*tail)[0]:0))if(is_curve3d_edge(edge.reference.semantic_key))
        curve3d_point_owners.emplace(edge.display_owner_id,edge.reference.instance_path);
    if(!tail) {
    profile_text_owners.clear();
    subsets.local_axes.clear();subsets.local_origins.clear();subsets.ordinary_points.clear();
    presentation_origin_points.clear();presentation_external_points.clear();
    has_point_containers=false;has_always_visible_points=false;
    }
    for(std::size_t index=tail?(*tail)[2]:0;index<mesh.axes.size();++index) {
        const auto& ref=mesh.axes[index].reference;
        if(ref.instance_path.empty()||(ref.semantic_key!="origin"&&!ref.semantic_key.starts_with("origin:")))
            subsets.local_axes.push_back(index);
    }
    for(std::size_t index=tail?(*tail)[1]:0;index<mesh.points.size();++index) {
        const auto& point=mesh.points[index];
        const auto& key=point.reference.semantic_key;
        if(key=="origin:point") {
            presentation_origin_points.push_back(index);
            if(point.reference.instance_path.empty())subsets.local_origins.push_back(index);
        }
        if(point.always_visible||point.reference.owner_id.empty()||key.starts_with("sketch_midpoint:")||
           ((key=="point"||key=="container:origin-marker")&&point.display_owner_id==point.reference.owner_id))
            subsets.ordinary_points.push_back(index);
        if(key.starts_with("external_point:"))presentation_external_points.push_back(index);
        has_point_containers|=key=="point";
        has_always_visible_points|=point.always_visible||
            (!point.label.empty()&&point.display_owner_id==point.reference.owner_id);
        if(point.label.empty()||
            (point.reference.semantic_key!="point"&&
             point.reference.semantic_key!="container:origin-marker"))continue;
        const auto& owner=point.display_owner_id.empty()
            ? point.reference.owner_id : point.display_owner_id;
        profile_text_owners.emplace(owner,point.reference.instance_path);
    }
    if(!tail)profile_centroid_text_axes.clear();
    for(const auto& point:std::span(mesh.points).subspan(tail?(*tail)[1]:0)) {
        const auto parent=kernel::axis_endpoint_parent_key(
            point.reference.semantic_key);
        if(parent.empty())continue;
        std::string source_storage;
        if(!kernel::construction_source_key(parent,source_storage)
                .starts_with("centerline:from:centroid:"))continue;
        const auto& owner=point.display_owner_id.empty()
            ? point.reference.owner_id : point.display_owner_id;
        if(profile_text_owners.contains(
                {owner,point.reference.instance_path}))
            profile_centroid_text_axes.insert({
                point.reference.owner_id,parent,point.reference.instance_path});
    }
    if(!tail)marker_parents.clear();
    const auto marker_parent=[&](const auto& reference,ReferenceVisibility category){
        const EdgeKey key{reference.owner_id,reference.semantic_key,reference.instance_path};
        marker_parents[{reference.owner_id,reference.instance_path}]={category,key};
        if(reference.owner_id.ends_with(":entity")){
            const auto origin=reference.owner_id.substr(0,reference.owner_id.size()-7)+":origin";
            marker_parents[{origin,reference.instance_path}]={category,key};
        }
    };
    for(const auto& axis:std::span(mesh.axes).subspan(tail?(*tail)[2]:0))if(!axis.reference.semantic_key.starts_with("origin:"))marker_parent(axis.reference,ReferenceVisibility::Axes);
    // Assembly presentation can omit a hidden datum's line while retaining
    // its real points. Its original reference packet still defines ownership.
    if(!tail)for(const auto& axis:mesh.original_references.axes)if(!axis.reference.semantic_key.starts_with("origin:"))marker_parent(axis.reference,ReferenceVisibility::Axes);
    for(const auto& edge:std::span(mesh.edges).subspan(tail?(*tail)[0]:0))if(edge.reference.semantic_key=="plane")marker_parent(edge.reference,ReferenceVisibility::Planes);
    if(!tail)for(const auto& face:std::as_const(mesh.original_references.triangle_references))if(face.semantic_key=="plane")marker_parent(face,ReferenceVisibility::Planes);
    }

    void rebuild_sketch_interaction_mesh() {
        sketch_interaction_mesh = {};
        sketch_interaction_covers_annotations=false;
        sketch_edge_indices.clear();
        sketch_point_indices.clear();
        sketch_axis_indices.clear();
        sketch_dimension_indices.clear();
        sketch_constraint_indices.clear();
        if (active_sketch_owner_id.empty()) return;
        auto* layer=editing_sketch_layer&&editing_sketch_layer->owner==active_sketch_owner_id&&
            editing_sketch_layer->instance_path==editing_curve_path?&*editing_sketch_layer:nullptr;
        const auto nonlocal_annotation=[&](const auto& edge) {
            const auto& key=edge.reference.semantic_key;
            return (key.starts_with("symbol:")||key.starts_with("repeat_region:")||key.starts_with("template_image:"))&&
                (edge.reference.owner_id!=active_sketch_owner_id||edge.reference.instance_path!=editing_curve_path);
        };
        // These items use ordinary edge candidates too. Keep the general path
        // when it can offer a passive annotation outside the edited Sketch.
        sketch_interaction_covers_annotations=layer&&layer->covers_annotations?*layer->covers_annotations:
            std::ranges::none_of(mesh.edges,nonlocal_annotation)&&
            std::ranges::none_of(persisted_reference_mesh.edges,nonlocal_annotation);
        if(layer)layer->covers_annotations=sketch_interaction_covers_annotations;
        const auto owned = [&](const auto& value) {
            return value.reference.owner_id == active_sketch_owner_id &&
                value.reference.instance_path == editing_curve_path;
        };
        for (std::size_t index = layer?layer->counts[0]:0; index < mesh.edges.size(); ++index) {
            if (!owned(mesh.edges[index])) continue;
            sketch_edge_indices.push_back(index);
            sketch_interaction_mesh.edges.push_back(mesh.edges[index]);
        }
        for (std::size_t index = layer?layer->counts[1]:0; index < mesh.points.size(); ++index) {
            if (!owned(mesh.points[index])) continue;
            sketch_point_indices.push_back(index);
            sketch_interaction_mesh.points.push_back(mesh.points[index]);
        }
        for (std::size_t index = layer?layer->counts[2]:0; index < mesh.axes.size(); ++index) {
            if (!owned(mesh.axes[index])) continue;
            sketch_axis_indices.push_back(index);
            sketch_interaction_mesh.axes.push_back(mesh.axes[index]);
        }
        for (std::size_t index = layer?layer->counts[3]:0; index < mesh.dimensions.size(); ++index) {
            if (!owned(mesh.dimensions[index])) continue;
            sketch_dimension_indices.push_back(index);
            sketch_interaction_mesh.dimensions.push_back(mesh.dimensions[index]);
        }
        for (std::size_t index = layer?layer->counts[4]:0;
             index < mesh.constraint_markers.size(); ++index) {
            if (!owned(mesh.constraint_markers[index])) continue;
            sketch_constraint_indices.push_back(index);
            sketch_interaction_mesh.constraint_markers.push_back(
                mesh.constraint_markers[index]);
        }
    }

    void rebuild_sheet_container_pick_mesh() {
        auto& target=sheet_container_pick_mesh;target={};
        const auto& source=mesh.original_references;
        std::size_t count{};
        for(std::size_t triangle=0;triangle<source.triangle_references.size();++triangle) {
            const auto& reference=source.triangle_references[triangle];
            if(!reference.sheet_owner.empty()&&
                (reference.sheet_role==kernel::SheetFaceRole::SideA||
                 reference.sheet_role==kernel::SheetFaceRole::SideB)&&
                triangle*3+2<source.triangles.size())++count;
        }
        target.vertices.reserve(count*3);target.triangles.reserve(count*3);
        target.triangle_references.reserve(count);
        for(std::size_t triangle=0;triangle<source.triangle_references.size();++triangle) {
            const auto& reference=source.triangle_references[triangle];
            if(reference.sheet_owner.empty()||
                (reference.sheet_role!=kernel::SheetFaceRole::SideA&&
                 reference.sheet_role!=kernel::SheetFaceRole::SideB)||
                triangle*3+2>=source.triangles.size())continue;
            const auto base=static_cast<std::uint32_t>(target.vertices.size());
            bool valid=true;
            for(std::size_t corner=0;corner<3;++corner) {
                const auto index=source.triangles[triangle*3+corner];
                if(index>=source.vertices.size()){valid=false;break;}
                target.vertices.push_back(source.vertices[index]);
            }
            if(!valid){target.vertices.resize(base);continue;}
            target.triangles.insert(target.triangles.end(),{base,base+1,base+2});
            target.triangle_references.push_back(reference);
        }
        if(target.triangle_references.empty())sheet_container_picking_index.reset();
        else sheet_container_picking_index.emplace(target);
    }

    [[nodiscard]] bool has_authored_container_wire(const ViewerCandidate& candidate) const {
        const auto key=std::make_pair(candidate.owner_id,candidate.instance_path);
        return original_container_edge_indices.contains(key)||edge_treatment_boundary_edge_indices.contains(key)||
            (container_preview_authoritative&&container_preview_authoritative(candidate.owner_id,candidate.instance_path));
    }

    [[nodiscard]] std::optional<ViewerCandidate> authored_container_candidate(
            const std::string& owner,const std::string& path = {}) const {
        const bool authored=container_preview_authoritative&&container_preview_authoritative(owner,path);
        if(auto candidate=container_candidate(mesh,owner,path)) {
            // A feature can retain only its helper axis after later coplanar
            // merging. Tree selection still selects the authored feature,
            // rather than reinterpreting it as that surviving helper.
            if(authored)candidate->semantic_key.clear();
            return candidate;
        }
        // Tree selection can inspect an Assembly-owned tool even when its
        // displayed faces belong to target occurrence paths or were consumed.
        // This is an object selection, not a new selectable topology record.
        if(authored)
            return ViewerCandidate{CandidateKind::Container,0.,0,owner,{},path,CandidateGeometry::Display};
        return {};
    }

    [[nodiscard]] std::vector<kernel::ViewerEdge> container_preview_wire(
            const std::string& owner,const std::string& path) const {
        std::vector<kernel::ViewerEdge> wire;
        if(owner.empty())return wire;
        if(container_preview_provider) {
            wire=container_preview_provider(owner,path);
            if(!wire.empty()||(container_preview_authoritative&&container_preview_authoritative(owner,path)))return wire;
        }
        const auto key=std::make_pair(owner,path);
        const auto treatment=edge_treatment_boundary_edge_indices.find(key);
        const auto original=original_container_edge_indices.find(key);
        const bool transformed_display=std::any_of(mesh.edges.begin(),mesh.edges.end(),[&](const auto& edge) {
            return !edge.construction&&!edge.overlay&&edge.display_owner_id==owner&&
                edge.reference.instance_path==path&&edge.reference.owner_id!=owner;
        });
        if(treatment!=edge_treatment_boundary_edge_indices.end()) {
            for(const auto index:treatment->second)if(index<mesh.edges.size())wire.push_back(mesh.edges[index]);
        } else if(!transformed_display&&original!=original_container_edge_indices.end()) {
            for(const auto index:original->second)if(index<mesh.original_references.edges.size())
                wire.push_back(mesh.original_references.edges[index]);
        } else {
            const ViewerCandidate candidate{CandidateKind::Container,0,0,owner,{},path,CandidateGeometry::Display};
            for(const auto& edge:mesh.edges)if(candidate_recolors_wire_edge(candidate,edge))wire.push_back(edge);
        }
        return wire;
    }

    void rebuild_persisted_reference_mesh(const PickingIndex* previous_index=nullptr,
            bool parallel_preparation=false) {
        rigid_translation_preview.reset();
        const bool profile=qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND");
        QElapsedTimer timer;if(profile)timer.start();
        const auto phase=[&](const char* name) {
            if(profile) {
                std::fprintf(stderr,"Viewer references %s: %.3f ms\n",name,timer.nsecsElapsed()/1e6);
                timer.restart();
            }
        };
        const auto retained_index=reference_picking_index;
        if(!previous_index&&retained_index)previous_index=&*retained_index;
        ++reference_mesh_build_count;
        scaled_reference_edges.clear();scaled_reference_faces.clear();scaled_reference_axes.clear();
        auto& target = persisted_reference_mesh;
        target = {};
        original_container_edge_indices.clear();
        edge_treatment_boundary_edge_indices.clear();
        phase("previous storage");
        // Screen-constant datum-plane borders are rebuilt below from the
        // displayed rectangle. Do not retain their unscaled model-space
        // originals as a second pick target: that produced exactly the two
        // simultaneous hover offers visible in 01.png/02.png (the small
        // displayed rectangle plus a much larger invisible rectangle).
        // Include the screen-sized helper tail before copying the static
        // references. Appending a few borders must not relocate every edge.
        // Sketch-generated analytical supports have their own small query
        // layer. Never absorb that transient suffix into the reusable index:
        // leaving reference entry removes it without rebuilding the scene.
        const auto source_edge_count=scene_annotation_layer?scene_annotation_layer->references.prefix[3]:command_references?command_references->prefix[3]:
            sketch_reference_edge_begin.value_or(mesh.original_references.edges.size());
        const auto source_face_count=scene_annotation_layer?scene_annotation_layer->references.prefix[2]:command_references?command_references->prefix[2]:
            mesh.original_references.triangle_references.size();
        target.edges.reserve(source_edge_count+presentation_plane_edges.size());
        // The owner pass reads the same immutable originals but writes only
        // maps and markers. Join before appending any scaled helper edges.
        const auto copy_edges=[&] {
            std::copy_if(mesh.original_references.edges.begin(),
                mesh.original_references.edges.begin()+source_edge_count,
                std::back_inserter(target.edges), [](const auto& edge) {
                    return !is_screen_constant_plane(edge.reference.semantic_key);
                });
        };
        std::future<void> copies;
        if(parallel_preparation&&source_edge_count>=8192)
            copies=std::async(std::launch::async,copy_edges);
        else copy_edges();
        // The face packet writes only the three indexed face arrays.
        // Overlap its immutable source scan with the edge and marker work,
        // then join before appending any camera-scaled planes.
        const auto prepare_faces=[&] {
            const bool local_faces = std::any_of(
                mesh.triangle_references.cbegin(), mesh.triangle_references.cend(),
                [](const auto& reference) {
                    return reference.valid() && reference.instance_path.empty();
                });
            const auto helper_face_count=static_cast<std::size_t>(std::ranges::count_if(
                presentation_plane_edges,[&](const auto index) {
                    const auto& edge=mesh.edges[index];
                    return is_screen_constant_plane(edge.reference.semantic_key)&&edge.points.size()>=4;
                }));
            prepare_reference_face_packet(target,mesh.original_references,source_face_count,
                local_faces&&!offer_original_containers&&!offer_original_faces,helper_face_count);
            return local_faces;
        };
        std::future<bool> faces;
        if(parallel_preparation && source_face_count>=131072)
            faces=std::async(std::launch::async,prepare_faces);
        phase("edge copies");
        ViewerCandidate container_candidate{CandidateKind::Container,0.,0,{},{},{},
            CandidateGeometry::OriginalReference};
        std::vector<std::size_t>* container_edges=nullptr;
        for (std::size_t index = 0;
             index < source_edge_count; ++index) {
            const auto& edge = mesh.original_references.edges[index];
            // Consecutive edges commonly share an exact owner/occurrence.
            // Reuse only its lookup and strings; test every edge's eligibility.
            // Map insertions preserve the cached group's address.
            if(container_candidate.owner_id!=edge.reference.owner_id ||
                    container_candidate.instance_path!=edge.reference.instance_path) {
                container_candidate.owner_id=edge.reference.owner_id;
                container_candidate.instance_path=edge.reference.instance_path;
                container_edges=nullptr;
            }
            if (!candidate_uses_original_container_wire_edge(container_candidate, edge))
                continue;
            if(!container_edges)container_edges=&original_container_edge_indices[
                {edge.reference.owner_id,edge.reference.instance_path}];
            container_edges->push_back(index);
        }
        for (std::size_t index = 0; index < mesh.edges.size(); ++index) {
            const auto& edge = mesh.edges[index];
            for (const auto& owner_id : edge_treatment_boundary_owners(edge)) {
                edge_treatment_boundary_edge_indices[
                    {owner_id, edge.reference.instance_path}].push_back(index);
            }
        }
        target.points.assign(mesh.original_references.points.begin(),mesh.original_references.points.begin()+
            (scene_annotation_layer?scene_annotation_layer->references.prefix[4]:command_references?command_references->prefix[4]:mesh.original_references.points.size()));
        target.axes.assign(mesh.original_references.axes.begin(),mesh.original_references.axes.begin()+
            (scene_annotation_layer?scene_annotation_layer->references.prefix[5]:command_references?command_references->prefix[5]:mesh.original_references.axes.size()));
        phase("owner maps and markers");
        const double scale = view_scale /
            std::max(reference_view_scale, 1.0e-6F);
        reference_helper_scale=scale;
        for (std::size_t index=0;index<target.axes.size();++index) {
            auto& axis=target.axes[index];
            if (axis.reference.semantic_key.starts_with("origin:axis:")) {
                axis.display_length *= scale;
                scaled_reference_axes.push_back(index);
            }
        }
        if(copies.valid()) {
            copies.get();
            phase("edge copy join");
        }
        const auto dynamic_edge_begin=target.edges.size();
        // Origin and work planes are orientation aids and therefore keep the
        // same fixed apparent LCD size. The picker consumes this exact scaled
        // rectangle too, so hover and confirmation cannot drift from it.
        for (const auto index:presentation_plane_edges) {
            if(scene_annotation_layer&&index>=scene_annotation_layer->display.counts[0])continue;
            const auto& edge=mesh.edges[index];
            if (edge.reference.semantic_key != "border" && edge.reference.semantic_key != "plane:end" &&
                !edge.reference.semantic_key.starts_with("origin:plane:")) continue;
            if (edge.points.size() < 4) continue;
            auto scaled = edge;
            const std::size_t count = edge.points.size() - 1;
            zima::kernel::Vec3 center;
            for (std::size_t index = 0; index < count; ++index) {
                center.x += edge.points[index].x;
                center.y += edge.points[index].y;
                center.z += edge.points[index].z;
            }
            center = {center.x / count, center.y / count, center.z / count};
            const double edge_scale = is_screen_constant_plane(
                edge.reference.semantic_key) ? scale : 1.0;
            if(is_screen_constant_plane(edge.reference.semantic_key))
                scaled_reference_edges.push_back({index,target.edges.size(),center});
            for (auto& point : scaled.points) {
                point = {center.x + (point.x - center.x) * edge_scale,
                         center.y + (point.y - center.y) * edge_scale,
                         center.z + (point.z - center.z) * edge_scale};
            }
            target.edges.push_back(std::move(scaled));
        }
        phase("scaled borders");
        // Keep persisted solid faces unchanged. Origin planes are screen-size
        // overlays; rebuild their pick triangles from the exact scaled border
        // which paintGL displays, so hover and click cannot be spatially offset.
        reference_has_local_display_faces=faces.valid()?faces.get():prepare_faces();
        const auto dynamic_triangle_begin=target.triangle_references.size();
        phase("solid triangles");
        for (const auto index:presentation_plane_edges) {
            if(scene_annotation_layer&&index>=scene_annotation_layer->display.counts[0])continue;
            const auto& edge=mesh.edges[index];
            if (!is_screen_constant_plane(edge.reference.semantic_key) ||
                edge.points.size() < 4) continue;
            zima::kernel::Vec3 center;
            const std::size_t count = edge.points.size() > 4
                ? edge.points.size() - 1 : edge.points.size();
            for (std::size_t index = 0; index < count; ++index) {
                center.x += edge.points[index].x;
                center.y += edge.points[index].y;
                center.z += edge.points[index].z;
            }
            center = {center.x / count, center.y / count, center.z / count};
            const auto base = static_cast<std::uint32_t>(target.vertices.size());
            scaled_reference_faces.push_back({index,base,center});
            for (std::size_t index = 0; index < 4; ++index) {
                const auto& point = edge.points[index];
                target.vertices.push_back({
                    center.x + (point.x - center.x) * scale,
                    center.y + (point.y - center.y) * scale,
                    center.z + (point.z - center.z) * scale});
            }
            target.triangles.insert(target.triangles.end(),
                {base, base + 1, base + 2, base, base + 2, base + 3});
            const zima::kernel::FaceReference reference{
                edge.reference.owner_id,
                edge.reference.semantic_key == "border"
                    ? std::string("plane") : edge.reference.semantic_key,
                edge.reference.instance_path};
            target.triangle_references.append_repeated(2,reference);
        }
        phase("scaled faces");
        reference_picking_index.emplace(target,dynamic_edge_begin,dynamic_triangle_begin,previous_index);
        phase("picking index");
        if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))
            std::fprintf(stderr,"Viewer reference spatial trees built: %zu\n",reference_picking_index->spatial_tree_build_count());
        picking_metadata.reset();
    }

    void rescale_reference_helpers(bool force=false) {
        const double scale=view_scale/std::max(reference_view_scale,1.0e-6F);
        if(!force&&reference_helper_scale==scale)return;
        reference_helper_scale=scale;
        auto& target=persisted_reference_mesh;
        for(const auto index:scaled_reference_axes)
            target.axes[index].display_length=mesh.original_references.axes[index].display_length*scale;
        // Compute from the source coordinates, never from the preceding zoom.
        // These tails are deliberately not culled by the static picking index.
        const auto scaled=[scale](const kernel::Vec3& point,const kernel::Vec3& center) {
            return kernel::Vec3{center.x+(point.x-center.x)*scale,
                center.y+(point.y-center.y)*scale,center.z+(point.z-center.z)*scale};
        };
        for(const auto& helper:scaled_reference_edges) {
            const auto& source=mesh.edges[helper.source_edge];
            auto& edge=target.edges[helper.target];
            for(std::size_t i=0;i<edge.points.size();++i)edge.points[i]=scaled(source.points[i],helper.center);
        }
        for(const auto& helper:scaled_reference_faces)
            for(std::size_t i=0;i<4;++i)
                target.vertices[helper.target+i]=scaled(mesh.edges[helper.source_edge].points[i],helper.center);
    }

    [[nodiscard]] float orbit_distance() const {
        const float half_angle = perspective_field_of_view *
            static_cast<float>(std::numbers::pi) / 360.0F;
        return std::max(view_scale, 0.001F) / std::tan(half_angle);
    }

    void place_fly_camera_at_orbit_position() {
        const float units_per_pixel = 2.0F * view_scale /
            std::max(1, viewport_height);
        const QVector3D camera_translation(
            -static_cast<float>(pan_pixels.x()) * units_per_pixel,
            static_cast<float>(pan_pixels.y()) * units_per_pixel,
            orbit_distance());
        fly_position = center + orbit_center_offset +
            orientation.inverted().rotatedVector(camera_translation);
    }

    [[nodiscard]] QMatrix4x4 view() const {
        QMatrix4x4 result;
        if (fly_navigation_enabled) {
            result.rotate(orientation);
            result.translate(-fly_position);
            return result;
        }
        const float units_per_pixel = 2.0F * view_scale /
            std::max(1, viewport_height);
        result.translate(static_cast<float>(pan_pixels.x()) * units_per_pixel,
                         static_cast<float>(-pan_pixels.y()) * units_per_pixel,
                         projection_mode == ProjectionMode::Perspective
                            ? -orbit_distance() : 0.0F);
        result.rotate(orientation);
        result.translate(-center-orbit_center_offset);
        return result;
    }

    int viewport_height{1};
    float perspective_field_of_view{kPerspectiveFieldOfViewDegrees};
    std::optional<double> camera_output_aspect;
    [[nodiscard]] QRectF output_rect(int width,int height) const {
        const double aspect=*camera_output_aspect;
        const double h=std::min(std::max(1.,height-24.),std::max(1.,width-24.)/aspect);
        return {(width-h*aspect)/2.,(height-h)/2.,h*aspect,h};
    }

    [[nodiscard]] QMatrix4x4 projection(int width, int height) const {
        const float aspect = height > 0 ? static_cast<float>(width) / height : 1.0F;
        QMatrix4x4 result;
        const auto anchored=[&](const QMatrix4x4& projection){
            if(camera_output_aspect) {
                const auto frame=output_rect(width,height);QMatrix4x4 scale;
                const auto factor=float(frame.height()/std::max(1,height));scale.scale(factor,factor,1);
                return scale*projection;
            }
            QMatrix4x4 shift;shift.translate(static_cast<float>(2*resize_shift_pixels.x()/std::max(1,width)),static_cast<float>(-2*resize_shift_pixels.y()/std::max(1,height)));
            return shift*projection;
        };
        const float vertical = std::max(view_scale, 0.001F);
        // Fit All owns the navigation radius, not the clipping volume. A
        // regenerated or newly opened model can grow while retaining its camera.
        // Use the current persisted viewer envelope, with no kernel work.
        float closest_depth = std::numeric_limits<float>::max();
        float furthest_depth = std::numeric_limits<float>::lowest();
        const auto& clip_bounds=rigid_motion?rigid_motion->bounds:dimension_bounds;
        for(const auto* bounds:{&clip_bounds,&result_display_bounds})if (bounds->valid) {
            const auto camera = view();
            for (const auto& point : bounds->corners()) {
                const float depth = -camera.map(QVector3D(
                    static_cast<float>(point.x), static_cast<float>(point.y),
                    static_cast<float>(point.z))).z();
                closest_depth = std::min(closest_depth, depth);
                furthest_depth = std::max(furthest_depth, depth);
            }
        }
        if (projection_mode == ProjectionMode::Perspective) {
            const float camera_distance = fly_navigation_enabled
                ? std::max((center - fly_position).length(), radius)
                : orbit_distance();
            // Empty scenes use the navigation sphere. For model geometry,
            // tighten the range around its current camera-space envelope to
            // preserve depth precision on adjacent/coplanar CAD triangles.
            const float scene_radius = std::max(radius, 0.001F);
            const float minimum_near = std::max(
                scene_radius * 1.0e-3F, 1.0e-4F);
            float near_plane = std::max(minimum_near,
                camera_distance - scene_radius * 1.1F);
            float far_plane = std::max(
                camera_distance + scene_radius * 1.1F,
                near_plane + scene_radius * 0.01F);
            if (clip_bounds.valid && furthest_depth > 0.0F) {
                const float margin = std::max({
                    (furthest_depth - closest_depth) * 0.1F,
                    std::abs(furthest_depth) * 1.0e-4F, 0.001F});
                near_plane = std::max(minimum_near, closest_depth - margin);
                far_plane = std::max(near_plane + margin, furthest_depth + margin);
            }
            result.perspective(perspective_field_of_view,
                std::max(aspect, 0.001F), near_plane, far_plane);
            return anchored(result);
        }
        float depth_extent = std::max({radius * 20.0F, 100.0F,
            fly_navigation_enabled
                ? (center - fly_position).length() + radius * 2.0F
                : 0.0F});
        if (clip_bounds.valid) {
            depth_extent = std::max(depth_extent,
                std::max(std::abs(closest_depth), std::abs(furthest_depth)) * 1.1F + 0.001F);
        }
        result.ortho(-vertical * aspect, vertical * aspect, -vertical, vertical,
                     -depth_extent, depth_extent);
        return anchored(result);
    }
};

#include "rigid_motion_view.inc"
#include "deformation_view.inc"

MeshView::MeshView(QWidget* parent)
    : QOpenGLWidget(parent), impl_(std::make_unique<Impl>()) {
    impl_->relation_marks=new RelationMarkLayer(this);
    setFont(zima::technical_font());
    setMinimumSize(240, 180);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
}

MeshView::~MeshView() {
    discard_retained_scene(retained_scene_key_);
    if (context() != nullptr) {
        makeCurrent();
        impl_->rigid_motion.reset();
        impl_->decals.clear();
        impl_->surface_images.clear();
        impl_->vertex_array.destroy();
        impl_->vertices.destroy();
        impl_->transparent_triangles.destroy();
        impl_->scalar_colors.destroy();
        impl_->result_vectors.destroy();impl_->result_wire.destroy();
        impl_->lines.destroy();
        impl_->editing_sketch_lines.destroy();
        impl_->selected_source_lines.destroy();
        impl_->silhouette.destroy();
        doneCurrent();
    }
}

void MeshView::update_annotation_presentation() const {
    const auto camera=impl_->view().inverted();
    const auto axis=[&](QVector3D v){const auto p=camera.mapVector(v).normalized();return kernel::Vec3{p.x(),p.y(),p.z()};};
    const auto right=axis({1,0,0}),up=axis({0,1,0});
    const auto prepare=[&](auto& edge) {
        if(fem_symbol(edge))return; // Built in screen space when painting and picking.
        const auto& a=*edge.annotation;const kernel::ObjectEnvelopeKey key{edge.reference.owner_id,edge.reference.instance_path};
        const double side=kernel::dimension_dot(kernel::dimension_sub(a.contact,a.grip),right);
        auto [it,inserted]=impl_->annotation_sides.try_emplace(key,side<=0);
        // Screen-space dead band avoids flicker when orbiting through the shelf center.
        if(std::abs(side)>world_tolerance_for_pixels(2.))it->second=side<=0;
        edge.points=kernel::annotation_stroke(a,right,up,it->second,true,true);
    };
    for(const auto index:impl_->presentation_annotation_edges)prepare(impl_->mesh.edges[index]);
    for(auto& edge:impl_->transient_edges)if(edge.annotation)prepare(edge);
}

bool MeshView::retain_scene_on_replacement(const std::string& key) {
    if(impl_->deformation)return false; // A transient flexible packet is not a document cache.
    // Assembly mate dimensions are immutable members of the scene packet,
    // including source_dimensions. They travel with the retained scene and
    // must not prevent ordinary component-movement Undo from reusing it.
    const bool movable_dimensions=std::ranges::any_of(impl_->mesh.dimensions,[](const auto& dimension) {
        return !dimension.reference.semantic_key.starts_with("placement-reference:");
    });
    if(key.empty()||impl_->gpu_dirty||!impl_->active_sketch_owner_id.empty()||
            movable_dimensions||!impl_->mesh.images.empty()||
            !impl_->scalar_values.empty()||!impl_->result_displacements.empty())return false;
    pending_scene_=std::make_unique<Impl>();
    pending_scene_->show_surfaces=impl_->show_surfaces;
    pending_scene_->surface_style=impl_->surface_style;
    pending_scene_->instance_styles=impl_->instance_styles;
    pending_scene_->owner_styles=impl_->owner_styles;
    pending_scene_->face_styles=impl_->face_styles;
    pending_scene_->surface_batches_dirty=impl_->surface_batches_dirty;
    pending_scene_key_=key;pending_scene_revision_=impl_->base_mesh_revision;
    return true;
}

void MeshView::retire_scene(std::unique_ptr<Impl> scene) {
    if(!scene)return;
    const bool own_context=context()&&QOpenGLContext::currentContext()!=context();
    if(own_context)makeCurrent();
    scene->vertices.destroy();scene->lines.destroy();scene->silhouette.destroy();
    if(own_context)doneCurrent();
    // Shader QObjects stay on the GUI thread. The now GL-free packet and
    // owning indices can release their large immutable storage off that thread.
    auto fields=scene->scene_fields();
    auto retired=std::apply([](auto&... field) {
        return std::make_shared<std::tuple<std::decay_t<decltype(field)>...>>(
            std::move(field)...);
    },fields);
    QThreadPool::globalInstance()->start([retired=std::move(retired)] {});
}

void MeshView::park_retained_scene() {
    if(retained_scene_&&retained_scene_->retained_translation_serial&&
            !has_retained_scene(retained_scene_key_)) {
        retire_scene(std::move(retained_scene_));retained_scene_key_.clear();
    }
    if(pending_scene_key_.empty())return;
    if(pending_scene_revision_==impl_->base_mesh_revision) {
        // A newly retained scene takes ownership of the currently displayed
        // upload. The preceding retained packet no longer needs it.
        retained_upload_borrowed_=false;
        retire_scene(std::move(retained_scene_));
        const auto batches_dirty=pending_scene_->surface_batches_dirty;
        // Reference-entry setup can change before the outgoing packet is
        // replaced. Record the flags that actually produced its cached index.
        pending_scene_->offer_original_faces=impl_->offer_original_faces;
        pending_scene_->offer_original_containers=impl_->offer_original_containers;
        auto current=impl_->scene_fields();auto parked=pending_scene_->scene_fields();
        current.swap(parked);
        // Parking transfers geometry into a fresh record. Keep the current
        // navigation frame as well: a replacement with fit_view=false must
        // not inherit the fresh record's zero center/default radius.
        impl_->center=pending_scene_->center;impl_->radius=pending_scene_->radius;
        pending_scene_->surface_batches_dirty=batches_dirty;
        retained_scene_=std::move(pending_scene_);
        retained_scene_key_=pending_scene_key_;
    }
    pending_scene_.reset();pending_scene_key_.clear();
}

bool MeshView::has_retained_scene(const std::string& key) const {
    if(!retained_scene_||retained_scene_key_!=key)return false;
    return !retained_scene_->retained_translation_serial||
        (impl_->rigid_translation_preview&&
         impl_->rigid_translation_preview->serial==retained_scene_->retained_translation_serial&&
         impl_->rigid_translation_preview->publication==impl_->base_mesh_revision);
}

bool MeshView::restore_retained_scene(const std::string& key, const std::string& retain_replaced_key) {
    const bool deformed=deformation_active();end_deformation();
    end_rigid_motion();
    if(!has_retained_scene(key)||
            impl_->show_surfaces!=retained_scene_->show_surfaces||
            impl_->offer_original_faces!=retained_scene_->offer_original_faces||
            impl_->offer_original_containers!=retained_scene_->offer_original_containers)return false;
    const bool same_styles=impl_->surface_style==retained_scene_->surface_style&&
        impl_->instance_styles==retained_scene_->instance_styles&&
        impl_->owner_styles==retained_scene_->owner_styles&&
        impl_->face_styles==retained_scene_->face_styles;
    // Keep at most one displaced packet. A borrowed upload cannot back two
    // retained scenes, and active Sketch/results packets use their own lifecycle.
    const bool movable_dimensions=std::ranges::any_of(impl_->mesh.dimensions,[](const auto& dimension) {
        return !dimension.reference.semantic_key.starts_with("placement-reference:");
    });
    const bool keep_replaced=!deformed&&!retain_replaced_key.empty()&&!retained_upload_borrowed_&&
        !impl_->gpu_dirty&&impl_->active_sketch_owner_id.empty()&&
        !movable_dimensions&&impl_->mesh.images.empty()&&
        impl_->scalar_values.empty()&&impl_->result_displacements.empty();
    const bool translated=retained_scene_->retained_translation_serial!=0;
    if(translated&&(!same_styles||!isValid()||retained_upload_borrowed_||impl_->gpu_dirty||
            !impl_->active_sketch_owner_id.empty()||impl_->editing_sketch_layer||impl_->command_references||
            impl_->surface_source_mesh||!impl_->mesh.dimensions.empty()||!impl_->mesh.images.empty()||
            !impl_->scalar_values.empty()||!impl_->result_displacements.empty()))return false;
    // Styles can already describe the destination while the outgoing geometry
    // is still displayed. Keep its original style stamp and batch validity,
    // captured before the caller changed documents, with the swapped packet.
    auto outgoing_style=pending_scene_key_==retain_replaced_key&&pending_scene_revision_==impl_->base_mesh_revision
        ?std::move(pending_scene_):std::unique_ptr<Impl>{};
    pending_scene_.reset();pending_scene_key_.clear();
    if(translated) {
        const auto previous=impl_->rigid_translation_preview->displacement;
        apply_prepared_occurrence_translation(retained_scene_->retained_translation_displacement);
        retained_scene_->retained_translation_displacement=previous;
    } else {
        impl_->rigid_translation_preview.reset();
        if(retained_upload_borrowed_) {
            auto current=impl_->upload_fields();auto parked=retained_scene_->upload_fields();
            current.swap(parked);retained_upload_borrowed_=false;
        }
        auto current=impl_->scene_fields();auto parked=retained_scene_->scene_fields();
        current.swap(parked);
        // Keep the existing one-previous-connectivity cache across a prepared
        // restore too. The next rollback upload validates its complete inputs;
        // discarding this cache here made repeated Pattern opening slower.
        if(!keep_replaced&&retained_scene_->silhouette_connectivity)
            impl_->previous_silhouette_connectivity=std::move(retained_scene_->silhouette_connectivity);
        if(!same_styles)impl_->surface_batches_dirty=true;
    }
    if(keep_replaced) {
        retained_scene_key_=retain_replaced_key;
        retained_scene_->show_surfaces=impl_->show_surfaces;
        retained_scene_->offer_original_faces=impl_->offer_original_faces;
        retained_scene_->offer_original_containers=impl_->offer_original_containers;
        const auto& styles=outgoing_style?*outgoing_style:*impl_;
        retained_scene_->surface_style=styles.surface_style;
        retained_scene_->instance_styles=styles.instance_styles;
        retained_scene_->owner_styles=styles.owner_styles;
        retained_scene_->face_styles=styles.face_styles;
        if(outgoing_style)retained_scene_->surface_batches_dirty=outgoing_style->surface_batches_dirty;
    } else {
        retire_scene(std::move(retained_scene_));retained_scene_key_.clear();
    }
    impl_->decals_dirty=true;
    impl_->reference_faces_dirty=true;
    impl_->container_color_key.reset();impl_->selected_source_key.reset();
    impl_->selected_sheet_state_key.reset();impl_->inspected_container.reset();
    impl_->container_inspection_wire.clear();
    impl_->candidates.clear();impl_->has_candidates_position=false;
    impl_->confirmed_candidate.reset();impl_->component_candidate.reset();
    impl_->feature_hover_edge_indices.clear();impl_->feature_selected_edge_indices.clear();
    if(!translated){++impl_->base_mesh_revision;++impl_->picker_overlay_revision;}
    setProperty("preparedSceneRestoreCount",property("preparedSceneRestoreCount").toULongLong()+1);
    update();return true;
}

void MeshView::discard_retained_scene(const std::string& key) {
    if(key==pending_scene_key_){pending_scene_.reset();pending_scene_key_.clear();}
    if(key==retained_scene_key_){
        retained_upload_borrowed_=false;
        retire_scene(std::move(retained_scene_));retained_scene_key_.clear();
    }
}

#include "mesh_view_translation_preview.inc"

void MeshView::set_mesh(zima::kernel::ViewerMesh mesh, bool fit_view, bool complete_native_frames) {
    set_motion_control_callbacks({},{},{},{});
    end_rigid_motion();
    // The replacement owns fresh coordinates and indices; no outgoing upload.
    if(impl_->deformation) {
        const bool resume=impl_->deformation->resume_selection;impl_->deformation.reset();
        if(resume)set_selection_suspended(false);
    }
    impl_->rigid_translation_preview.reset();
    impl_->clear_command_references();
    const bool parked=!pending_scene_key_.empty()&&pending_scene_revision_==impl_->base_mesh_revision;
    park_retained_scene();
    impl_->editing_sketch_layer.reset();
    impl_->scene_annotation_layer.reset();
    impl_->sketch_reference_edge_begin.reset();impl_->sketch_reference_curves={};
    impl_->document_origin_context={};
    impl_->decals_dirty=true;
    set_triangle_scalar_field({});
    set_result_displacements({});
    impl_->result_range.reset();
    impl_->result_wire_dirty=true;
    QElapsedTimer timer;timer.start();
    const auto phase=[&](const char* name) {
        if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,"Viewer mesh %s: %.3f ms\n",name,timer.nsecsElapsed()/1e6);
        timer.restart();
    };
    const bool retiring_scene=!has_viewer_storage(mesh)&&has_viewer_storage(impl_->mesh);
    zima::kernel::associate_solid_state_display(mesh);
    std::optional<zima::kernel::ViewerMesh> next_surface_source;
    if(zima::kernel::has_surface_results(mesh))
        next_surface_source=mesh;
    if(!impl_->show_surfaces) {
        if(next_surface_source)complete_native_frames=false;
        zima::kernel::hide_surface_results(mesh);
    }
    const bool parallel_preparation=!qEnvironmentVariableIsSet("ZIMA_SERIAL_VIEWER_PREPARATION")&&
        std::thread::hardware_concurrency()>=3&&
        // A triangle-heavy Assembly can have relatively few analytic edges.
        // Overlap its two picking indices and the midpoint/envelope passes too.
        (mesh.original_references.edges.size()>=65536||mesh.triangles.size()/3>=131072||
            qEnvironmentVariableIsSet("ZIMA_FORCE_VIEWER_PREPARATION_THREADS"));
    // This task reads only exact source edges and existing point identities.
    // The following frame/filter preparation does not change those arrays.
    // Publish its privately owned tail only after joining, before indexing.
    std::future<std::vector<kernel::ViewerPoint>> midpoints;
    if(parallel_preparation)midpoints=std::async(std::launch::async,[&mesh] {
        if(!mesh.assembly_packets.empty()&&mesh.original_references.edges.size()>=65536&&
                std::thread::hardware_concurrency()>=8)
            return assembly_midpoints(mesh.original_references);
        return kernel::prepared_edge_midpoints(std::as_const(mesh.original_references));
    });
    // The following preparation only filters edges and appends points.
    // Index both immutable face streams while the exact midpoints are built.
    // The worker never touches the View or its live selection maps.
    const bool parallel_faces=parallel_preparation&&mesh.triangles.size()/3>=131072&&
        std::thread::hardware_concurrency()>=4;
    using FaceMaps=std::pair<decltype(impl_->display_face_triangles),decltype(impl_->original_face_triangles)>;
    std::future<FaceMaps> faces;
    if(parallel_faces)faces=std::async(std::launch::async,
        [&mesh,maps=FaceMaps{impl_->display_face_triangles,impl_->original_face_triangles}]() mutable {
        maps.first.update(mesh.triangle_references);
        maps.second.update(mesh.original_references.triangle_references);
        return std::move(maps);
    });
    impl_->container_inspection_wire.clear();
    impl_->inspected_container.reset();
    impl_->selected_source_key.reset();
    impl_->selected_sheet_state_key.reset();
    impl_->container_color_key.reset();
    const auto previous_confirmation = impl_->confirmed_candidate;
    impl_->dimension_bounds=kernel::model_envelope(mesh);
    impl_->object_bounds=impl_->object_envelopes(mesh,complete_native_frames);
    phase("envelopes");
    impl_->layout_drag.reset();
    impl_->source_dimensions=mesh.dimensions;
    if(impl_->dimension_layout_resolver)for(auto& d:mesh.dimensions)
        if(!d.rotation_handle)if(auto layout=impl_->dimension_layout_resolver(d.reference))d=kernel::layout_dimension(d,impl_->object_bounds.contains({d.reference.owner_id,d.reference.instance_path})&&impl_->object_bounds.at({d.reference.owner_id,d.reference.instance_path}).valid?impl_->object_bounds.at({d.reference.owner_id,d.reference.instance_path}):impl_->dimension_bounds,*layout);
    // Show the already persisted end-profile datum in Parts and Assembly
    // occurrences. Its border and picking share the same screen-sized plane;
    // displaying the reference never asks the kernel to calculate geometry.
    std::map<EdgeKey, std::vector<kernel::Vec3>> end_planes;
    const auto& refs = mesh.original_references;
    for (std::size_t i=0;i<refs.triangle_references.size();++i) {
        const auto& ref=refs.triangle_references[i];
        if(ref.semantic_key!="plane:end" || i*3+2>=refs.triangles.size())continue;
        auto& corners=end_planes[{ref.owner_id,ref.semantic_key,ref.instance_path}];
        for(std::size_t j=0;j<3;++j) {
            const auto index=refs.triangles[i*3+j];
            if(index>=refs.vertices.size())continue;
            const auto p=refs.vertices[index];
            // Calculated and construction packets may repeat the same datum,
            // and triangles need not share vertex-array indices.
            if(std::ranges::none_of(corners,[&](const auto& q){return std::hypot(p.x-q.x,p.y-q.y,p.z-q.z)<1e-8;}))corners.push_back(p);
        }
    }
    // Remove existing borders in one scene traversal. Keys retain the owner and
    // occurrence, so one instance's datum never suppresses another instance.
    if(!end_planes.empty())for(const auto& edge:mesh.edges)
        if(edge.reference.semantic_key=="plane:end")end_planes.erase(edge_key(edge.reference));
    for(const auto& [key,corners]:end_planes) {
        if(corners.size()!=4)continue;
        kernel::ViewerEdge edge;edge.reference={key.owner_id,key.semantic_key,key.instance_path};
        edge.construction=true;edge.overlay=true;edge.display_owner_id=key.owner_id;
        edge.points=corners;
        kernel::Vec3 center{};
        for(const auto& p:corners){center.x+=p.x/4;center.y+=p.y/4;center.z+=p.z/4;}
        const auto& a=corners[0];const auto& b=corners[1];
        const double length=std::hypot(b.x-a.x,b.y-a.y,b.z-a.z);
        if(length<1e-8)continue;
        const double factor=presentation::container_origin_plane_size/length;
        for(auto& p:edge.points)p={center.x+(p.x-center.x)*factor,center.y+(p.y-center.y)*factor,center.z+(p.z-center.z)*factor};
        edge.points.push_back(edge.points.front());mesh.edges.push_back(std::move(edge));
    }
    for(auto& edge:mesh.edges)
        if(zima::kernel::opposite_feature_side_faces(edge))edge.parameter_seam=false;
    std::erase_if(mesh.edges, [](const auto& edge) {
        return edge.parameter_seam || zima::kernel::smooth_transition_junction(edge);
    });
    // Work planes, points and reference packets can change while the shaded
    // solid and depth-tested wire stay identical. Compare the actual upload
    // inputs before replacing the scene; keep their normals/adjacency/buffers.
    const auto same_upload = [&] {
        const auto& previous=parked?retained_scene_->mesh:impl_->mesh;
        const auto same_points=[](const auto& a,const auto& b) {
            return a.size()==b.size()&&std::equal(a.begin(),a.end(),b.begin(),[](const auto& p,const auto& q) {
                return std::bit_cast<std::uint64_t>(p.x)==std::bit_cast<std::uint64_t>(q.x)&&
                    std::bit_cast<std::uint64_t>(p.y)==std::bit_cast<std::uint64_t>(q.y)&&
                    std::bit_cast<std::uint64_t>(p.z)==std::bit_cast<std::uint64_t>(q.z);
            });
        };
        if(!same_points(previous.vertices,mesh.vertices) || previous.triangles!=mesh.triangles ||
                previous.triangle_references!=mesh.triangle_references)return false;
        auto old=previous.edges.begin();auto next=mesh.edges.cbegin();
        for(;;) {
            while(old!=previous.edges.end()&&old->overlay)++old;
            while(next!=mesh.edges.end()&&next->overlay)++next;
            if(old==previous.edges.end()||next==mesh.edges.end())
                return old==previous.edges.end()&&next==mesh.edges.end();
            if(!same_points(old->points,next->points) || old->reference!=next->reference)return false;
            ++old;++next;
        }
    }();
    if(same_upload&&parked&&!retained_scene_->gpu_dirty) {
        auto current=impl_->upload_fields();auto previous=retained_scene_->upload_fields();
        current.swap(previous);retained_upload_borrowed_=true;
    } else if(!same_upload&&retained_upload_borrowed_) {
        // Preserve the original prepared buffers before a changed preview
        // replaces them. Cancel can still restore the complete original scene.
        auto current=impl_->upload_fields();auto previous=retained_scene_->upload_fields();
        current.swap(previous);retained_upload_borrowed_=false;
    }
    if(parked&&!same_upload)
        impl_->previous_silhouette_connectivity=std::move(retained_scene_->previous_silhouette_connectivity);
    const auto previous_display_index=parked?retained_scene_->display_picking_index:impl_->display_picking_index;
    const auto previous_reference_index=parked?retained_scene_->reference_picking_index:impl_->reference_picking_index;
    std::shared_ptr<RetiredViewerGeometry> retired;
    if(retiring_scene ||
            impl_->mesh.triangle_references.size()+impl_->mesh.edges.size()+impl_->mesh.points.size()>=65536) {
        // Switching to another document also retires the previous immutable
        // CPU geometry. Its containers and indices have no GUI ownership;
        // destroy them after publication instead of stalling the new tab.
        // Equal GPU buffers do not make a large replaced CPU packet cheap to
        // destroy: a completed layout still replaces that packet and its index.
        retired=std::make_shared<RetiredViewerGeometry>();
        retired->display=std::move(impl_->mesh);
        retired->surface_source=std::move(impl_->surface_source_mesh);
        retired->persisted_references=std::move(impl_->persisted_reference_mesh);
        retired->sheet_container_pick=std::move(impl_->sheet_container_pick_mesh);
        retired->sketch_interaction=std::move(impl_->sketch_interaction_mesh);
        retired->display_index=std::move(impl_->display_picking_index);
        retired->reference_index=std::move(impl_->reference_picking_index);
        retired->sheet_index=std::move(impl_->sheet_container_picking_index);
    }
    phase("geometry filtering and retained upload");
    if(midpoints.valid()) {
        auto tail=midpoints.get();
        mesh.original_references.points.insert(mesh.original_references.points.end(),
            std::make_move_iterator(tail.begin()),std::make_move_iterator(tail.end()));
    } else kernel::append_edge_midpoints(mesh.original_references);
    phase("exact edge midpoints");
    if(parallel_faces) {
        auto maps=faces.get();
        impl_->display_face_triangles=std::move(maps.first);
        impl_->original_face_triangles=std::move(maps.second);
        phase("face index join");
    }
    impl_->mesh = std::move(mesh);
    impl_->surface_source_mesh=std::move(next_surface_source);
    impl_->rebuild_edge_presentation();
    phase("edge presentation");
    if(retired)QThreadPool::globalInstance()->start(
        [retired=std::move(retired)] {});
    // Datum display size must be initialized even when a document refresh
    // deliberately preserves the camera (and therefore does not call fit_all).
    // A body or a point alone cannot establish this presentation baseline.
    if (!impl_->reference_view_scale_initialized) {
        double extent = 0;
        for (const auto& edge : impl_->mesh.edges) {
            if (!is_screen_constant_plane(edge.reference.semantic_key) || edge.points.size()<2) continue;
            const auto count=edge.points.size()-1;
            kernel::Vec3 center{};
            for(std::size_t i=0;i<count;++i) {
                center.x+=edge.points[i].x/count;center.y+=edge.points[i].y/count;center.z+=edge.points[i].z/count;
            }
            for(std::size_t i=0;i<count;++i) {
                const auto& p=edge.points[i];
                extent=std::max(extent,std::hypot(p.x-center.x,p.y-center.y,p.z-center.z));
            }
        }
        for(const auto& axis:impl_->mesh.axes)
            if(axis.reference.semantic_key.starts_with("origin:axis:"))extent=std::max(extent,axis.display_length);
        if(extent>0) {
            impl_->reference_view_scale=static_cast<float>(std::max(extent,.5)*2);
            impl_->reference_view_scale_initialized=true;
        }
    }
    impl_->surface_batches_dirty = true;
    impl_->reference_faces_dirty = true;
    impl_->candidates.clear();
    impl_->confirmed_candidate.reset();
    impl_->feature_hover_edges.clear();
    impl_->feature_selected_edges.clear();
    impl_->feature_hover_edge_indices.clear();
    impl_->feature_selected_edge_indices.clear();
    impl_->selected_container_origin_id.clear();
    impl_->gpu_dirty = impl_->gpu_dirty || !same_upload;
    if(!impl_->gpu_dirty) {
        // These draw identities and styles belong to the new scene even when
        // its buffer coordinates match. Overlay insertion can shift edge slots.
        impl_->line_mesh_edge_indices.clear();
        impl_->display_helper_line_indices.clear();
        for(std::size_t i=0;i<impl_->mesh.edges.size();++i) {
            const auto& edge=impl_->mesh.edges[i];
            if(edge.overlay||is_screen_constant_plane(edge.reference.semantic_key)||edge.points.size()<2)continue;
            if(Impl::is_display_helper_line(edge))
                impl_->display_helper_line_indices.push_back(impl_->line_mesh_edge_indices.size());
            impl_->line_mesh_edge_indices.push_back(i);
        }
    }
    ++impl_->base_mesh_revision;
    phase("presentation");
    // Display and reference indices consume distinct completed geometry and
    // own their data. No worker invokes Qt, changes the mesh or publishes an
    // incomplete index; the View remains synchronous until both are ready.
    std::future<PickingIndex> display_index;
    const auto prepare_display_index=[&] {
        return PickingIndex(std::as_const(impl_->mesh),
            std::numeric_limits<std::size_t>::max(),std::numeric_limits<std::size_t>::max(),
            previous_display_index?&*previous_display_index:nullptr);
    };
    if(parallel_preparation&&!fit_view)
        display_index=std::async(std::launch::async,prepare_display_index);
    else impl_->display_picking_index=prepare_display_index();
    if(!display_index.valid()&&qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))
        std::fprintf(stderr,"Viewer display spatial trees built: %zu\n",impl_->display_picking_index->spatial_tree_build_count());
    impl_->picking_metadata.reset();
    impl_->rebuild_sheet_container_pick_mesh();
    phase("picking index");
    impl_->face_boundaries.clear();
    if(!parallel_faces) {
        impl_->display_face_triangles.update(impl_->mesh.triangle_references);
        impl_->original_face_triangles.update(impl_->mesh.original_references.triangle_references);
    }
    if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))
        std::fprintf(stderr,"Viewer face membership reused display=%zu reference=%zu\n",
            impl_->display_face_triangles.reused_triangles(),impl_->original_face_triangles.reused_triangles());
    impl_->rebuild_point_presentation();
    impl_->rebuild_sketch_interaction_mesh();
    if (fit_view) fit_all();
    impl_->rebuild_persisted_reference_mesh(previous_reference_index?&*previous_reference_index:nullptr,
        parallel_preparation);
    phase("reference mesh");
    if(display_index.valid()) {
        impl_->display_picking_index=display_index.get();
        if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))
            std::fprintf(stderr,"Viewer display spatial trees built: %zu\n",impl_->display_picking_index->spatial_tree_build_count());
        phase("display index join");
    }
    if (previous_confirmation &&
        (previous_confirmation->kind == CandidateKind::Dimension ||
         previous_confirmation->kind == CandidateKind::SketchConstraint ||
         previous_confirmation->kind == CandidateKind::SketchPoint ||
         previous_confirmation->kind == CandidateKind::SketchSegment ||
         previous_confirmation->kind == CandidateKind::SketchCurve ||
         previous_confirmation->kind == CandidateKind::SketchText ||
         previous_confirmation->kind ==
             CandidateKind::SketchExternalReference)) {
        confirm_reference(previous_confirmation->owner_id,
            previous_confirmation->semantic_key,
            previous_confirmation->instance_path,
            previous_confirmation->kind);
    }
    update();
}

// Only the appended wire changes. The solid packet, exact reference packet,
// triangle BVHs and GPU buffers remain owned by their original publication.
bool MeshView::set_editing_sketch_mesh(const std::string& owner,kernel::ViewerMesh mesh,
        const std::string& instance_path,std::vector<std::string> context_owners) {
    if(impl_->deformation)return false;
    end_rigid_motion();
    impl_->rigid_translation_preview.reset();
    if(std::ranges::any_of(context_owners,[&](const auto& value){return value.empty()||value==owner;}))return false;
    std::ranges::sort(context_owners);
    context_owners.erase(std::unique(context_owners.begin(),context_owners.end()),context_owners.end());
    const auto context=[&](const auto& reference) {
        return reference.instance_path==instance_path&&std::ranges::binary_search(context_owners,reference.owner_id);
    };
    const auto& refs=mesh.original_references;
    if(owner.empty() || !mesh.vertices.empty() || !mesh.triangles.empty() ||
            !mesh.triangle_references.empty() || !mesh.annotation_frames.empty() ||
            impl_->sketch_reference_edge_begin || (impl_->command_references&&!impl_->editing_sketch_layer) ||
            refs.triangles.size()!=3*refs.triangle_references.size() ||
            std::ranges::any_of(refs.triangles,[&](auto index){return index>=refs.vertices.size();}) ||
            std::ranges::any_of(refs.triangle_references,[&](const auto& face) {
                return !context(face)||face.exact_surface||
                    (!face.semantic_key.starts_with("origin:plane:")&&
                     !(face.semantic_key=="plane"&&face.contour_surface&&
                       face.contour_surface->kind==kernel::SurfaceGeometry::Kind::Plane));
            }) ||
            std::ranges::any_of(mesh.edges,[&](const auto& edge){return !edge.overlay&&
                (!context(edge.reference)||edge.annotation||Impl::is_display_helper_line(edge));}))return false;
    const auto owned=[&](const auto& item){return item.reference.instance_path==instance_path&&
        (item.reference.owner_id==owner||context(item.reference));};
    if(!std::ranges::all_of(mesh.edges,owned) || !std::ranges::all_of(mesh.points,owned) ||
            !std::ranges::all_of(mesh.axes,owned) || !std::ranges::all_of(mesh.dimensions,owned) ||
            !std::ranges::all_of(mesh.constraint_markers,owned) || !std::ranges::all_of(mesh.images,owned) ||
            !std::ranges::all_of(refs.edges,owned) || !std::ranges::all_of(refs.points,owned) ||
            !std::ranges::all_of(refs.axes,owned))return false;
    if(impl_->editing_sketch_layer && (impl_->editing_sketch_layer->owner!=owner||
        impl_->editing_sketch_layer->instance_path!=instance_path||
        impl_->editing_sketch_layer->context_owners!=context_owners))return false;
    if(!impl_->editing_sketch_layer) {
        // This API introduces a new private layer, never replaces an existing
        // authored prefix or a rollback boundary implicitly.
        if(std::ranges::any_of(impl_->mesh.edges,owned) || std::ranges::any_of(impl_->mesh.points,owned) ||
                std::ranges::any_of(impl_->mesh.axes,owned) || std::ranges::any_of(impl_->mesh.dimensions,owned) ||
                std::ranges::any_of(impl_->mesh.constraint_markers,owned) || std::ranges::any_of(impl_->mesh.images,owned)||
                (!context_owners.empty()&&std::ranges::any_of(std::as_const(impl_->mesh.triangle_references),context)))return false;
        auto presentation=std::apply([](const auto&... values){return std::tuple{values...};},impl_->presentation_fields());
        impl_->editing_sketch_layer=Impl::EditingSketchLayer{owner,instance_path,
            {impl_->mesh.edges.size(),impl_->mesh.points.size(),impl_->mesh.axes.size(),
             impl_->mesh.dimensions.size(),impl_->mesh.constraint_markers.size(),impl_->mesh.images.size()},
            impl_->display_picking_index,impl_->dimension_bounds,impl_->object_bounds,
            [state=impl_.get(),presentation=std::move(presentation)]{state->presentation_fields()=presentation;},{},context_owners};
    }
    if(!context_owners.empty())impl_->editing_sketch_layer->covers_annotations.reset();
    auto& layer=*impl_->editing_sketch_layer;
    const auto previous=impl_->confirmed_candidate;
    impl_->dimension_bounds=layer.bounds;
    const auto extra_bounds=kernel::model_envelope(mesh);
    if(extra_bounds.valid)for(const auto& p:extra_bounds.corners())impl_->dimension_bounds.include(p);
    impl_->object_bounds=layer.object_bounds;
    for(auto& [key,bounds]:impl_->object_envelopes(mesh))if(!key.first.empty())impl_->object_bounds[key]=std::move(bounds);
    impl_->source_dimensions.resize(layer.counts[3]);
    impl_->source_dimensions.insert(impl_->source_dimensions.end(),mesh.dimensions.begin(),mesh.dimensions.end());
    if(impl_->dimension_layout_resolver)for(auto& d:mesh.dimensions)
        if(!d.rotation_handle)if(auto layout=impl_->dimension_layout_resolver(d.reference))
            d=kernel::layout_dimension(d,impl_->object_bounds.contains({d.reference.owner_id,d.reference.instance_path})&&impl_->object_bounds.at({d.reference.owner_id,d.reference.instance_path}).valid?impl_->object_bounds.at({d.reference.owner_id,d.reference.instance_path}):impl_->dimension_bounds,*layout);
    const auto replace=[](auto& target,auto& suffix,std::size_t count) {
        target.resize(count);target.insert(target.end(),std::make_move_iterator(suffix.begin()),std::make_move_iterator(suffix.end()));
    };
    replace(impl_->mesh.edges,mesh.edges,layer.counts[0]);
    replace(impl_->mesh.points,mesh.points,layer.counts[1]);
    replace(impl_->mesh.axes,mesh.axes,layer.counts[2]);
    replace(impl_->mesh.dimensions,mesh.dimensions,layer.counts[3]);
    replace(impl_->mesh.constraint_markers,mesh.constraint_markers,layer.counts[4]);
    replace(impl_->mesh.images,mesh.images,layer.counts[5]);
    // Owned Loft profiles retain exact sibling/Origin supports independently
    // of their editable wire. Both packets already use the scene frame here.
    // Reuse the command reference tail; never rebuild the material index.
    impl_->clear_command_references();
    if(!refs.edges.empty()||!refs.points.empty()||!refs.axes.empty()||!refs.triangles.empty()) {
        CommandReferenceLayer references;
        references.source.vertices=std::move(mesh.original_references.vertices);
        references.source.triangles=std::move(mesh.original_references.triangles);
        references.source.triangle_references=std::move(mesh.original_references.triangle_references);
        references.source.edges=std::move(mesh.original_references.edges);
        references.source.points=std::move(mesh.original_references.points);
        references.source.axes=std::move(mesh.original_references.axes);
        references.rescale(impl_->view_scale/std::max(impl_->reference_view_scale,1.0e-6F));
        references.append(impl_->mesh.original_references);
        impl_->command_references=std::move(references);
    }
    std::vector<float> wire_data;
    layer.wire_ranges.clear();layer.wire_edge_indices.clear();
    for(std::size_t i=layer.counts[0];i<impl_->mesh.edges.size();++i) {
        const auto& edge=impl_->mesh.edges[i];
        if(edge.overlay||is_screen_constant_plane(edge.reference.semantic_key)||edge.points.size()<2)continue;
        layer.wire_ranges.emplace_back(static_cast<GLint>(wire_data.size()/6),static_cast<GLsizei>((edge.points.size()-1)*2));
        layer.wire_edge_indices.push_back(i);
        for(std::size_t j=1;j<edge.points.size();++j)for(const auto& point:{edge.points[j-1],edge.points[j]})
            wire_data.insert(wire_data.end(),{static_cast<float>(point.x),static_cast<float>(point.y),
                static_cast<float>(point.z),0.F,0.F,1.F});
    }
    if(wire_data!=layer.wire_data) {
        layer.wire_data=std::move(wire_data);
        layer.wire_generation=++impl_->editing_sketch_wire_generation;
    }
    // Explicit reference entry cannot reference its own private Sketch. Its
    // unchanged source prefix already has the complete material/edge index.
    if(impl_->sketch_reference_entry)impl_->display_picking_index=layer.base_index;
    else impl_->display_picking_index.reset();
    impl_->picking_metadata.reset();
    // The immutable prefix already owns its presentation metadata. Restore
    // that small state and inspect only the private suffix on each draft/drag.
    layer.restore_presentation();
    impl_->rebuild_edge_presentation(layer.counts[0]);impl_->rebuild_point_presentation(&layer.counts);
    impl_->rebuild_sketch_interaction_mesh();
    impl_->candidates.clear();impl_->has_candidates_position=false;impl_->confirmed_candidate.reset();
    impl_->feature_hover_edge_indices.clear();impl_->feature_selected_edge_indices.clear();
    impl_->decals_dirty=true;++impl_->picker_overlay_revision;
    if(previous)confirm_reference(previous->owner_id,previous->semantic_key,previous->instance_path,previous->kind);
    update();return true;
}

void MeshView::set_sketch_reference_edges(std::vector<kernel::ViewerEdge> edges) {
    if(!impl_->sketch_reference_edge_begin&&edges.empty())return;
    impl_->rigid_translation_preview.reset();
    if(!impl_->sketch_reference_edge_begin)impl_->sketch_reference_edge_begin=impl_->mesh.original_references.edges.size();
    auto& references=impl_->mesh.original_references.edges;
    references.resize(*impl_->sketch_reference_edge_begin);
    references.insert(references.end(),edges.begin(),edges.end());
    impl_->sketch_reference_curves.edges=std::move(edges);
    if(impl_->sketch_reference_curves.edges.empty())impl_->sketch_reference_edge_begin.reset();
    // Base picking metadata contains face membership and authored topology.
    // The small analytical suffix is queried separately and maps directly to
    // the same exact OriginalReference identities used by confirmation.
    impl_->candidates.clear();impl_->has_candidates_position=false;
    impl_->confirmed_candidate.reset();++impl_->picker_overlay_revision;update();
}

void MeshView::clear_editing_sketch_mesh() {
    set_sketch_reference_edges({});
    if(!impl_->editing_sketch_layer)return;
    impl_->clear_command_references();
    impl_->rigid_translation_preview.reset();
    auto layer=std::move(*impl_->editing_sketch_layer);impl_->editing_sketch_layer.reset();
    impl_->mesh.edges.resize(layer.counts[0]);impl_->mesh.points.resize(layer.counts[1]);
    impl_->mesh.axes.resize(layer.counts[2]);impl_->mesh.dimensions.resize(layer.counts[3]);
    impl_->mesh.constraint_markers.resize(layer.counts[4]);impl_->mesh.images.resize(layer.counts[5]);
    impl_->source_dimensions.resize(layer.counts[3]);
    impl_->dimension_bounds=layer.bounds;impl_->object_bounds=std::move(layer.object_bounds);
    impl_->display_picking_index=std::move(layer.base_index);impl_->picking_metadata.reset();
    layer.restore_presentation();impl_->rebuild_sketch_interaction_mesh();
    impl_->candidates.clear();impl_->has_candidates_position=false;impl_->confirmed_candidate.reset();
    impl_->feature_hover_edge_indices.clear();impl_->feature_selected_edge_indices.clear();
    impl_->decals_dirty=true;++impl_->picker_overlay_revision;update();
}

bool MeshView::set_scene_annotation_mesh(kernel::ViewerMesh mesh) {
    if(impl_->deformation)return false;
    end_rigid_motion();
    impl_->rigid_translation_preview.reset();
    const bool profile=qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND");
    QElapsedTimer timer;if(profile)timer.start();
    const auto phase=[&](const char* name) {
        if(profile){std::fprintf(stderr,"Viewer scene annotations %s: %.3f ms\n",name,timer.nsecsElapsed()/1e6);timer.restart();}
    };
    const auto& refs=mesh.original_references;
    if(impl_->editing_sketch_layer||impl_->command_references||impl_->sketch_reference_edge_begin||
            !mesh.vertices.empty()||!mesh.triangles.empty()||!mesh.triangle_references.empty()||
            std::ranges::any_of(mesh.edges,[](const auto& edge){return !edge.overlay;})||
            refs.triangles.size()!=3*refs.triangle_references.size()||
            std::ranges::any_of(refs.triangles,[&](auto index){return index>=refs.vertices.size();}))return false;
    if(!impl_->scene_annotation_layer) {
        // Prepare a bounded annotation tail with the material publication.
        // The first Sketch must not relocate every component edge/face just
        // to append a few wires and Origin references. This is spare capacity,
        // never a limit on the authored annotation count.
        impl_->mesh.edges.reserve(impl_->mesh.edges.size()+256);
        impl_->mesh.points.reserve(impl_->mesh.points.size()+256);
        impl_->mesh.axes.reserve(impl_->mesh.axes.size()+128);
        auto& refs=impl_->mesh.original_references;
        refs.vertices.reserve(refs.vertices.size()+256);refs.triangles.reserve(refs.triangles.size()+768);
        refs.triangle_references.reserve(refs.triangle_references.size()+256);
        refs.edges.reserve(refs.edges.size()+256);refs.points.reserve(refs.points.size()+256);refs.axes.reserve(refs.axes.size()+128);
        auto presentation=std::apply([](const auto&... values){return std::tuple{values...};},impl_->presentation_fields());
        Impl::SceneAnnotationLayer layer;
        layer.display={ {},{},
            {impl_->mesh.edges.size(),impl_->mesh.points.size(),impl_->mesh.axes.size(),
             impl_->mesh.dimensions.size(),impl_->mesh.constraint_markers.size(),impl_->mesh.images.size()},
            impl_->display_picking_index,impl_->dimension_bounds,impl_->object_bounds,
            [state=impl_.get(),presentation=std::move(presentation)]{state->presentation_fields()=presentation;},{}};
        const auto& r=impl_->mesh.original_references;
        layer.references.prefix={r.vertices.size(),r.triangles.size(),r.triangle_references.size(),r.edges.size(),r.points.size(),r.axes.size()};
        impl_->scene_annotation_layer=std::move(layer);
    }
    auto& layer=*impl_->scene_annotation_layer;
    // Replace only this layer's small frame set. Preserve overlapping material
    // frames and restore them when an annotation is removed or replaced.
    for(const auto& [key,frame]:layer.displaced_frames) {
        if(frame)impl_->mesh.annotation_frames[key]=*frame;
        else impl_->mesh.annotation_frames.erase(key);
    }
    layer.displaced_frames.clear();
    for(const auto& [key,frame]:mesh.annotation_frames) {
        const auto previous=impl_->mesh.annotation_frames.find(key);
        layer.displaced_frames.emplace(key,previous==impl_->mesh.annotation_frames.end()
            ?std::nullopt:std::optional{previous->second});
        impl_->mesh.annotation_frames[key]=frame;
    }
    phase("baseline");
    layer.references.truncate(impl_->mesh.original_references);
    auto& reference=mesh.original_references;
    layer.references.reference_only=true;
    layer.references.visible_plane_borders.clear();
    for(const auto& edge:mesh.edges)if(edge.reference.semantic_key.starts_with("origin:plane:"))
        layer.references.visible_plane_borders.insert(edge_key(edge.reference));
    for(const auto& edge:mesh.edges)if(edge.reference.semantic_key.starts_with("origin:plane:")&&
            std::ranges::none_of(reference.edges,[&](const auto& item){return item.reference==edge.reference;}))
        reference.edges.push_back(edge);
    kernel::append_edge_midpoints(reference);
    layer.references.source={};
    layer.references.source.vertices=std::move(reference.vertices);
    layer.references.source.triangles=std::move(reference.triangles);
    layer.references.source.triangle_references=std::move(reference.triangle_references);
    layer.references.source.edges=std::move(reference.edges);
    layer.references.source.points=std::move(reference.points);
    layer.references.source.axes=std::move(reference.axes);
    layer.references.scale=std::numeric_limits<double>::quiet_NaN();
    layer.references.rescale(impl_->view_scale/std::max(impl_->reference_view_scale,1.0e-6F));
    layer.references.append(impl_->mesh.original_references);
    phase("references");
    impl_->dimension_bounds=layer.display.bounds;
    const auto extra_bounds=kernel::model_envelope(mesh);
    if(extra_bounds.valid)for(const auto& p:extra_bounds.corners())impl_->dimension_bounds.include(p);
    impl_->object_bounds=layer.display.object_bounds;
    for(auto& [key,bounds]:impl_->object_envelopes(mesh))if(!key.first.empty())impl_->object_bounds[key]=std::move(bounds);
    phase("bounds");
    impl_->source_dimensions.resize(layer.display.counts[3]);
    impl_->source_dimensions.insert(impl_->source_dimensions.end(),mesh.dimensions.begin(),mesh.dimensions.end());
    if(impl_->dimension_layout_resolver)for(auto& d:mesh.dimensions)
        if(!d.rotation_handle)if(auto layout=impl_->dimension_layout_resolver(d.reference))
            d=kernel::layout_dimension(d,impl_->object_bounds.contains({d.reference.owner_id,d.reference.instance_path})&&impl_->object_bounds.at({d.reference.owner_id,d.reference.instance_path}).valid?impl_->object_bounds.at({d.reference.owner_id,d.reference.instance_path}):impl_->dimension_bounds,*layout);
    const auto replace=[](auto& target,auto& suffix,std::size_t count) {
        target.resize(count);target.insert(target.end(),std::make_move_iterator(suffix.begin()),std::make_move_iterator(suffix.end()));
    };
    replace(impl_->mesh.edges,mesh.edges,layer.display.counts[0]);
    replace(impl_->mesh.points,mesh.points,layer.display.counts[1]);
    replace(impl_->mesh.axes,mesh.axes,layer.display.counts[2]);
    replace(impl_->mesh.dimensions,mesh.dimensions,layer.display.counts[3]);
    replace(impl_->mesh.constraint_markers,mesh.constraint_markers,layer.display.counts[4]);
    replace(impl_->mesh.images,mesh.images,layer.display.counts[5]);
    phase("display suffix");
    // Reuse the material broad phase. The small wire suffix is tested without
    // spatial culling, so edits never rebuild a tree over component triangles.
    if(layer.display.base_index)
        impl_->display_picking_index=layer.display.base_index->with_appended_edges(
            impl_->mesh.edges.size()-layer.display.counts[0]);
    else impl_->display_picking_index.emplace(impl_->mesh,layer.display.counts[0]);
    impl_->picking_metadata.reset();
    layer.display.restore_presentation();
    phase("index and presentation restore");
    impl_->rebuild_edge_presentation(layer.display.counts[0]);
    phase("edge presentation");
    impl_->rebuild_point_presentation(&layer.display.counts);
    phase("point presentation");
    impl_->rebuild_sketch_interaction_mesh();
    phase("Sketch interaction");
    impl_->reference_faces_dirty=true;impl_->face_boundaries.clear();
    impl_->candidates.clear();impl_->has_candidates_position=false;impl_->confirmed_candidate.reset();
    impl_->feature_hover_edge_indices.clear();impl_->feature_selected_edge_indices.clear();
    impl_->decals_dirty=true;++impl_->picker_overlay_revision;update();return true;
}

void MeshView::set_dimension_layout_editable(bool editable,
    std::function<bool(const kernel::EdgeReference&)> filter) {
    impl_->dimension_layout_editable=editable;
    impl_->dimension_layout_edit_filter=std::move(filter);
}
bool MeshView::dimension_layout_editable(const ViewerCandidate& candidate) const {
    return impl_->dimension_layout_editable && candidate.kind==CandidateKind::Dimension &&
        (!impl_->dimension_layout_edit_filter || impl_->dimension_layout_edit_filter(
            {candidate.owner_id,candidate.semantic_key,candidate.instance_path}));
}
std::optional<QPointF> MeshView::dimension_handle_position(const ViewerCandidate& candidate,int index)const {
    if(candidate.kind!=CandidateKind::Dimension||index<0||index>2)return {};
    const auto i=candidate.geometry_index;
    const auto* d=i<impl_->mesh.dimensions.size()?&impl_->mesh.dimensions[i]:i-impl_->mesh.dimensions.size()<impl_->transient_dimensions.size()?&impl_->transient_dimensions[i-impl_->mesh.dimensions.size()]:nullptr;
    if(!d||!impl_->show_dimensions||(impl_->dimension_visibility_filter&&!impl_->dimension_visibility_filter(*d)))return {};
    if(index==2&&d->kind==kernel::ViewerDimensionKind::Radius)return {};
    const auto mvp=impl_->projection(width(),height())*impl_->view();
    const auto project=[&](kernel::Vec3 p){auto q=mvp*QVector4D(p.x,p.y,p.z,1);if(std::abs(q.w())>1e-9)q/=q.w();return QPointF((q.x()+1)*width()/2.,(1-q.y())*height()/2.);};
    const auto text=dimension_label_text(*d);
    const auto layout=dimension_text_presentation(*d,project,font(),text,.5*logicalDpiX()/25.4,1.5,10,3,false,1.5*logicalDpiX()/25.4,impl_->active_sketch_owner_id.empty());
    return layout.valid?std::optional(layout.handles[index]):std::nullopt;
}
void MeshView::set_placement_origin_callbacks(std::function<std::optional<kernel::Vec3>()> provider,
    std::function<bool(kernel::Vec3,kernel::Vec3)> begin,OriginRayCallback move,std::function<void(bool)> finish) {
    impl_->placement_origin_dragging=false;
    impl_->placement_origin=std::move(provider);impl_->placement_origin_begin=std::move(begin);
    impl_->placement_origin_move=std::move(move);impl_->placement_origin_finish=std::move(finish);update();
}
std::optional<QPointF> MeshView::placement_origin_handle_position() const {
    if(!impl_->placement_origin||width()<=0||height()<=0)return {};
    const auto p=impl_->placement_origin();if(!p)return {};
    auto clip=impl_->projection(width(),height())*impl_->view()*QVector4D(p->x,p->y,p->z,1);
    if(clip.w()<=1e-9)return {};clip/=clip.w();
    return QPointF((clip.x()+1)*width()/2.,(1-clip.y())*height()/2.);
}
void MeshView::finish_motion_control(bool cancel) {
    if(!impl_->motion_control_dragging)return;
    impl_->motion_control_dragging=false;
    impl_->motion_control_moved=false;
    const auto finish=impl_->motion_control_finish;
    if(finish)finish(cancel);
    update();
}
void MeshView::set_motion_control_callbacks(std::function<std::optional<MotionControl>()> provider,
    std::function<bool(kernel::Vec3,kernel::Vec3)> begin,OriginRayCallback move,std::function<void(bool)> finish,
    std::function<bool(kernel::Vec3,kernel::Vec3)> center_begin,
    std::function<bool(std::size_t,kernel::Vec3,kernel::Vec3)> node_begin) {
    finish_motion_control(true);
    impl_->motion_control=std::move(provider);impl_->motion_control_begin=std::move(begin);
    impl_->motion_center_begin=std::move(center_begin);
    impl_->motion_node_begin=std::move(node_begin);
    impl_->motion_control_move=std::move(move);impl_->motion_control_finish=std::move(finish);update();
}
std::optional<QPointF> MeshView::motion_control_handle_position(bool center) const {
    if(!impl_->motion_control||width()<=0||height()<=0)return {};
    const auto control=impl_->motion_control();if(!control)return {};
    if(!control->show_lever)return {};
    if(center&&!control->center_grip)return {};
    return project_motion_control_point(center?*control->center_grip:control->grip);
}
std::vector<std::optional<QPointF>> MeshView::motion_node_positions() const {
    std::vector<std::optional<QPointF>> result;
    if(impl_->motion_control)if(const auto control=impl_->motion_control())for(const auto& node:control->nodes)result.push_back(project_motion_control_point(node.point));
    return result;
}
std::optional<QPointF> MeshView::project_motion_control_point(kernel::Vec3 p) const {
    auto clip=impl_->projection(width(),height())*impl_->view()*QVector4D(p.x,p.y,p.z,1);
    if(!std::isfinite(clip.w())||clip.w()<=1e-9)return {};clip/=clip.w();
    if(!std::isfinite(clip.x())||!std::isfinite(clip.y())||clip.z()<-1||clip.z()>1)return {};
    return QPointF((clip.x()+1)*width()/2.,(1-clip.y())*height()/2.);
}
void MeshView::set_symbol_handle_callbacks(std::function<std::optional<SymbolHandles>()> provider,
    std::function<void(const std::string&,int,kernel::Vec3,double)> move) {
    impl_->symbol_handles=std::move(provider);impl_->symbol_handle_move=std::move(move);update();
}
std::optional<kernel::AnnotationStroke> MeshView::symbol_handle_annotation()const {
    if(!impl_->show_symbols||!impl_->symbol_handles)return {};
    const auto handles=impl_->symbol_handles();if(!handles)return {};
    for(const auto* edges:{&impl_->transient_edges,&impl_->mesh.edges})for(const auto& edge:*edges)
        if(edge.annotation&&edge.annotation->role==1&&edge.reference.owner_id==handles->id) {
            const auto d=kernel::dimension_sub(edge.annotation->grip,handles->grip);
            if(kernel::dimension_dot(d,d)<1e-12)return edge.annotation;
        }
    return {};
}
std::optional<QPointF> MeshView::symbol_handle_position(int index)const {
    if(index<0||index>2)return {};
    const auto a=symbol_handle_annotation();if(!a)return {};
    update_annotation_presentation();
    const auto camera=impl_->view().inverted();const auto r=camera.mapVector(QVector3D(1,0,0)).normalized(),u=camera.mapVector(QVector3D(0,1,0)).normalized();
    const kernel::Vec3 right{r.x(),r.y(),r.z()},up{u.x(),u.y(),u.z()};
    const bool left=kernel::dimension_dot(kernel::dimension_sub(a->contact,a->grip),right)<=0;
    const auto p=kernel::annotation_handles(*a,right,up,left,true,true)[index];
    auto q=(impl_->projection(width(),height())*impl_->view())*QVector4D(p.x,p.y,p.z,1);
    if(std::abs(q.w())<1e-9)return {};q/=q.w();
    return QPointF((q.x()+1)*width()/2.,(1-q.y())*height()/2.);
}
void MeshView::set_object_frame_provider(std::function<std::map<kernel::ObjectEnvelopeKey,kernel::ModelEnvelope>(const kernel::ViewerMesh&,bool)> provider,bool completed){impl_->object_frame_provider=std::move(provider);impl_->object_frame_provider_completed=completed;}
void MeshView::set_dimension_layout_resolver(std::function<std::optional<kernel::DimensionLayout>(const kernel::EdgeReference&)> resolver){impl_->dimension_layout_resolver=std::move(resolver);}
void MeshView::set_dimension_layout_commit(std::function<void(const kernel::EdgeReference&,kernel::DimensionLayout)> commit){impl_->dimension_layout_commit=std::move(commit);}
std::optional<kernel::ViewerDimension> MeshView::dimension_source(const ViewerCandidate& c)const {
    if(c.kind!=CandidateKind::Dimension)return {};
    const auto i=c.geometry_index;
    if(i<impl_->source_dimensions.size())return impl_->source_dimensions[i];
    if(i-impl_->source_dimensions.size()<impl_->source_transient_dimensions.size())return impl_->source_transient_dimensions[i-impl_->source_dimensions.size()];
    return {};
}
kernel::ModelEnvelope MeshView::dimension_envelope()const{return impl_->dimension_bounds;}
void MeshView::set_dimension_frame_visible(bool visible){impl_->show_dimension_frame=visible;update();}

void MeshView::set_dimension_display_units(DimensionDisplayUnits units) {
    if(!std::isfinite(units.millimetres_per_unit)||units.millimetres_per_unit<=0||
        !std::isfinite(units.degrees_per_unit)||units.degrees_per_unit<=0)
        throw std::invalid_argument("Invalid dimension display units");
    if(impl_->dimension_units==units)return;
    impl_->dimension_units=std::move(units);update();
}
QString MeshView::dimension_label_text(const kernel::ViewerDimension& dimension)const {
    const auto label=dimension_unit_presentation(dimension,impl_->dimension_decimal_places,impl_->dimension_units);
    auto primary=QString::fromStdString(label.primary);
    if(label.style)primary=dimension_render_text(*label.style,std::move(primary));
    return dimension_secondary_text(std::move(primary),QString::fromStdString(label.secondary));
}

void MeshView::set_dimension_decimal_places(int decimal_places) {
    impl_->dimension_decimal_places = std::clamp(decimal_places, 0, 12);
    update();
}

int MeshView::dimension_decimal_places() const {
    return impl_->dimension_decimal_places;
}

std::array<float, 11> MeshView::camera_state() const {
    return {impl_->orientation.scalar(), impl_->orientation.x(),
            impl_->orientation.y(), impl_->orientation.z(), impl_->view_scale,
            static_cast<float>(impl_->pan_pixels.x()),
            static_cast<float>(impl_->pan_pixels.y()),
            impl_->reference_view_scale,impl_->orbit_center_offset.x(),
            impl_->orbit_center_offset.y(),impl_->orbit_center_offset.z()};
}

double MeshView::camera_field_of_view() const { return impl_->perspective_field_of_view; }
void MeshView::navigate_camera(const QPointF& pan,const QQuaternion& rotation,
    double logarithmic_scale,const QPointF& zoom_anchor,std::optional<kernel::Vec3> orbit_pivot) {
    if(!std::isfinite(pan.x())||!std::isfinite(pan.y())||!std::isfinite(logarithmic_scale)||
        !std::isfinite(zoom_anchor.x())||!std::isfinite(zoom_anchor.y())||
        !std::isfinite(rotation.scalar())||!std::isfinite(rotation.x())||
        !std::isfinite(rotation.y())||!std::isfinite(rotation.z())||rotation.lengthSquared()<1e-12F)return;
    if(orbit_pivot&&(!std::isfinite(orbit_pivot->x)||!std::isfinite(orbit_pivot->y)||!std::isfinite(orbit_pivot->z)))return;
    if(pan.isNull()&&rotation.isIdentity()&&logarithmic_scale==0)return;
    if(!pan.isNull()) {
        if(impl_->fly_navigation_enabled) {
            const auto inverse=impl_->orientation.inverted();
            const auto right=inverse.rotatedVector(QVector3D(1,0,0));
            const auto up=inverse.rotatedVector(QVector3D(0,1,0));
            const float distance_per_pixel=2*impl_->view_scale/std::max(1,height());
            impl_->fly_position+=-right*float(pan.x())*distance_per_pixel+up*float(pan.y())*distance_per_pixel;
        } else impl_->pan_pixels+=pan;
    }
    if(!rotation.isIdentity()) {
        const auto next=(rotation*impl_->orientation).normalized();
        if(!impl_->fly_navigation_enabled) {
            const auto pivot=orbit_pivot?QVector3D(orbit_pivot->x,orbit_pivot->y,orbit_pivot->z):impl_->center;
            const auto relative=impl_->center+impl_->orbit_center_offset-pivot;
            impl_->orbit_center_offset=pivot-impl_->center+next.inverted().rotatedVector(impl_->orientation.rotatedVector(relative));
        }
        impl_->orientation=next;
    }
    if(logarithmic_scale!=0) {
        if(impl_->fly_navigation_enabled&&impl_->projection_mode==ProjectionMode::Perspective) {
            const auto forward=impl_->orientation.inverted().rotatedVector(QVector3D(0,0,-1));
            const float distance=std::max(impl_->radius*.12F,impl_->view_scale*.08F);
            impl_->fly_position-=forward*float(logarithmic_scale/std::log(1.15))*distance;
        } else {
            const auto old_scale=impl_->view_scale;
            impl_->view_scale=std::clamp(float(impl_->view_scale*std::exp(std::clamp(logarithmic_scale,-20.,20.))),
                impl_->radius*.001F,impl_->radius*1000.F);
            if(old_scale>0) {
                const auto ratio=old_scale/impl_->view_scale;
                const QPointF center(width()*.5,height()*.5);
                impl_->pan_pixels=zoom_anchor-center-(zoom_anchor-center-impl_->pan_pixels)*ratio;
            }
            impl_->rescale_reference_helpers();
        }
    }
    impl_->candidates.clear();update();
}
void MeshView::set_camera_output_aspect(std::optional<double> aspect) {
    if(aspect&&(!std::isfinite(*aspect)||*aspect<=0))throw std::invalid_argument("Invalid camera output aspect");
    impl_->camera_output_aspect=aspect;update();
}
std::optional<QRectF> MeshView::camera_output_rect() const {
    if(!impl_->camera_output_aspect)return std::nullopt;
    return impl_->output_rect(width(),height());
}

std::array<float,4> MeshView::camera_viewport_anchor() const {
    return {float(impl_->resize_shift_pixels.x()),float(impl_->resize_shift_pixels.y()),
        float(width()),float(height())};
}

void MeshView::set_camera_viewport_anchor(const std::array<float,4>& state) {
    if(!std::ranges::all_of(state,[](float value){return std::isfinite(value);}))return;
    impl_->resize_shift_pixels={state[0],state[1]};
    if(impl_->preserve_screen_position_on_resize&&state[2]>0&&state[3]==height())
        impl_->resize_shift_pixels.rx()+=(state[2]-width())*.5;
    // A pending resizeGL must continue from this restored viewport, rather
    // than adding the previous document's resize a second time.
    impl_->viewport_width=width();impl_->viewport_height=std::max(1,height());
    impl_->candidates.clear();update();
}

void MeshView::set_camera_state(const std::array<float, 11>& state) {
    set_camera_state(state,impl_->perspective_field_of_view);
}

void MeshView::set_camera_state(const std::array<float, 11>& state,double field_of_view_degrees) {
    if (!std::all_of(state.begin(), state.end(), [](float value) {
            return std::isfinite(value);
        }) || state[4] <= 0.0F || !std::isfinite(field_of_view_degrees) ||
        field_of_view_degrees<1 || field_of_view_degrees>175) return;
    impl_->perspective_field_of_view=float(field_of_view_degrees);
    impl_->orientation = QQuaternion(state[0], state[1], state[2], state[3]).normalized();
    impl_->view_scale = state[4];
    impl_->pan_pixels = QPointF(state[5], state[6]);
    impl_->orbit_center_offset = QVector3D(state[8],state[9],state[10]);
    // reference_view_scale must be restored alongside view_scale so the
    // screen-constant origin axis/plane ratio (view_scale /
    // reference_view_scale) stays 1.0 across saves/undo/tab switches, not
    // just right after fit_all(). A missing/zero stored value falls back to
    // view_scale itself (equivalent to "just fit").
    impl_->reference_view_scale = state[7] > 0.0F ? state[7] : impl_->view_scale;
    impl_->reference_view_scale_initialized = true;
    if (impl_->fly_navigation_enabled) {
        impl_->place_fly_camera_at_orbit_position();
    }
    impl_->candidates.clear();
    impl_->rescale_reference_helpers();
    update();
}

void MeshView::set_camera_frame(const zima::kernel::Vec3& eye,
    const zima::kernel::Vec3& forward,const zima::kernel::Vec3& up,
    ProjectionMode mode,double frame_height,double field_of_view_degrees) {
    const auto vec=[](const auto& p){return QVector3D(float(p.x),float(p.y),float(p.z));};
    for(double value:{eye.x,eye.y,eye.z,forward.x,forward.y,forward.z,up.x,up.y,up.z,frame_height,field_of_view_degrees})
        if(!std::isfinite(value))throw std::invalid_argument("The current View camera is unavailable.");
    const auto f=vec(forward).normalized(),right=QVector3D::crossProduct(f,vec(up)).normalized();
    if(f.lengthSquared()<.5F||right.lengthSquared()<.5F||frame_height<=0||field_of_view_degrees<1||field_of_view_degrees>175)
        throw std::invalid_argument("The current View camera is unavailable.");
    const auto vertical=QVector3D::crossProduct(right,f).normalized();QMatrix3x3 basis;
    for(int i=0;i<3;++i){basis(i,0)=right[i];basis(i,1)=vertical[i];basis(i,2)=-f[i];}
    const auto q=QQuaternion::fromRotationMatrix(basis).conjugated();
    if(impl_->camera_animation){impl_->camera_animation->stop();impl_->camera_animation=nullptr;}
    impl_->fly_navigation_enabled=false;impl_->projection_mode=mode;impl_->resize_shift_pixels={};
    const float distance=std::max(impl_->radius*2.F,1.F);
    const auto offset=vec(eye)+f*distance-impl_->center;
    const auto scale=mode==ProjectionMode::Orthographic?float(frame_height*.5):
        distance*float(std::tan(field_of_view_degrees*std::numbers::pi/360.));
    set_camera_state({q.scalar(),q.x(),q.y(),q.z(),scale,0,0,scale,offset.x(),offset.y(),offset.z()},field_of_view_degrees);
}

std::vector<CandidateKind> MeshView::selection_contract() const {
    return impl_->allowed_kinds;
}

std::function<bool(const ViewerCandidate&)> MeshView::candidate_filter() const {
    return impl_->candidate_filter;
}

void MeshView::set_selection_filter(SelectionFilter filter) {
    if (impl_->selection_filter == filter) return;
    impl_->selection_filter = filter;
    if(!impl_->active_sketch_owner_id.empty()&&!impl_->sketch_reference_entry)return;
    clear_selection();
    if (impl_->empty_confirmation_callback) impl_->empty_confirmation_callback();
}

SelectionFilter MeshView::selection_filter() const { return impl_->selection_filter; }

void MeshView::set_placement_route_offers(bool enabled) {
    impl_->offer_placement_routes=enabled;
    impl_->candidates.clear();
}

void MeshView::set_placement_midpoint_offers(bool enabled) {
    impl_->offer_placement_midpoints=enabled;
    impl_->candidates.clear();
}

void MeshView::set_selection_contract(std::vector<CandidateKind> allowed_kinds) {
    end_rigid_motion();
    impl_->visible_reference_selection=false;
    impl_->visible_reference_faces_first=false;
    impl_->placement_reference_selection=false;
    impl_->suspended_selection_kinds.reset();
    impl_->offer_placement_routes=false;
    impl_->offer_placement_midpoints=false;
    impl_->allowed_kinds = std::move(allowed_kinds);
    impl_->candidate_filter = {};
    impl_->candidate_priority = {};
    impl_->thread_bands.clear();
    impl_->candidates.clear();
    impl_->active_candidate = 0;
    impl_->confirmed_candidate.reset();
    impl_->selected_container_origin_id.clear();
    update();
}

void MeshView::set_visible_reference_selection(bool enabled,bool prefer_faces) {
    prefer_faces=enabled&&prefer_faces;
    if(!impl_->placement_reference_selection&&impl_->visible_reference_selection==enabled&&impl_->visible_reference_faces_first==prefer_faces)return;
    impl_->placement_reference_selection=false;
    impl_->visible_reference_selection=enabled;
    impl_->visible_reference_faces_first=prefer_faces;
    impl_->candidates.clear();impl_->has_candidates_position=false;
    impl_->active_candidate=0;update();
}

void MeshView::set_placement_reference_selection() {
    set_visible_reference_selection(true);
    impl_->placement_reference_selection=true;
    impl_->candidates.clear();impl_->has_candidates_position=false;
}

void MeshView::set_selection_suspended(bool suspended) {
    if(suspended==impl_->suspended_selection_kinds.has_value())return;
    if(suspended) {
        impl_->suspended_selection_kinds=std::move(impl_->allowed_kinds);
        impl_->allowed_kinds.clear();
    } else {
        impl_->allowed_kinds=std::move(*impl_->suspended_selection_kinds);
        impl_->suspended_selection_kinds.reset();
    }
    impl_->candidates.clear();
    impl_->has_candidates_position=false;
    impl_->active_candidate=0;
    impl_->confirmed_candidate.reset();
    impl_->selected_container_origin_id.clear();
    update();
}

void MeshView::set_geometry_editing_presentation(bool editing,
        const std::string& curve_owner, const std::string& instance_path) {
    if(impl_->geometry_editing_presentation==editing &&
       impl_->editing_curve_owner==curve_owner && impl_->editing_curve_path==instance_path)return;
    impl_->geometry_editing_presentation=editing;
    impl_->editing_curve_owner=editing?curve_owner:std::string{};
    const auto previous_path=impl_->editing_curve_path;
    impl_->editing_curve_path=editing?instance_path:std::string{};
    if(previous_path!=impl_->editing_curve_path&&!impl_->active_sketch_owner_id.empty()) {
        impl_->rebuild_sketch_interaction_mesh();
        impl_->candidates.clear();impl_->has_candidates_position=false;
        impl_->confirmed_candidate.reset();
    }
    update();
}
bool MeshView::sketch_hv_swapped(const std::string& owner,const std::string& path) const {
    if(owner.empty())return false;
    const auto key=std::pair{owner,path};auto [entry,inserted]=impl_->sketch_hv_mapping.try_emplace(key,false);
    const kernel::ViewerAxis *x=nullptr,*y=nullptr;
    for(const auto& axis:impl_->mesh.axes)if(axis.reference.owner_id==owner&&axis.reference.instance_path==path) {
        if(axis.reference.semantic_key=="sketch_axis:x")x=&axis;
        else if(axis.reference.semantic_key=="sketch_axis:y")y=&axis;
    }
    if(!x||!y)return entry->second;
    const auto rotated=[&](const auto& v){return impl_->orientation.rotatedVector(QVector3D(v.x,v.y,v.z));};
    const bool next=sketch_hv_swap_for_view(rotated(x->direction),rotated(y->direction),entry->second);
    if(next!=entry->second) {
        entry->second=next;
        if(impl_->sketch_hv_changed&&!impl_->sketch_hv_notification_pending) {
            impl_->sketch_hv_notification_pending=true;
            QTimer::singleShot(0,const_cast<MeshView*>(this),[this]{
                impl_->sketch_hv_notification_pending=false;
                if(impl_->sketch_hv_changed)impl_->sketch_hv_changed();
            });
        }
    }
    return entry->second;
}
std::string MeshView::sketch_hv_label(std::string label,const std::string& owner,const std::string& path) const {
    if((label=="H"||label=="V")&&sketch_hv_swapped(owner,path))return label=="H"?"V":"H";
    return label;
}
void MeshView::set_sketch_hv_changed_callback(std::function<void()> callback) {
    impl_->sketch_hv_changed=std::move(callback);
}

void MeshView::set_editing_control_polygon(std::string curve) {
    impl_->editing_polygon=std::move(curve);
    update();
}

void MeshView::set_tangent_preview(std::optional<TangentPreview> preview) {
    if(preview&&impl_->transient_point_transform) {
        for(auto& p:preview->wire)p=impl_->transient_point_transform(p);
        for(auto& p:preview->grips)p=impl_->transient_point_transform(p);
    }
    impl_->tangent=std::move(preview);
    update();
}

std::array<std::optional<QPointF>,2> MeshView::tangent_grip_positions() const {
    if(!impl_->tangent||impl_->tangent->owner!=impl_->active_sketch_owner_id)return {};
    return {project_motion_control_point(impl_->tangent->grips[0]),
            project_motion_control_point(impl_->tangent->grips[1])};
}

void MeshView::set_active_sketch_owner(std::string owner_id,bool reference_entry,SplineMarkers markers) {
    impl_->fit_points.clear();
    impl_->fit_points.insert(markers.fit_points.begin(),markers.fit_points.end());
    impl_->tangent_contacts=std::move(markers.tangent_contacts);
    impl_->control_points.clear();
    impl_->control_polygons=std::move(markers.polygons);
    for(const auto& polygon:impl_->control_polygons)
        impl_->control_points.insert(polygon.points.begin(),polygon.points.end());
    if(owner_id!=impl_->active_sketch_owner_id) {
        impl_->tangent.reset();
        impl_->editing_polygon.clear();
    }
    if(owner_id.empty()||!reference_entry)set_sketch_reference_edges({});
    if (impl_->active_sketch_owner_id == owner_id&&impl_->sketch_reference_entry==reference_entry) return;
    impl_->active_sketch_owner_id = std::move(owner_id);
    impl_->sketch_reference_entry=reference_entry;
    impl_->rebuild_sketch_interaction_mesh();
    impl_->candidates.clear();
    impl_->active_candidate = 0;
    impl_->confirmed_candidate.reset();
    update();
}

bool MeshView::advances_selection_on_hover() const {
    return impl_->advance_selection_on_hover;
}

void MeshView::set_candidate_filter(
    std::function<bool(const ViewerCandidate&)> candidate_filter, bool advance_on_hover) {
    impl_->advance_selection_on_hover = advance_on_hover;
    impl_->candidate_filter = std::move(candidate_filter);
    impl_->candidates.clear();
    impl_->active_candidate = 0;
    impl_->confirmed_candidate.reset();
    impl_->selected_container_origin_id.clear();
    update();
}

void MeshView::set_container_selection_parent_provider(
        std::function<std::optional<ContainerSelectionGroup>(const ViewerCandidate&)> provider) {
    impl_->container_selection_parent=std::move(provider);
    reset_candidate_cycle();
}

void MeshView::set_thread_pick_bands(std::vector<ThreadPickBand> bands) {
    impl_->thread_bands=std::move(bands);
    impl_->candidates.clear();
}

void MeshView::set_candidate_priority(
    std::function<int(const ViewerCandidate&)> candidate_priority) {
    impl_->candidate_priority = std::move(candidate_priority);
    impl_->candidates.clear();
    impl_->active_candidate = 0;
    impl_->confirmed_candidate.reset();
    impl_->selected_container_origin_id.clear();
    update();
}

void MeshView::confirm_result_body() {
    if (impl_->mesh.triangles.empty()) {
        clear_selection();
        return;
    }
    // An empty-path Occurrence is never produced by ordinary hover.  It is a
    // deliberate Tree-only presentation token meaning "all displayed result
    // faces of this Part", while persisted leaf Containers remain the only
    // candidates offered under the pointer.
    impl_->candidates.clear();
    impl_->active_candidate = 0;
    impl_->confirmed_candidate = ViewerCandidate{
        CandidateKind::Occurrence, 0.0, 0, {}, {}, {},
        CandidateGeometry::Display};
    update();
}

std::optional<ViewerCandidate> MeshView::confirmed_candidate() const {
    return impl_->confirmed_candidate;
}

std::optional<ViewerCandidate> MeshView::hovered_candidate() const {
    if (impl_->confirmed_candidate || impl_->candidates.empty() ||
        impl_->active_candidate >= impl_->candidates.size()) return std::nullopt;
    return impl_->candidates[impl_->active_candidate];
}

std::optional<ViewerCandidate> MeshView::offered_candidate() const {
    if (impl_->candidates.empty() ||
        impl_->active_candidate >= impl_->candidates.size()) return std::nullopt;
    return impl_->candidates[impl_->active_candidate];
}

std::vector<ViewerCandidate> MeshView::selection_candidates_at(
    const QPointF& position) const {
    return selection_candidates_at_impl(position,false);
}

std::vector<ViewerCandidate> MeshView::selection_candidates_at_impl(
    const QPointF& position, bool first_only, bool* complete) const {
    static const bool profile=qEnvironmentVariableIsSet("ZIMA_CPP_PICK_PHASES");
    QElapsedTimer pick_clock;if(profile)pick_clock.start();
    const auto pick_phase=[&](const char* name,std::size_t count) {
        if(!profile)return;
        const auto ms=pick_clock.nsecsElapsed()/1.e6;pick_clock.restart();
        if(ms>25.)std::fprintf(stderr,"Pick phase %s visible=%d first=%d count=%zu ms=%.3f\n",
            name,impl_->visible_reference_selection,first_only,count,ms);
    };
    if(complete)*complete=true;
    if(impl_->rigid_motion||impl_->deformation)return {};
    // Explicit probing owns the displayed result geometry. Outside probing,
    // stationary load/restraint annotations retain their ordinary selection.
    if(!impl_->result_displacements.empty()&&impl_->result_probe)return {};
    update_annotation_presentation();
    // Interactive endpoint numbers own their visible text bounds.  Keep the
    // public candidate query consistent with mouse handling so callers never
    // receive a model/dimension candidate which a real click cannot select.
    if (interactive_label_at(position)) return {};
    if (width() <= 0 || height() <= 0 || (impl_->allowed_kinds.empty() && !impl_->component_origin_handle)) {
        return {};
    }
    const auto ray = ray_at(position);
    if (!ray) return {};
    const auto& [ray_origin, ray_direction] = *ray;
    if(impl_->command_snap_point_provider)
        impl_->command_snap_points=impl_->command_snap_point_provider(ray_origin,ray_direction);
    const auto sketch_owned_kind = [](CandidateKind kind) {
        return kind == CandidateKind::SketchPoint ||
            kind == CandidateKind::SketchSegment ||
            kind == CandidateKind::SketchCurve ||
            kind == CandidateKind::SketchAxis ||
            kind == CandidateKind::SketchConstraint ||
            kind == CandidateKind::SketchText ||
            kind == CandidateKind::SketchExternalReference ||
            kind == CandidateKind::SketchTrimPiece ||
            kind == CandidateKind::Dimension;
    };
    const bool sketch_only = !impl_->active_sketch_owner_id.empty() &&
        std::ranges::all_of(impl_->allowed_kinds,[&](CandidateKind kind) {
            return sketch_owned_kind(kind)||(impl_->sketch_interaction_covers_annotations&&
                (kind==CandidateKind::Symbol||kind==CandidateKind::TemplateImage||kind==CandidateKind::TemplateRegion));
        });
    // Use logical pixels so the Sketcher's capture radius follows zoom and DPI.
    const double world_tolerance =
        world_tolerance_for_pixels((sketch_only ? 11.0 : 9.0) * devicePixelRatioF());
    if(!sketch_only&&!impl_->display_picking_index)impl_->display_picking_index.emplace(impl_->mesh);
    std::optional<ReferencePickQuery> reference_query;
    if(impl_->visible_reference_selection&&!sketch_only) {
        auto& query=reference_query.emplace();
        query.placement_axes=impl_->placement_reference_selection;
        query.occluders=&impl_->mesh;query.occluder_index=&*impl_->display_picking_index;
        const auto offered=[&](CandidateKind kind) {
            return std::ranges::find(impl_->allowed_kinds,kind)!=impl_->allowed_kinds.end()&&
                matches_selection_filter(ViewerCandidate{kind},impl_->selection_filter);
        };
        query.faces=impl_->display_mode!=DisplayMode::Wire&&offered(CandidateKind::Face);
        query.occluded_faces=true;
        query.edges=offered(CandidateKind::Edge)||offered(CandidateKind::Plane)||offered(CandidateKind::Axis)||
            offered(CandidateKind::SketchSegment)||offered(CandidateKind::SketchCurve)||offered(CandidateKind::SketchExternalReference);
        query.points=offered(CandidateKind::Vertex)||offered(CandidateKind::SketchPoint)||
            impl_->selection_filter==SelectionFilter::Origins||offered(CandidateKind::SketchExternalReference);
        query.axes=offered(CandidateKind::Axis)||offered(CandidateKind::SketchAxis);
        query.material_edges=impl_->display_mode!=DisplayMode::Shaded;
        query.occlude=impl_->display_mode!=DisplayMode::Wire&&impl_->display_mode!=DisplayMode::HiddenEdges;
        if(impl_->projection_mode==ProjectionMode::Perspective) {
            const auto eye=impl_->view().inverted().map(QVector3D{});
            query.perspective_eye=kernel::Vec3{eye.x(),eye.y(),eye.z()};
        }
        // Reuse the renderer's current alpha batches, including inherited
        // occurrence/face styles. Camera or filter changes never rebuild them.
        if(query.faces) {
            impl_->prepare_surface_batches();
            query.surface_alpha=[this](std::size_t triangle) {
                return impl_->surface_alpha(triangle);
            };
        }
    }
    const bool nearby=reference_query && impl_->placement_reference_selection &&
        impl_->selection_filter==SelectionFilter::All &&
        impl_->active_sketch_owner_id.empty() && impl_->candidate_priority;
    constexpr double radius=4.;
    const bool prefix=nearby&&first_only&&!impl_->component_origin_handle;
    if(prefix) {
        reference_query->occluded_faces=false;
        reference_query->display_prefix=true;
    }
    // Orthographic rays have a constant pixel scale. Keep the normal broad
    // phase for perspective and for the complete right-click cycle.
    const double pick_tolerance=prefix&&impl_->projection_mode==ProjectionMode::Orthographic
        ?world_tolerance_for_pixels(radius+.1):world_tolerance;
    const bool reference_faces_only=reference_query&&reference_query->faces&&!reference_query->edges&&
        !reference_query->points&&!reference_query->axes;
    if(first_only&&reference_query&&reference_query->faces&&
            (reference_faces_only||(impl_->visible_reference_faces_first&&
                impl_->selection_filter==SelectionFilter::All&&impl_->candidate_priority))&&
            impl_->active_sketch_owner_id.empty()&&!impl_->component_origin_handle&&
            std::ranges::find(impl_->allowed_kinds,CandidateKind::TemplateRegion)==impl_->allowed_kinds.end()) {
        // The nearest eligible face is the prefix of the complete depth cycle.
        // Keep hover inexpensive; RMB requests rear faces as well. If the
        // foreground is ineligible, fall through to the complete displayed
        // geometry so a covered active Body is still selectable.
        auto face_query=*reference_query;
        face_query.occluded_faces=false;
        face_query.edges=face_query.points=face_query.axes=false;
        auto faces=ordered_viewer_candidates(impl_->mesh,impl_->persisted_reference_mesh,
            ray_origin,ray_direction,world_tolerance,impl_->offer_result_faces,false,false,
            &*impl_->display_picking_index,nullptr,{},nullptr,nullptr,&face_query);
        if(impl_->candidate_priority)std::stable_sort(faces.begin(),faces.end(),[&](const auto& a,const auto& b) {
            return impl_->candidate_priority(a)<impl_->candidate_priority(b);
        });
        for(const auto& face:faces) {
            if(face.kind!=CandidateKind::Face||face.geometry!=CandidateGeometry::Display||
                    (!reference_faces_only&&impl_->candidate_priority(face)>=0))continue;
            if(!impl_->origin_visible({face.owner_id,face.semantic_key,face.instance_path})||
                    (impl_->candidate_filter&&!impl_->candidate_filter(face)))continue;
            if(complete)*complete=false;
            pick_phase("preferred-face",1);
            return {face};
        }
    }
    const bool faces_only=reference_query&&reference_query->faces&&!reference_query->edges&&
        !reference_query->points&&!reference_query->axes;
    if(!sketch_only&&!faces_only&&!impl_->picking_metadata)
        impl_->picking_metadata.emplace(impl_->mesh,impl_->persisted_reference_mesh,
            impl_->display_picking_index?&*impl_->display_picking_index:nullptr,
            impl_->reference_picking_index?&*impl_->reference_picking_index:nullptr);
    auto candidates = sketch_only
        ? ordered_viewer_candidates(
            impl_->sketch_interaction_mesh, zima::kernel::ViewerMesh{},
            ray_origin, ray_direction, world_tolerance)
        : ordered_viewer_candidates(
            impl_->mesh, impl_->persisted_reference_mesh,
            ray_origin, ray_direction, pick_tolerance, impl_->offer_result_faces,impl_->offer_original_containers,impl_->offer_original_faces,
            impl_->display_picking_index?&*impl_->display_picking_index:nullptr,
            impl_->reference_picking_index?&*impl_->reference_picking_index:nullptr,
            [this](const auto& edge){return !is_sketch_wire_edge(edge)||impl_->sketch_wire_visible(edge);},
            impl_->picking_metadata?&*impl_->picking_metadata:nullptr,nullptr,reference_query?&*reference_query:nullptr,impl_->thread_bands);
    if(!sketch_only&&!reference_query)for(const auto index:impl_->presentation_render_markers) {
        const auto& edge=impl_->mesh.edges[index];
        const auto polygon=render_marker_polygon(impl_->mesh,edge,impl_->view(),impl_->projection(width(),height()),width(),height());
        if(!render_marker_hit(polygon,position))continue;
        if(std::ranges::any_of(candidates,[&](const auto& item) {
            return item.kind==CandidateKind::Container&&item.owner_id==edge.display_owner_id&&
                item.instance_path==edge.reference.instance_path;
        }))continue;
        candidates.insert(candidates.begin(),{CandidateKind::Container,0.,index,edge.display_owner_id,{},
            edge.reference.instance_path,CandidateGeometry::Display});
    }
    pick_phase("base-candidates",candidates.size());
    if(!sketch_only&&impl_->sketch_reference_edge_begin) {
        const auto hits=ordered_edge_candidates(impl_->sketch_reference_curves,ray_origin,ray_direction,world_tolerance);
        for(const auto& hit:hits) {
            ViewerCandidate candidate{CandidateKind::Edge,hit.distance,*impl_->sketch_reference_edge_begin+hit.edge,
                hit.reference.owner_id,hit.reference.semantic_key,hit.reference.instance_path,CandidateGeometry::OriginalReference};
            const auto position=std::find_if(candidates.begin(),candidates.end(),[&](const auto& other) {
                return other.kind==CandidateKind::Face||other.kind==CandidateKind::Plane||
                    other.kind==CandidateKind::Container||other.kind==CandidateKind::Occurrence||
                    (other.kind==CandidateKind::Edge&&other.distance>candidate.distance);
            });
            candidates.insert(position,std::move(candidate));
        }
    }
    const auto append_reference_layer=[&](CommandReferenceLayer& layer) {
        layer.rescale(impl_->view_scale/std::max(impl_->reference_view_scale,1.0e-6F));
        for(auto& candidate:layer.candidates(ray_origin,ray_direction,world_tolerance,
                layer.reference_only&&impl_->offer_original_containers,
                !layer.reference_only||impl_->offer_original_faces,
                (layer.reference_only||reference_query)&&impl_->picking_metadata?&*impl_->picking_metadata:nullptr,
                reference_query?&*reference_query:nullptr)) {
            const auto position=std::find_if(candidates.begin(),candidates.end(),[&](const auto& other) {
                if(other.kind==CandidateKind::Container&&other.semantic_key=="point")return false;
                if(candidate.kind==CandidateKind::Container&&candidate.semantic_key=="point")return true;
                const auto priority=viewer_candidate_priority(candidate),other_priority=viewer_candidate_priority(other);
                return other_priority>priority||(other_priority==priority&&other.distance>candidate.distance+1e-9);
            });
            candidates.insert(position,std::move(candidate));
        }
    };
    if(!sketch_only&&impl_->scene_annotation_layer)append_reference_layer(impl_->scene_annotation_layer->references);
    if(!sketch_only&&impl_->command_references)append_reference_layer(*impl_->command_references);
    pick_phase("reference-layers",candidates.size());
    if(!sketch_only&&impl_->sheet_container_picking_index&&
            std::ranges::find(impl_->allowed_kinds,CandidateKind::Container)!=impl_->allowed_kinds.end()) {
        const auto visible=ordered_ray_candidates(impl_->mesh,ray_origin,ray_direction,true,
            impl_->display_picking_index?&*impl_->display_picking_index:nullptr);
        const auto sheets=ordered_ray_candidates(impl_->sheet_container_pick_mesh,ray_origin,ray_direction,false,
            &*impl_->sheet_container_picking_index);
        for(const auto& hit:sheets) {
            const double tolerance=1e-8*std::max(1.,std::abs(hit.distance));
            if(std::ranges::none_of(visible,[&](const auto& face) {
                    return std::abs(face.distance-hit.distance)<=tolerance;
                }))continue;
            const auto& owner=hit.reference.display_owner_id.empty()
                ?hit.reference.sheet_owner:hit.reference.display_owner_id;
            const auto duplicate=std::ranges::find_if(candidates,[&](const auto& candidate) {
                return candidate.kind==CandidateKind::Container&&
                    candidate.owner_id==owner&&
                    candidate.instance_path==hit.reference.instance_path;
            });
            if(duplicate!=candidates.end()) {
                if(!duplicate->marker_derived)continue;
                candidates.erase(duplicate);
            }
            candidates.insert(candidates.begin(),ViewerCandidate{CandidateKind::Container,
                hit.distance,hit.triangle,owner,{},
                hit.reference.instance_path,CandidateGeometry::Display});
        }
    }
    if (sketch_only) {
        for (auto& candidate : candidates) {
            const std::vector<std::size_t>* indices = nullptr;
            switch (candidate.kind) {
                case CandidateKind::SketchPoint:
                    indices = &impl_->sketch_point_indices;
                    break;
                case CandidateKind::SketchAxis:
                    indices = &impl_->sketch_axis_indices;
                    break;
                case CandidateKind::Dimension:
                    indices = &impl_->sketch_dimension_indices;
                    break;
                case CandidateKind::SketchConstraint:
                    indices = &impl_->sketch_constraint_indices;
                    break;
                case CandidateKind::SketchExternalReference:
                    indices = candidate.semantic_key.starts_with(
                            "external_point:") ||
                        candidate.semantic_key.starts_with(
                            "sketch_midpoint:") ||
                        candidate.semantic_key.starts_with(
                            "sketch_intersection:") ||
                        candidate.semantic_key.starts_with(
                            "sketch_curve_keypoint:")
                        ? &impl_->sketch_point_indices
                        : &impl_->sketch_edge_indices;
                    break;
                default:
                    indices = &impl_->sketch_edge_indices;
                    break;
            }
            if (candidate.geometry_index < indices->size()) {
                candidate.geometry_index =
                    (*indices)[candidate.geometry_index];
            }
        }
    }

    if (!impl_->command_snap_points.empty()) {
        zima::kernel::ViewerMesh command_mesh;
        command_mesh.points=impl_->command_snap_points;
        auto command_candidates=ordered_viewer_candidates(command_mesh,
            zima::kernel::ViewerMesh{},ray_origin,ray_direction,world_tolerance);
        for(auto& candidate:command_candidates)
            candidate.geometry_index+=impl_->mesh.points.size();
        candidates.insert(candidates.begin(),command_candidates.begin(),command_candidates.end());
    }

    // Dimensions are painted as a screen-space annotation. Their text,
    // witness lines and leaders therefore cannot be picked reliably by the
    // world-space ray test alone (and the text was not represented there at
    // all). Add those same visible parts to this one common candidate list,
    // which is subsequently consumed unchanged by hover, LMB, RMB and double
    // click.
    const QMatrix4x4 mvp = impl_->projection(width(), height()) * impl_->view();
    const auto project = [&](const zima::kernel::Vec3& point) {
        QVector4D clip = mvp * QVector4D(point.x, point.y, point.z, 1.0F);
        if (std::abs(clip.w()) > 1.0e-9F) clip /= clip.w();
        return QPointF((clip.x() + 1.0F) * width() / 2.0F,
            (1.0F - clip.y()) * height() / 2.0F);
    };
    FemSymbolLayout fem_layout(impl_->view());
    if(!sketch_only&&!reference_query){
        std::vector<std::pair<double,std::size_t>> hits;
        for(const auto index:impl_->presentation_annotation_edges){
            const auto& edge=impl_->mesh.edges[index];
            if(!fem_symbol(edge))continue;
            fem_layout.record(edge);
            const double distance=fem_layout.distance(edge,position,project);
            if(distance<=5.)hits.emplace_back(distance,index);
        }
        // Keep the node directly under the pointer available before its
        // attached support. Order overlapping glyphs by actual stroke distance.
        std::ranges::sort(hits);
        auto at=std::find_if(candidates.begin(),candidates.end(),[](const auto& c){
            return c.kind!=CandidateKind::SketchPoint&&c.kind!=CandidateKind::Vertex;
        });
        for(const auto& [distance,index]:hits){
            const auto& edge=impl_->mesh.edges[index];
            if(std::ranges::any_of(candidates,[&](const auto& c){
                return c.kind==CandidateKind::Container&&c.owner_id==edge.display_owner_id&&
                       c.instance_path==edge.reference.instance_path;
            }))continue;
            at=candidates.insert(at,ViewerCandidate{CandidateKind::Container,0.,index,edge.display_owner_id,{},
                edge.reference.instance_path,CandidateGeometry::Display})+1;
        }
    }
    const QFontMetricsF metrics(font());
    constexpr double hit_radius = 9.0;
    const std::size_t persisted_dimension_count = impl_->mesh.dimensions.size();
    const std::size_t displayed_dimension_count =
        persisted_dimension_count + impl_->transient_dimensions.size();
    std::set<std::size_t> direct_dimension_text_hits;
    for (std::size_t index = 0; index < displayed_dimension_count; ++index) {
        const auto& dimension = index < persisted_dimension_count
            ? impl_->mesh.dimensions[index]
            : impl_->transient_dimensions[index - persisted_dimension_count];
        if(impl_->dimension_visibility_filter&&!impl_->dimension_visibility_filter(dimension))continue;
        const QPointF witness_first = project(dimension.witness_first);
        const QPointF witness_second = project(dimension.witness_second);
        const QPointF line_first = project(dimension.line_first);
        const QPointF line_second = project(dimension.line_second);
        const auto text=dimension_label_text(dimension);
        const auto layout=dimension_text_presentation(dimension,project,font(),text,.5*logicalDpiX()/25.4,1.5,10,3,false,1.5*logicalDpiX()/25.4,impl_->active_sketch_owner_id.empty());
        if(!layout.valid) {
            std::erase_if(candidates,[index](const auto& c){return c.kind==CandidateKind::Dimension && c.geometry_index==index;});
            continue;
        }
        QTransform text_transform;text_transform.translate(layout.text_baseline.x(),layout.text_baseline.y());text_transform.rotate(layout.text_angle);
        auto text_bounds=text_transform.mapRect(dimension_text_box(font(),text,0,kernel::dimension_is_basic(dimension)));
        if (!dimension.rotation_handle && text_bounds.contains(position)) direct_dimension_text_hits.insert(index);
        text_bounds.adjust(-hit_radius,-hit_radius,hit_radius,hit_radius);
        // A dimension is an editable annotation, not selectable model
        // geometry. Offer it only over its visible text; witness/leader/arc
        // strokes remain available to the geometry underneath and therefore
        // cannot steal hover from edges, faces or reference planes.
        const bool hit = dimension.rotation_handle
            ? QLineF(position, layout.handles[0]).length() <= hit_radius
            : text_bounds.contains(position);
        if (!hit) continue;
        std::erase_if(candidates, [index](const auto& candidate) {
            return candidate.kind == CandidateKind::Dimension &&
                candidate.geometry_index == index;
        });
        // A dimension witness commonly terminates exactly on a Sketch point.
        // Keep the point first so a normal press can drag geometry; the same
        // Dimension remains immediately behind it for RMB cycling and can be
        // selected directly on its line, leader or text away from the point.
        const bool direct_text=direct_dimension_text_hits.contains(index);
        const auto insertion = std::find_if(candidates.begin(), candidates.end(),
            [&](const auto& candidate) {
                if(candidate.kind==CandidateKind::SketchPoint)return false;
                // Actual value text takes precedence over another label's
                // expanded hit tolerance. Otherwise adjacent radius/depth
                // labels can open the neighbour despite clicking the value.
                return direct_text||candidate.kind!=CandidateKind::Dimension||
                    !direct_dimension_text_hits.contains(candidate.geometry_index);
            });
        candidates.insert(insertion, ViewerCandidate{
            CandidateKind::Dimension, 0.0, index,
            dimension.reference.owner_id, dimension.reference.semantic_key,
            dimension.reference.instance_path});
    }
    // Constraint labels sharing one geometric anchor are painted in separate
    // slots to the right (for example C T). Pick those actual visible slots,
    // not only the common invisible anchor, so the second and later relation
    // can be hovered and selected directly.
    auto constraint_font = font();
    constraint_font.setBold(true);
    const QFontMetricsF constraint_metrics(constraint_font);
    std::map<std::pair<int, int>, int> constraint_slots;
    // Member result badges are centred circles. Support and load labels use
    // the actual text bounds. Neither uses the Sketcher's relation corridor.
    std::erase_if(candidates,[&](const auto& c){
        if(c.kind!=CandidateKind::SketchConstraint)return false;
        if(c.semantic_key=="fem:wire-sign"||c.semantic_key=="fem:label"||c.owner_id.starts_with("wire:condition:"))return true;
        // The broad-phase ray also hits relations at twice the geometry
        // radius. Keep this fallback local to the shared anchor. Farther
        // away, only the painted individual label slots below should win.
        return sketch_only&&c.owner_id==impl_->active_sketch_owner_id&&
            c.geometry_index<impl_->mesh.constraint_markers.size()&&
            QLineF(project(impl_->mesh.constraint_markers[c.geometry_index].position),position).length()>hit_radius;
    });
    for (std::size_t index = 0;
         index < impl_->mesh.constraint_markers.size(); ++index) {
        const auto& marker = impl_->mesh.constraint_markers[index];
        const QPointF anchor = fem_layout.label(marker,project);
        if(marker.reference.semantic_key=="fem:wire-sign"){
            if(QLineF(anchor,position).length()<=9.)
                candidates.insert(candidates.begin(),ViewerCandidate{CandidateKind::SketchConstraint,0.,index,
                    marker.reference.owner_id,marker.reference.semantic_key,marker.reference.instance_path});
            continue;
        }
        const auto key = std::pair{
            static_cast<int>(std::lround(anchor.x())),
            static_cast<int>(std::lround(anchor.y()))};
        const int slot = constraint_slots[key]++;
        if (marker.reference.semantic_key.starts_with("offset:")) continue;
        const QPointF baseline = anchor + QPointF(7.0 + slot * 16.0, -7.0);
        QRectF bounds = constraint_metrics.boundingRect(
            QString::fromStdString(sketch_hv_label(marker.label,marker.reference.owner_id,marker.reference.instance_path)));
        bounds.moveTopLeft(
            baseline + QPointF(0.0, -constraint_metrics.ascent()));
        // Match the same 9 px ordinary picking radius, with a small allowance
        // for the anchor having first been located anywhere inside its own
        // point marker. This keeps every visibly separated relation slot
        // directly selectable instead of making only the first one reliable.
        const double padding=marker.reference.owner_id.starts_with("wire:condition:")?2.:12.;
        bounds.adjust(-padding,-padding,padding,padding);
        if (!bounds.contains(position)) continue;
        std::erase_if(candidates, [index](const auto& candidate) {
            return candidate.kind == CandidateKind::SketchConstraint &&
                candidate.geometry_index == index;
        });
        // A relation glyph may overlap the actual value text (for example T
        // at the end of a radial dimension).  Inside the unexpanded text box
        // the editable value owns the ordinary click; the relation remains in
        // the same list for RMB cycling.  In the surrounding hit tolerance the
        // relation keeps its existing direct-selection priority.
        const auto insertion = direct_dimension_text_hits.empty()
            ? candidates.begin()
            : std::find_if(candidates.begin(), candidates.end(),
                [&](const auto& candidate) {
                    return candidate.kind != CandidateKind::SketchPoint &&
                        (candidate.kind != CandidateKind::Dimension ||
                         !direct_dimension_text_hits.contains(
                             candidate.geometry_index));
                });
        candidates.insert(insertion, ViewerCandidate{
            CandidateKind::SketchConstraint, 0.0, index,
            marker.reference.owner_id, marker.reference.semantic_key,
            marker.reference.instance_path});
    }
    if (!impl_->active_sketch_owner_id.empty()) {
        std::erase_if(candidates, [&](const auto& candidate) {
            // The active Sketch's editable display packet is current. Its
            // original reference packet still describes the committed profile
            // and must not offer a second, stale curve or point during edits.
            // Keep other occurrences and explicit external sources available.
            if (candidate.geometry == CandidateGeometry::OriginalReference &&
                candidate.owner_id == impl_->active_sketch_owner_id &&
                candidate.instance_path == impl_->editing_curve_path) return true;
            // An explicit reference-entry command may consume another Sketch's
            // persisted geometry or its current visible reference fragment.
            // Its command filter owns exact source eligibility;
            // ordinary Sketch editing still offers only its own editable items.
            const bool external_source = !sketch_only && impl_->candidate_filter &&
                (candidate.geometry == CandidateGeometry::OriginalReference ||
                 (impl_->visible_reference_selection && candidate.geometry == CandidateGeometry::Display)) &&
                (candidate.kind == CandidateKind::SketchPoint ||
                 candidate.kind == CandidateKind::SketchSegment ||
                 candidate.kind == CandidateKind::SketchCurve);
            return sketch_owned_kind(candidate.kind) &&
                (candidate.owner_id != impl_->active_sketch_owner_id ||
                 candidate.instance_path != impl_->editing_curve_path) &&
                !external_source;
        });
    }
    std::erase_if(candidates, [&](const auto& candidate) {
        return !impl_->origin_visible({candidate.owner_id,candidate.semantic_key,candidate.instance_path});
    });
    std::erase_if(candidates,[&](const auto& candidate){
        if(candidate.kind==CandidateKind::Container&&candidate.marker_derived) {
            const auto& points=candidate.geometry==CandidateGeometry::OriginalReference?
                (candidate.geometry_index<impl_->persisted_reference_mesh.points.size()?impl_->persisted_reference_mesh.points:impl_->mesh.original_references.points):impl_->mesh.points;
            if(candidate.geometry_index<points.size())return !impl_->helper_point_visible(points[candidate.geometry_index]);
        }
        if(candidate.kind!=CandidateKind::Vertex&&candidate.kind!=CandidateKind::SketchPoint&&
            !(candidate.kind==CandidateKind::Container&&(candidate.semantic_key=="point"||
                !kernel::axis_endpoint_parent_key(candidate.semantic_key).empty()||candidate.semantic_key.starts_with("point:from:"))))return false;
        const auto& points=candidate.geometry==CandidateGeometry::OriginalReference?
            (candidate.geometry_index<impl_->persisted_reference_mesh.points.size()?impl_->persisted_reference_mesh.points:impl_->mesh.original_references.points):impl_->mesh.points;
        return candidate.geometry_index<points.size()&&!impl_->helper_point_visible(points[candidate.geometry_index],true);
    });
    const bool origin_geometry_requested = impl_->component_origin_handle || impl_->editing_origin_visible ||
        std::ranges::any_of(impl_->allowed_kinds, [](CandidateKind kind) {
            return kind == CandidateKind::Vertex ||
                kind == CandidateKind::Axis || kind == CandidateKind::Plane;
        });
    if (!impl_->show_origins && !origin_geometry_requested) {
        // Hidden means both visually hidden and absent from the ordinary
        // common picker. An active point/axis/plane-taking command remains
        // an explicit exception and makes the same origin entities visible
        // and selectable for that command.
        std::erase_if(candidates, [](const auto& candidate) {
            return candidate.semantic_key == "origin" ||
                candidate.semantic_key.starts_with("origin:");
        });
    }
    if(impl_->dimension_visibility_filter)std::erase_if(candidates,[&](const auto& candidate){
        if(candidate.kind!=CandidateKind::Dimension)return false;
        const auto index=candidate.geometry_index;
        const auto* dimension=index<impl_->mesh.dimensions.size()?&impl_->mesh.dimensions[index]:
            index-impl_->mesh.dimensions.size()<impl_->transient_dimensions.size()?&impl_->transient_dimensions[index-impl_->mesh.dimensions.size()]:nullptr;
        return dimension&&!impl_->dimension_visibility_filter(*dimension);
    });
    if (!impl_->show_symbols) std::erase_if(candidates, [](const auto& candidate) { return candidate.kind == CandidateKind::Symbol; });
    if (!impl_->show_dimensions) std::erase_if(candidates, [](const auto& candidate) { return candidate.kind == CandidateKind::Dimension; });
    if(!impl_->offer_placement_midpoints)std::erase_if(candidates,[](const auto& candidate) {
        return candidate.semantic_key.starts_with(kernel::edge_midpoint_prefix);
    });
    if (impl_->offer_placement_routes) {
        std::vector<ViewerCandidate> grouped;
        grouped.reserve(candidates.size()*2);
        for (const auto& candidate:candidates) {
            grouped.push_back(candidate);
            auto member=candidate;
            if(const auto source=sweep_axis_route_source(candidate,impl_->mesh.original_references.edges))member=*source;
            if ((member.kind!=CandidateKind::Edge && member.kind!=CandidateKind::SketchSegment &&
                 member.kind!=CandidateKind::SketchCurve) ||
                !kernel::is_placement_route_member(member.semantic_key)) continue;
            auto whole=member;
            whole.kind=CandidateKind::Edge;
            whole.semantic_key=kernel::placement_route_key(member.semantic_key);
            if (std::ranges::none_of(grouped,[&](const auto& existing) {
                    return existing.owner_id==whole.owner_id && existing.instance_path==whole.instance_path &&
                        existing.semantic_key==whole.semantic_key;
                })) grouped.push_back(std::move(whole));
        }
        // Keep each route directly behind its first offered segment in the
        // common hover/cycle/confirmation list, once per exact occurrence.
        candidates=std::move(grouped);
    }
    auto filtered = filter_candidates(candidates,impl_->allowed_kinds);
    std::erase_if(filtered,[this](const auto& candidate) {
            // A model filter must reject irrelevant kinds before an active
            // command resolves their exact supports and degrees of freedom.
            // Keep the complete candidate stream for explicit manipulators
            // below, and retain Sketcher's independent editing contract.
            return (impl_->active_sketch_owner_id.empty()||impl_->sketch_reference_entry)&&
                !matches_selection_filter(candidate,impl_->selection_filter);
        });
    const auto eligible=[this](const auto& candidate) {
        return !impl_->candidate_filter||impl_->candidate_filter(candidate);
    };
    if(nearby) {
        // Rank only hits admitted by the reference picker. Ray depth
        // is not a screen distance. Preserve it and the exact source identity.
        const auto rank=[&](const ViewerCandidate& c) {
            const auto fallback=impl_->candidate_priority(c)<0 ? radius+1 : radius+2;
            if(c.semantic_key.starts_with("origin:")||
                    (c.geometry!=CandidateGeometry::Display&&c.kind!=CandidateKind::Axis))return fallback;
            const auto i=c.geometry_index;
            double distance=fallback;
            const auto segment=[&](QPointF a,QPointF b) {
                const auto ab=b-a;
                const double n=QPointF::dotProduct(ab,ab);
                const double t=n>1.e-16?std::clamp(QPointF::dotProduct(position-a,ab)/n,0.,1.):0.;
                distance=std::min(distance,QLineF(position,a+ab*t).length());
            };
            if(c.kind==CandidateKind::Vertex && i<impl_->mesh.points.size()) {
                const auto& p=impl_->mesh.points[i];
                if(impl_->helper_point_visible(p,true)) {
                    distance=QLineF(position,project(p.position)).length();
                    // Give a marker its own small hit area on the axis itself.
                    if(distance<=3.)return distance-radius;
                }
            } else if(c.kind==CandidateKind::Axis) {
                // An edited Body can publish the selectable axis only in
                // its reference packet. Check the exact identity in that packet.
                const auto a=candidate_axis(c);
                if(!a)return fallback;
                const auto end=[&](double t){return project({a->point.x+a->direction.x*t,
                    a->point.y+a->direction.y*t,a->point.z+a->direction.z*t});};
                const double half=kernel::axis_display_length(*a)*.5;
                segment(end(-half),end(half));
            } else if(c.kind==CandidateKind::Edge && i<impl_->mesh.edges.size()) {
                const auto& points=impl_->mesh.edges[i].points;
                for(std::size_t k=1;k<points.size();++k)segment(project(points[k-1]),project(points[k]));
            }
            return distance<=radius?distance:fallback;
        };
        std::vector<std::pair<double,std::size_t>> order;
        order.reserve(filtered.size());
        for(std::size_t i=0;i<filtered.size();++i)order.emplace_back(rank(filtered[i]),i);
        std::ranges::sort(order);
        std::vector<ViewerCandidate> ordered;
        for(const auto& [score,i]:order) {
            if(first_only && score>radius+1)break;
            if(!eligible(filtered[i]))continue;
            ordered.push_back(std::move(filtered[i]));
            if(first_only)break;
        }
        // A covered active Body may be the first eligible support.
        if(first_only && ordered.empty())return selection_candidates_at_impl(position,false,complete);
        if(first_only && complete)*complete=false;
        filtered=std::move(ordered);
    }
    bool deferred_candidates=false;
    if(!nearby&&first_only&&impl_->candidate_priority&&impl_->active_sketch_owner_id.empty()&&
            !impl_->component_origin_handle&&
            std::ranges::none_of(filtered,[](const auto& candidate){return candidate.kind==CandidateKind::TemplateRegion;})) {
        // The command explicitly ranks current faces/components first. Validate
        // only as far as the first eligible visible hit; hidden alternatives
        // are needed when the user requests the complete RMB cycle, not before
        // presenting this first offer. Exact support validation is unchanged.
        std::stable_sort(filtered.begin(),filtered.end(),[&](const auto& left,const auto& right) {
            return impl_->candidate_priority(left)<impl_->candidate_priority(right);
        });
        for(const auto& candidate:filtered) {
            if(impl_->candidate_priority(candidate)>=0)break;
            if(!eligible(candidate))continue;
            if(candidate.geometry!=CandidateGeometry::Display||
                    (candidate.kind!=CandidateKind::Face&&candidate.kind!=CandidateKind::Occurrence))break;
            const auto first=candidate;filtered.assign(1,first);
            deferred_candidates=true;if(complete)*complete=false;break;
        }
    }
    if(!nearby&&!deferred_candidates)std::erase_if(filtered,[&](const auto& candidate){return !eligible(candidate);});
    if (impl_->drag_begin_callback) {
        // In normal Sketch editing a point under the pointer owns the direct
        // drag before annotations or curve wires at the same screen pixel.
        // Put that policy into the one shared candidate list so hover, LMB
        // and RMB all see the same order; RMB can still cycle to a Dimension
        // or another overlapping point without LMB replacing its choice.
        std::stable_partition(filtered.begin(), filtered.end(),
            [](const auto& candidate) {
                return candidate.kind == CandidateKind::SketchPoint;
            });
    }
    if (!nearby && impl_->candidate_priority) {
        std::stable_sort(filtered.begin(), filtered.end(),
            [&](const auto& left, const auto& right) {
                return impl_->candidate_priority(left) <
                    impl_->candidate_priority(right);
            });
    }
    if(!impl_->candidate_priority&&!impl_->active_sketch_owner_id.empty()) {
        const auto priority=[&](const auto& candidate) {
            return candidate.owner_id==impl_->active_sketch_owner_id&&candidate.instance_path==impl_->editing_curve_path
                ? sketch_edit_pick_priority(candidate):5;
        };
        std::stable_sort(filtered.begin(),filtered.end(),[&](const auto& left,const auto& right){return priority(left)<priority(right);});
    }
    if (impl_->component_origin_handle) {
        const auto& key = *impl_->component_origin_handle;
        const auto is_handle = [&](const auto& candidate) {
            return candidate.kind == CandidateKind::Vertex && candidate.owner_id == key.owner_id &&
                candidate.semantic_key == key.semantic_key && candidate.instance_path == key.instance_path;
        };
        // Reuse the original point hit and tolerance. A manipulator is an
        // explicit command candidate even while a reference field owns input.
        if (const auto point = std::find_if(candidates.begin(), candidates.end(), is_handle);
            point != candidates.end()) {
            std::erase_if(filtered,is_handle);
            filtered.insert(filtered.begin(),*point);
        }
    }
    // BOM regions stay above text/dimension hit boxes and Sketch drag priorities.
    // Apply this once to the final shared list used by hover, LMB and RMB.
    std::stable_partition(filtered.begin(),filtered.end(),[](const auto& candidate){return candidate.kind==CandidateKind::TemplateRegion;});
    // Sketcher owns its native editing/inference contract. The model filter
    // applies inside Sketcher only while explicitly acquiring references.
    std::erase_if(filtered, [&](const auto& candidate) {
        return (impl_->active_sketch_owner_id.empty()||impl_->sketch_reference_entry)&&
            !matches_selection_filter(candidate, impl_->selection_filter);
    });
    if(impl_->offer_placement_routes) {
        // Command priorities distinguish axes from edges. Group only after
        // those priorities and all eligibility filters have been applied.
        std::vector<ViewerCandidate> ordered;
        ordered.reserve(filtered.size());
        for(const auto& candidate:filtered) {
            if(candidate.semantic_key.starts_with(kernel::placement_route_prefix))continue;
            ordered.push_back(candidate);
            auto member=candidate;
            if(const auto source=sweep_axis_route_source(candidate,impl_->mesh.original_references.edges))member=*source;
            if(!kernel::is_placement_route_member(member.semantic_key))continue;
            const auto key=kernel::placement_route_key(member.semantic_key);
            const auto same=[&](const auto& value){return value.owner_id==member.owner_id&&
                value.instance_path==member.instance_path&&value.semantic_key==key;};
            const auto route=std::ranges::find_if(filtered,same);
            if(route!=filtered.end()&&std::ranges::none_of(ordered,same))ordered.push_back(*route);
        }
        filtered=std::move(ordered);
    }
    pick_phase("eligibility-and-order",filtered.size());
    if(impl_->container_selection_parent) {
        std::vector<ViewerCandidate> grouped;
        grouped.reserve(filtered.size());
        using Identity=std::tuple<CandidateKind,std::string,std::string,std::string>;
        std::set<Identity> grouped_identities;
        const auto identity=[](const ViewerCandidate& candidate) {
            return Identity{candidate.kind,candidate.owner_id,candidate.instance_path,candidate.semantic_key};
        };
        const auto contains=[&](const ViewerCandidate& candidate) {
            return grouped_identities.contains(identity(candidate));
        };
        const auto append=[&](ViewerCandidate candidate) {
            grouped_identities.insert(identity(candidate));
            grouped.push_back(std::move(candidate));
        };
        for(const auto& candidate:filtered) {
            if(candidate.kind==CandidateKind::Container)
                if(const auto parent=impl_->container_selection_parent(candidate);parent&&parent->parent_id!=candidate.owner_id) {
                    auto group=candidate;group.owner_id=parent->parent_id;group.semantic_key.clear();
                    if(!contains(group)&&(!impl_->candidate_filter||impl_->candidate_filter(group)))append(std::move(group));
                    // A generated span can be hit through its owned Sketch.
                    // Ordinary detail inspection belongs to the actual member,
                    // while explicit reference-entry candidates remain intact.
                    auto member=candidate;member.owner_id=parent->member_id;member.semantic_key.clear();
                    if(!contains(member)&&(!impl_->candidate_filter||impl_->candidate_filter(member)))append(std::move(member));
                    continue;
                }
            if(!contains(candidate))append(candidate);
        }
        filtered=std::move(grouped);
    }
    pick_phase("grouping",filtered.size());
    return filtered;
}

std::optional<zima::kernel::ViewerEdge> MeshView::candidate_edge(
    const ViewerCandidate& candidate) const {
    const auto& edges = candidate.geometry == CandidateGeometry::OriginalReference
        ? impl_->mesh.original_references.edges : impl_->mesh.edges;
    if (candidate.geometry_index >= edges.size()) return std::nullopt;
    const auto& edge = edges[candidate.geometry_index];
    if (edge.reference.owner_id != candidate.owner_id ||
        edge.reference.semantic_key != candidate.semantic_key ||
        edge.reference.instance_path != candidate.instance_path) {
        return std::nullopt;
    }
    return edge;
}

std::optional<zima::kernel::ViewerEdge> MeshView::display_edge(
    const zima::kernel::EdgeReference& reference) const {
    if (!reference.valid()) return std::nullopt;
    const auto found = std::ranges::find_if(impl_->mesh.edges,
        [&](const auto& edge) { return edge.reference == reference; });
    return found == impl_->mesh.edges.end()
        ? std::nullopt
        : std::optional<zima::kernel::ViewerEdge>{*found};
}

std::vector<zima::kernel::ViewerEdge> MeshView::display_edges(
    const zima::kernel::EdgeReference& reference) const {
    std::vector<zima::kernel::ViewerEdge> exact,descendants;
    if (!reference.valid()) return exact;
    for (const auto& edge : impl_->mesh.edges) {
        if(edge.reference==reference)exact.push_back(edge);
        else if(zima::kernel::edge_reference_matches_or_descends_from(
                edge.reference,reference))descendants.push_back(edge);
    }
    // The calculation contract gives current split descendants precedence if
    // a transitional packet ever contains both them and the obsolete parent.
    return descendants.empty()?exact:descendants;
}

std::optional<zima::kernel::ViewerPoint> MeshView::candidate_point(
    const ViewerCandidate& candidate) const {
    const auto& points = candidate.geometry == CandidateGeometry::OriginalReference
        ? impl_->mesh.original_references.points : impl_->mesh.points;
    const auto index=candidate.geometry_index;
    const auto* source=index<points.size() ? &points[index]
        : candidate.geometry==CandidateGeometry::Display &&
          index-points.size()<impl_->command_snap_points.size()
            ? &impl_->command_snap_points[index-points.size()] : nullptr;
    if(source==nullptr) return std::nullopt;
    const auto& point=*source;
    if (point.reference.owner_id != candidate.owner_id ||
        point.reference.semantic_key != candidate.semantic_key ||
        point.reference.instance_path != candidate.instance_path) {
        return std::nullopt;
    }
    return point;
}

std::optional<zima::kernel::ViewerAxis> MeshView::candidate_axis(
    const ViewerCandidate& candidate) const {
    const auto& axes = candidate.geometry == CandidateGeometry::OriginalReference
        ? impl_->mesh.original_references.axes : impl_->mesh.axes;
    if (candidate.geometry_index >= axes.size()) return std::nullopt;
    const auto& axis = axes[candidate.geometry_index];
    if (axis.reference.owner_id != candidate.owner_id ||
        axis.reference.semantic_key != candidate.semantic_key ||
        axis.reference.instance_path != candidate.instance_path) {
        return std::nullopt;
    }
    return axis;
}

std::vector<zima::kernel::EdgeReference> MeshView::tangent_edge_route(
    const ViewerCandidate& seed) const {
    if (seed.kind != CandidateKind::Edge) return {};
    if(seed.geometry==CandidateGeometry::OriginalReference)
        return {{seed.owner_id,seed.semantic_key,seed.instance_path}};
    const auto& edges = seed.geometry == CandidateGeometry::OriginalReference
        ? impl_->mesh.original_references.edges : impl_->mesh.edges;
    return zima::kernel::tangent_edge_route(edges,
        {seed.owner_id,seed.semantic_key,seed.instance_path},
        world_tolerance_for_pixels(0.05),seed.geometry_index);
}

std::set<std::size_t> MeshView::edge_treatment_boundary_edge_indices(
    const std::string& owner_id,
    const std::string& instance_path) const {
    std::set<std::size_t> result;
    const auto found = impl_->edge_treatment_boundary_edge_indices.find(
        {owner_id, instance_path});
    if (found != impl_->edge_treatment_boundary_edge_indices.end()) {
        result.insert(found->second.begin(), found->second.end());
    }
    return result;
}

std::optional<zima::kernel::Vec3> MeshView::candidate_face_normal(
    const ViewerCandidate& candidate) const {
    if (candidate.kind != CandidateKind::Face && candidate.kind != CandidateKind::Plane) return std::nullopt;
    const auto resolve = [&](const auto& mesh) -> std::optional<zima::kernel::Vec3> {
        std::size_t triangle = candidate.geometry_index;
        if(candidate.kind==CandidateKind::Plane) {
            const auto found=std::ranges::find_if(mesh.triangle_references,[&](const auto& reference){return reference.owner_id==candidate.owner_id&&reference.semantic_key==candidate.semantic_key&&reference.instance_path==candidate.instance_path;});
            if(found==mesh.triangle_references.end())return std::nullopt;
            triangle=static_cast<std::size_t>(found-mesh.triangle_references.begin());
        }
        if (triangle * 3 + 2 >= mesh.triangles.size() ||
            triangle >= mesh.triangle_references.size()) return std::nullopt;
        const auto& reference = mesh.triangle_references[triangle];
        if (reference.owner_id != candidate.owner_id ||
            reference.semantic_key != candidate.semantic_key ||
            reference.instance_path != candidate.instance_path) {
            return std::nullopt;
        }
        const auto first = mesh.triangles[triangle * 3];
        const auto second = mesh.triangles[triangle * 3 + 1];
        const auto third = mesh.triangles[triangle * 3 + 2];
        if (first >= mesh.vertices.size() || second >= mesh.vertices.size() ||
            third >= mesh.vertices.size()) return std::nullopt;
        const auto& a = mesh.vertices[first];
        const auto& b = mesh.vertices[second];
        const auto& c = mesh.vertices[third];
        const zima::kernel::Vec3 edge_one{b.x - a.x, b.y - a.y, b.z - a.z};
        const zima::kernel::Vec3 edge_two{c.x - a.x, c.y - a.y, c.z - a.z};
        zima::kernel::Vec3 normal{
            edge_one.y * edge_two.z - edge_one.z * edge_two.y,
            edge_one.z * edge_two.x - edge_one.x * edge_two.z,
            edge_one.x * edge_two.y - edge_one.y * edge_two.x};
        const double length = std::sqrt(normal.x * normal.x + normal.y * normal.y +
            normal.z * normal.z);
        if (!std::isfinite(length) || length <= 1.0e-12) return std::nullopt;
        normal.x /= length; normal.y /= length; normal.z /= length;
        return normal;
    };
    if(candidate.kind==CandidateKind::Plane) {
        if(auto normal=resolve(impl_->mesh.original_references))return normal;
        return resolve(impl_->mesh);
    }
    return candidate.geometry == CandidateGeometry::OriginalReference
        ? resolve(impl_->mesh.original_references) : resolve(impl_->mesh);
}

std::vector<zima::kernel::Vec3> MeshView::candidate_face_triangles(
    const ViewerCandidate& candidate) const {
    if (candidate.kind != CandidateKind::Face) return {};
    const auto& face_index=candidate.geometry==CandidateGeometry::OriginalReference
        ?impl_->original_face_triangles:impl_->display_face_triangles;
    const auto found=face_index.lookup({candidate.owner_id,candidate.semantic_key,candidate.instance_path});
    const auto resolve = [&](const auto& mesh) {
        std::vector<zima::kernel::Vec3> result;
        // Use the same publication-owned face membership as wire highlighting.
        // Dynamic faces absent from that base index retain the complete lookup.
        const auto* indexed=found.size()?&found:nullptr;
        const auto count=indexed?indexed->size():mesh.triangle_references.size();
        if(indexed)result.reserve(count*3);
        for (std::size_t slot=0;slot<count;++slot) {
            const auto triangle=indexed?(*indexed)[slot]:slot;
            if (mesh.triangle_references[triangle].owner_id != candidate.owner_id ||
                mesh.triangle_references[triangle].semantic_key !=
                    candidate.semantic_key ||
                mesh.triangle_references[triangle].instance_path !=
                    candidate.instance_path ||
                triangle * 3 + 2 >= mesh.triangles.size()) {
                continue;
            }
            for (std::size_t corner = 0; corner < 3; ++corner) {
                const auto vertex = mesh.triangles[triangle * 3 + corner];
                if (vertex >= mesh.vertices.size()) {
                    return std::vector<zima::kernel::Vec3>{};
                }
                result.push_back(mesh.vertices[vertex]);
            }
        }
        return result;
    };
    return candidate.geometry == CandidateGeometry::OriginalReference
        ? resolve(impl_->mesh.original_references) : resolve(impl_->mesh);
}

const zima::kernel::ViewerMesh& MeshView::mesh() const { return impl_->mesh; }

void MeshView::confirm_container_component(const std::string& owner_id,
        const std::string& component, std::set<std::size_t> edge_indices,
        const std::string& instance_path) {
    clear_selection();
    impl_->component_candidate=ViewerCandidate{CandidateKind::Container,0.0,0,
        owner_id,"component:"+component,instance_path,CandidateGeometry::Display};
    impl_->component_edge_indices=std::move(edge_indices);
    impl_->component_wire.clear();
    impl_->confirmed_candidate=impl_->component_candidate;
    update();
}

std::set<std::size_t> MeshView::confirmed_component_edge_indices() const {
    return impl_->confirmed_candidate && impl_->confirmed_candidate==impl_->component_candidate
        ? impl_->component_edge_indices : std::set<std::size_t>{};
}

void MeshView::confirm_container_component_wire(const std::string& owner_id,
        const std::string& component,std::vector<zima::kernel::ViewerEdge> wire,
        const std::string& instance_path) {
    confirm_container_component(owner_id,component,{},instance_path);
    std::erase_if(wire, zima::kernel::smooth_transition_junction);
    impl_->component_wire=std::move(wire);
    update();
}

std::vector<zima::kernel::ViewerEdge> MeshView::confirmed_component_wire() const {
    return impl_->confirmed_candidate && impl_->confirmed_candidate==impl_->component_candidate
        ? impl_->component_wire : std::vector<zima::kernel::ViewerEdge>{};
}

void MeshView::set_container_preview_provider(std::function<std::vector<kernel::ViewerEdge>(
        const std::string&,const std::string&)> provider,
        std::function<bool(const std::string&,const std::string&)> authoritative) {
    impl_->container_preview_provider=std::move(provider);
    impl_->container_preview_authoritative=std::move(authoritative);
    impl_->selected_source_key.reset();
    impl_->selected_sheet_state_key.reset();
    update();
}

void MeshView::set_container_inspection(const std::string& owner_id,
        const std::string& instance_path) {
    ++impl_->inspection_wire_revision;
    impl_->inspected_container=owner_id.empty()?std::nullopt:std::optional<ViewerCandidate>{
        ViewerCandidate{CandidateKind::Container,0,0,owner_id,{},instance_path,CandidateGeometry::Display}};
    impl_->container_inspection_wire=impl_->container_preview_wire(owner_id,instance_path);
    update();
}

const std::vector<zima::kernel::ViewerEdge>& MeshView::container_inspection_wire() const {
    return impl_->container_inspection_wire;
}

void MeshView::set_container_inspection_wire(std::vector<zima::kernel::ViewerEdge> wire) {
    impl_->container_inspection_wire=std::move(wire);
    ++impl_->inspection_wire_revision;
    if(impl_->container_inspection_wire.empty())impl_->inspected_container.reset();
    update();
}

void MeshView::confirm_container(const std::string& owner_id) {
    impl_->container_inspection_wire.clear();
    impl_->inspected_container.reset();
    auto candidate = impl_->authored_container_candidate(owner_id);
    if (!candidate) {
        clear_selection();
        return;
    }
    impl_->confirmed_candidate = std::move(candidate);
    // "point"/"axis"/"plane" are the three container kinds whose own
    // defining-point marker lives at `owner_id + ":origin"` -- see
    // construction_viewer_mesh's Point/Axis/Plane marker pushes.
    impl_->selected_container_origin_id =
        (impl_->confirmed_candidate->semantic_key == "point" ||
         impl_->confirmed_candidate->semantic_key == "axis" ||
         impl_->confirmed_candidate->semantic_key == "plane")
        ? owner_id + ":origin" : std::string{};
    impl_->candidates.clear();
    update();
}

void MeshView::confirm_occurrence(const std::string& instance_path) {
    impl_->container_inspection_wire.clear();
    impl_->inspected_container.reset();
    auto candidate = occurrence_candidate(impl_->mesh, instance_path);
    if (!candidate) {
        clear_selection();
        return;
    }
    impl_->confirmed_candidate = std::move(candidate);
    impl_->selected_container_origin_id.clear();
    impl_->candidates.clear();
    update();
}

void MeshView::confirm_origin(const std::string& owner_id,
    const std::string& instance_path) {
    impl_->confirmed_candidate = ViewerCandidate{CandidateKind::Container, 0.0, 0,
        owner_id, "origin", instance_path, CandidateGeometry::Display};
    impl_->selected_container_origin_id = owner_id;
    impl_->candidates.clear();
    update();
}

void MeshView::confirm_reference(const std::string& owner_id,
    const std::string& semantic_key, const std::string& instance_path,
    CandidateKind kind) {
    ViewerCandidate candidate{kind, 0.0, 0, owner_id, semantic_key,
        instance_path, CandidateGeometry::Display};
    if(kind==CandidateKind::Container) {
        const auto found=impl_->authored_container_candidate(owner_id,instance_path);
        if(!found)return clear_selection();
        candidate=*found;
    } else if (kind == CandidateKind::Vertex || kind == CandidateKind::SketchPoint ||
        (kind == CandidateKind::SketchExternalReference &&
         semantic_key.starts_with("external_point:"))) {
        auto found = std::find_if(impl_->mesh.points.begin(),
            impl_->mesh.points.end(), [&](const auto& value) {
                return value.reference.owner_id == owner_id &&
                    value.reference.semantic_key == semantic_key &&
                    value.reference.instance_path == instance_path;
            });
        if (found == impl_->mesh.points.end() && semantic_key == "origin:point") {
            found = std::find_if(impl_->mesh.points.begin(),
                impl_->mesh.points.end(), [&](const auto& value) {
                    return value.reference.owner_id == owner_id &&
                        value.reference.semantic_key == "point" &&
                        value.reference.instance_path == instance_path;
                });
            if (found != impl_->mesh.points.end()) {
                candidate.semantic_key = "point";
            }
        }
        if (found == impl_->mesh.points.end()) return clear_selection();
        candidate.geometry_index = static_cast<std::size_t>(
            std::distance(impl_->mesh.points.begin(), found));
    } else if (kind == CandidateKind::SketchSegment ||
               kind == CandidateKind::SketchCurve ||
               kind == CandidateKind::SketchText ||
               kind == CandidateKind::TemplateRegion ||
               kind == CandidateKind::TemplateImage ||
               kind == CandidateKind::Symbol ||
               kind == CandidateKind::SketchExternalReference) {
        const auto found = std::find_if(impl_->mesh.edges.begin(),
            impl_->mesh.edges.end(), [&](const auto& value) {
                return value.reference.owner_id == owner_id &&
                    (value.reference.semantic_key == semantic_key ||
                     value.reference.semantic_key.starts_with(semantic_key + ":")) &&
                    value.reference.instance_path == instance_path;
            });
        if (found == impl_->mesh.edges.end()) return clear_selection();
        candidate.semantic_key = found->reference.semantic_key;
        candidate.geometry_index = static_cast<std::size_t>(
            std::distance(impl_->mesh.edges.begin(), found));
    } else if (kind == CandidateKind::Axis) {
        const auto found = std::find_if(impl_->mesh.axes.begin(),
            impl_->mesh.axes.end(), [&](const auto& value) {
                return value.reference.owner_id == owner_id &&
                    value.reference.semantic_key == semantic_key &&
                    value.reference.instance_path == instance_path;
            });
        if (found == impl_->mesh.axes.end()) return clear_selection();
        candidate.geometry_index = static_cast<std::size_t>(
            std::distance(impl_->mesh.axes.begin(), found));
    } else if (kind == CandidateKind::Dimension) {
        const auto found = std::find_if(impl_->mesh.dimensions.begin(),
            impl_->mesh.dimensions.end(), [&](const auto& value) {
                return value.reference.owner_id == owner_id &&
                    value.reference.semantic_key == semantic_key &&
                    value.reference.instance_path == instance_path;
            });
        if (found != impl_->mesh.dimensions.end()) {
            candidate.geometry_index = static_cast<std::size_t>(
                std::distance(impl_->mesh.dimensions.begin(), found));
        } else {
            const auto transient = std::find_if(
                impl_->transient_dimensions.begin(),
                impl_->transient_dimensions.end(), [&](const auto& value) {
                    return value.reference.owner_id == owner_id &&
                        value.reference.semantic_key == semantic_key &&
                        value.reference.instance_path == instance_path;
                });
            if (transient == impl_->transient_dimensions.end()) {
                return clear_selection();
            }
            candidate.geometry_index = impl_->mesh.dimensions.size() +
                static_cast<std::size_t>(std::distance(
                    impl_->transient_dimensions.begin(), transient));
        }
    } else if (kind == CandidateKind::SketchConstraint) {
        const auto found = std::find_if(impl_->mesh.constraint_markers.begin(),
            impl_->mesh.constraint_markers.end(), [&](const auto& value) {
                return value.reference.owner_id == owner_id &&
                    value.reference.semantic_key == semantic_key &&
                    value.reference.instance_path == instance_path;
            });
        if (found == impl_->mesh.constraint_markers.end()) return clear_selection();
        candidate.geometry_index = static_cast<std::size_t>(
            std::distance(impl_->mesh.constraint_markers.begin(), found));
    } else if (kind == CandidateKind::Face) {
        const auto& display_references = impl_->mesh.triangle_references;
        const auto display = std::find_if(
            display_references.begin(), display_references.end(),
            [&](const auto& value) {
                return value.owner_id == owner_id &&
                    value.semantic_key == semantic_key &&
                    value.instance_path == instance_path;
            });
        if (display != display_references.end()) {
            candidate.geometry_index = static_cast<std::size_t>(
                std::distance(display_references.begin(), display));
        } else {
            const auto& original =
                impl_->mesh.original_references.triangle_references;
            const auto found = std::find_if(original.begin(), original.end(),
                [&](const auto& value) {
                    return value.owner_id == owner_id &&
                        value.semantic_key == semantic_key &&
                        value.instance_path == instance_path;
                });
            if (found == original.end()) return clear_selection();
            candidate.geometry = CandidateGeometry::OriginalReference;
            candidate.geometry_index = static_cast<std::size_t>(
                std::distance(original.begin(), found));
        }
    } else if (kind == CandidateKind::Plane) {
        const auto& references = impl_->mesh.original_references.triangle_references;
        const auto found = std::find_if(references.begin(), references.end(),
            [&](const auto& value) {
                return value.owner_id == owner_id &&
                    value.semantic_key == semantic_key &&
                    value.instance_path == instance_path;
            });
        if (found == references.end()) return clear_selection();
        candidate.geometry = CandidateGeometry::OriginalReference;
        candidate.geometry_index = static_cast<std::size_t>(
            std::distance(references.begin(), found));
    } else {
        return clear_selection();
    }
    impl_->confirmed_candidate = std::move(candidate);
    impl_->selected_container_origin_id.clear();
    impl_->candidates.clear();
    impl_->active_candidate = 0;
    update();
}

void MeshView::clear_selection() {
    impl_->container_inspection_wire.clear();
    impl_->inspected_container.reset();
    impl_->confirmed_candidate.reset();
    impl_->selected_container_origin_id.clear();
    impl_->candidates.clear();
    impl_->active_candidate = 0;
    impl_->sketch_box_selected_candidates.clear();
    update();
}

void MeshView::set_confirmation_callback(
    std::function<void(const ViewerCandidate&)> callback) {
    impl_->confirmation_callback = std::move(callback);
}

void MeshView::set_empty_confirmation_callback(std::function<void()> callback) {
    impl_->empty_confirmation_callback = std::move(callback);
}

void MeshView::set_context_menu_callback(
    std::function<void(const ViewerCandidate&, const QPoint&)> callback) {
    impl_->context_menu_callback = std::move(callback);
}

void MeshView::set_world_click_callback(std::function<bool(
    const zima::kernel::Vec3&, const zima::kernel::Vec3&)> callback) {
    impl_->world_click_callback = std::move(callback);
}

void MeshView::set_world_pointer_callback(std::function<void(
    const zima::kernel::Vec3&, const zima::kernel::Vec3&)> callback) {
    impl_->world_pointer_callback = std::move(callback);
}

void MeshView::set_command_gesture_callbacks(
    std::function<bool(
        const std::optional<ViewerCandidate>&,
        const zima::kernel::Vec3&, const zima::kernel::Vec3&)> begin,
    std::function<void(
        const zima::kernel::Vec3&, const zima::kernel::Vec3&)> update,
    std::function<void()> end) {
    impl_->command_gesture_begin_callback = std::move(begin);
    impl_->command_gesture_update_callback = std::move(update);
    impl_->command_gesture_end_callback = std::move(end);
}

void MeshView::set_short_middle_click_callback(std::function<bool()> callback) {
    impl_->short_middle_click_callback = std::move(callback);
}

void MeshView::set_double_middle_click_callback(std::function<bool()> callback) {
    impl_->double_middle_click_callback = std::move(callback);
}

void MeshView::set_sketch_box_selection(bool enabled,
    std::function<void(std::vector<ViewerCandidate>, bool)> callback) {
    impl_->sketch_box_selection_enabled = enabled;
    impl_->sketch_box_selection_callback = std::move(callback);
    if (!enabled) {
        impl_->sketch_box_start.reset();
        impl_->sketch_box_end.reset();
    }
    update();
}

bool MeshView::confirm_current_pointer() {
    bool handled = impl_->short_middle_click_callback &&
        impl_->short_middle_click_callback();
    if (!handled && impl_->world_click_callback) {
        const auto ray = ray_at(impl_->last_pointer);
        handled = ray && impl_->world_click_callback(ray->first, ray->second);
    }
    if (handled) {
        impl_->candidates.clear();
        update();
    }
    return handled;
}

bool MeshView::refresh_current_pointer_preview() {
    if (!impl_->world_pointer_callback) return false;
    const auto ray = ray_at(impl_->last_pointer);
    if (!ray) return false;
    impl_->world_pointer_callback(ray->first, ray->second);
    return true;
}

QPoint MeshView::last_pointer_position() const { return impl_->last_pointer; }

std::optional<double> MeshView::candidate_dimension_value(
    const ViewerCandidate& candidate) const {
    if (candidate.kind != CandidateKind::Dimension) return std::nullopt;
    const auto* dimension = candidate.geometry_index < impl_->mesh.dimensions.size()
        ? &impl_->mesh.dimensions[candidate.geometry_index]
        : candidate.geometry_index - impl_->mesh.dimensions.size() <
                impl_->transient_dimensions.size()
            ? &impl_->transient_dimensions[
                  candidate.geometry_index - impl_->mesh.dimensions.size()]
            : nullptr;
    if (dimension == nullptr) return std::nullopt;
    if (dimension->reference.owner_id != candidate.owner_id ||
        dimension->reference.semantic_key != candidate.semantic_key) {
        return std::nullopt;
    }
    return dimension->value;
}

std::optional<QPoint> MeshView::candidate_dimension_label_position(
    const ViewerCandidate& candidate) const {
    if (candidate.kind != CandidateKind::Dimension ||
        width() <= 0 || height() <= 0) return std::nullopt;
    const auto* selected_dimension =
        candidate.geometry_index < impl_->mesh.dimensions.size()
        ? &impl_->mesh.dimensions[candidate.geometry_index]
        : candidate.geometry_index - impl_->mesh.dimensions.size() <
                impl_->transient_dimensions.size()
            ? &impl_->transient_dimensions[
                  candidate.geometry_index - impl_->mesh.dimensions.size()]
            : nullptr;
    if (selected_dimension == nullptr) return std::nullopt;
    const auto& dimension = *selected_dimension;
    if (dimension.reference.owner_id != candidate.owner_id ||
        dimension.reference.semantic_key != candidate.semantic_key) return std::nullopt;
    const QMatrix4x4 mvp = impl_->projection(width(), height()) * impl_->view();
    const auto project = [&](const zima::kernel::Vec3& point) {
        QVector4D clip = mvp * QVector4D(point.x, point.y, point.z, 1.0F);
        if (std::abs(clip.w()) > 1.0e-9F) clip /= clip.w();
        return QPointF((clip.x() + 1.0F) * width() / 2.0F,
            (1.0F - clip.y()) * height() / 2.0F);
    };
    const auto text=dimension_label_text(dimension);
    const QFontMetricsF metrics(font());
    const auto layout=dimension_text_presentation(dimension,project,font(),text,.5*logicalDpiX()/25.4,1.5,10,3,false,1.5*logicalDpiX()/25.4,impl_->active_sketch_owner_id.empty());
    if(!layout.valid)return std::nullopt;
    QTransform transform;transform.translate(layout.text_baseline.x(),layout.text_baseline.y());transform.rotate(layout.text_angle);
    return transform.map(dimension_text_box(font(),text,0,kernel::dimension_is_basic(dimension)).center()).toPoint();
}
void MeshView::set_dimension_placement_cycle_callback(std::function<bool()> callback) { impl_->dimension_placement_cycle_callback=std::move(callback); }

void MeshView::set_empty_right_click_callback(std::function<bool()> callback) {
    impl_->empty_right_click_callback = std::move(callback);
}

void MeshView::set_single_candidate_right_click_callback(
    std::function<bool(const ViewerCandidate&)> callback) {
    impl_->single_candidate_right_click_callback = std::move(callback);
}

void MeshView::set_candidate_right_click_callback(
    std::function<bool(const ViewerCandidate&, std::size_t, std::size_t)> callback) {
    impl_->candidate_right_click_callback = std::move(callback);
}

void MeshView::reset_candidate_cycle() {
    impl_->active_candidate = 0;
    update();
}

void MeshView::set_double_confirmation_callback(
    std::function<void(const ViewerCandidate&)> callback) {
    impl_->double_confirmation_callback = std::move(callback);
}

void MeshView::set_candidate_drag_callbacks(
    std::function<bool(const ViewerCandidate&, const zima::kernel::Vec3&,
        const zima::kernel::Vec3&)> begin,
    std::function<void(const zima::kernel::Vec3&, const zima::kernel::Vec3&)> update,
    std::function<void()> end) {
    impl_->drag_begin_callback = std::move(begin);
    impl_->drag_update_callback = std::move(update);
    impl_->drag_end_callback = std::move(end);
}

std::vector<ViewerCandidate> MeshView::sketch_selection() const {
    auto result = impl_->sketch_box_selected_candidates;
    if (impl_->confirmed_candidate &&
        (impl_->confirmed_candidate->kind == CandidateKind::SketchSegment ||
         impl_->confirmed_candidate->kind == CandidateKind::SketchCurve ||
         impl_->confirmed_candidate->kind == CandidateKind::SketchPoint ||
         impl_->confirmed_candidate->kind == CandidateKind::SketchText ||
         impl_->confirmed_candidate->kind ==
             CandidateKind::SketchExternalReference) &&
        std::find(result.begin(), result.end(), *impl_->confirmed_candidate) ==
            result.end()) {
        result.push_back(*impl_->confirmed_candidate);
    }
    return result;
}

void MeshView::restore_sketch_selection(const std::vector<ViewerCandidate>& selected) {
    std::vector<ViewerCandidate> resolved;
    for(const auto& item:selected) {
        if(item.owner_id!=impl_->active_sketch_owner_id ||
            (item.kind!=CandidateKind::SketchPoint && item.kind!=CandidateKind::SketchSegment &&
             item.kind!=CandidateKind::SketchCurve && item.kind!=CandidateKind::SketchText &&
             item.kind!=CandidateKind::SketchExternalReference))continue;
        confirm_reference(item.owner_id,item.semantic_key,item.instance_path,item.kind);
        if(impl_->confirmed_candidate && std::ranges::find(resolved,*impl_->confirmed_candidate)==resolved.end())
            resolved.push_back(*impl_->confirmed_candidate);
    }
    clear_selection();
    impl_->sketch_box_selected_candidates=std::move(resolved);
    update();
}

void MeshView::set_transient_edges(std::vector<zima::kernel::ViewerEdge> edges) {
    if (impl_->transient_point_transform) {
        for (auto& edge : edges) {
            if(edge.annotation)kernel::transform_annotation(*edge.annotation,impl_->transient_point_transform);
            for (auto& point : edge.points) {
                point = impl_->transient_point_transform(point);
            }
        }
    }
    impl_->transient_edges = std::move(edges);
    // Every edge submission starts a fresh preview frame. Callers that need
    // active input markers append them immediately with set_transient_points.
    impl_->transient_points.clear();
    impl_->transient_model_points.clear();
    impl_->transient_labels.clear();
    impl_->interactive_labels.clear();
    impl_->interactive_label_double_click={};
    update();
}

const std::vector<zima::kernel::ViewerEdge>& MeshView::transient_edges() const {
    return impl_->transient_edges;
}

void MeshView::set_transient_screen_icons(std::vector<TransientScreenIcon> icons) {
    impl_->transient_screen_icons=std::move(icons);update();
}
const std::vector<TransientScreenIcon>& MeshView::transient_screen_icons() const {
    return impl_->transient_screen_icons;
}
void MeshView::paint_transient_screen_icons(QPainter& painter) const {
    for(const auto& item:impl_->transient_screen_icons) {
        const auto center=project_motion_control_point(item.anchor);
        if(!center||item.icon.isNull()||item.size.isEmpty())continue;
        const QRect rect(center->toPoint()+item.pixel_offset-QPoint(item.size.width()/2,item.size.height()/2),item.size);
        item.icon.paint(&painter,rect,Qt::AlignCenter,QIcon::Normal,QIcon::Off);
    }
}

void MeshView::set_transient_context_mesh(zima::kernel::ViewerMesh mesh) {
    impl_->clear_command_references();
    // Dimensions have their own editable transient channel. Keeping them out
    // of this visual-only carrier preserves the existing candidate indices.
    mesh.dimensions.clear();
    if (impl_->transient_point_transform) {
        const auto transform=impl_->transient_point_transform;
        for(auto& point:mesh.vertices)point=transform(point);
        for(auto& edge:mesh.edges) {
            if(edge.annotation)kernel::transform_annotation(*edge.annotation,transform);
            for(auto& point:edge.points)point=transform(point);
        }
        for(auto& point:mesh.points)point.position=transform(point.position);
        for(auto& image:mesh.images) {
            for(auto& corner:image.corners)corner=transform(corner);
            for(auto& point:image.surface_vertices)point=transform(point);
        }
        for(auto& axis:mesh.axes) {
            const auto origin=transform(axis.point);
            const auto endpoint=transform({
                axis.point.x+axis.direction.x,
                axis.point.y+axis.direction.y,
                axis.point.z+axis.direction.z});
            axis.point=origin;
            axis.direction={endpoint.x-origin.x,endpoint.y-origin.y,
                endpoint.z-origin.z};
        }
        for(auto& marker:mesh.constraint_markers)
            marker.position=transform(marker.position);
    }
    impl_->transient_context_mesh=std::move(mesh);
    impl_->decals_dirty=true;
    setProperty("transientContextEdgeCount",
        static_cast<qulonglong>(impl_->transient_context_mesh.edges.size()));
    setProperty("transientContextPointCount",
        static_cast<qulonglong>(impl_->transient_context_mesh.points.size()));
    setProperty("transientContextAxisCount",
        static_cast<qulonglong>(impl_->transient_context_mesh.axes.size()));
    update();
}

bool MeshView::set_command_reference_mesh(kernel::ViewerMesh mesh,const std::string& path) {
    if(deformation_active())return false;
    end_rigid_motion();
    impl_->rigid_translation_preview.reset();
    impl_->clear_command_references();
    // This small path accepts native Curve/Point and datum Plane packets, not
    // material, rollback replacements or arbitrary calculated surfaces.
    if(impl_->editing_sketch_layer||impl_->sketch_reference_edge_begin||
            !mesh.vertices.empty()||!mesh.triangles.empty()||!mesh.triangle_references.empty()||
            std::ranges::any_of(mesh.original_references.triangle_references,[](const auto& face) {
                const bool sketch_plane=face.semantic_key=="plane"&&face.contour_surface&&
                    face.contour_surface->kind==kernel::SurfaceGeometry::Kind::Plane;
                return (!face.semantic_key.starts_with("origin:plane:")&&!sketch_plane)||face.exact_surface;
            }))return false;
    auto& refs=mesh.original_references;
    for(const auto& edge:mesh.edges)if((edge.reference.semantic_key.starts_with("origin:plane:")||
            (edge.reference.semantic_key=="border"&&std::ranges::any_of(refs.triangle_references,[&](const auto& face) {
                return face.owner_id==edge.reference.owner_id&&face.semantic_key=="plane";
            })))&&
            std::ranges::none_of(refs.edges,[&](const auto& reference){return reference.reference==edge.reference;}))
        refs.edges.push_back(edge);
    const auto point=[&](kernel::Vec3 p){return impl_->transient_point_transform?impl_->transient_point_transform(p):p;};
    const auto zero=point({});
    const auto direction=[&](kernel::Vec3 v){v=point(v);return kernel::Vec3{v.x-zero.x,v.y-zero.y,v.z-zero.z};};
    for(auto& p:refs.vertices)p=point(p);
    for(auto& face:refs.triangle_references) {
        face.instance_path=path;
        for(auto* support:{&face.surface,&face.contour_surface})if(*support) {
            auto transformed=std::make_shared<kernel::SurfaceGeometry>(**support);
            transformed->origin=point(transformed->origin);transformed->axis=direction(transformed->axis);
            transformed->radial=direction(transformed->radial);*support=std::move(transformed);
        }
    }
    for(auto& edge:refs.edges) {
        edge.reference.instance_path=path;
        for(auto& p:edge.points)p=point(p);
        if(edge.exact_spline)for(auto& p:edge.exact_spline->poles)p=point(p);
        if(edge.annotation)kernel::transform_annotation(*edge.annotation,point);
    }
    for(auto& p:refs.points){p.reference.instance_path=path;p.position=point(p.position);}
    for(auto& axis:refs.axes){axis.reference.instance_path=path;axis.point=point(axis.point);axis.direction=direction(axis.direction);}
    kernel::append_edge_midpoints(refs);
    CommandReferenceLayer layer;
    layer.source.vertices=std::move(refs.vertices);layer.source.triangles=std::move(refs.triangles);
    layer.source.triangle_references=std::move(refs.triangle_references);layer.source.edges=std::move(refs.edges);
    layer.source.points=std::move(refs.points);layer.source.axes=std::move(refs.axes);
    layer.rescale(impl_->view_scale/std::max(impl_->reference_view_scale,1.0e-6F));
    layer.append(impl_->mesh.original_references);
    impl_->command_references=std::move(layer);
    // The corresponding visual carrier is already transformed. Its identity
    // must use the same exact occurrence for hover/confirmation feedback.
    for(auto& edge:impl_->transient_context_mesh.edges)edge.reference.instance_path=path;
    for(auto& p:impl_->transient_context_mesh.points)p.reference.instance_path=path;
    for(auto& axis:impl_->transient_context_mesh.axes)axis.reference.instance_path=path;
    impl_->candidates.clear();impl_->has_candidates_position=false;impl_->confirmed_candidate.reset();
    ++impl_->picker_overlay_revision;update();return true;
}

void MeshView::set_read_only_profile_context(zima::kernel::ViewerMesh mesh) {
    impl_->read_only_profile_context={};
    impl_->read_only_profile_context.edges=std::move(mesh.edges);
    impl_->read_only_profile_context.points=std::move(mesh.points);
    update();
}

void MeshView::set_document_origin_context(zima::kernel::ViewerMesh mesh) {
    // The corresponding exact references are already in the immutable base.
    // Keep this carrier visual-only and independent of command draft feedback.
    kernel::ViewerMesh origins;
    origins.edges=std::move(mesh.edges);origins.points=std::move(mesh.points);
    origins.axes=std::move(mesh.axes);
    impl_->document_origin_context=std::move(origins);
    update();
}

const zima::kernel::ViewerMesh& MeshView::read_only_profile_context() const {
    return impl_->read_only_profile_context;
}

const zima::kernel::ViewerMesh& MeshView::transient_context_mesh() const {
    return impl_->transient_context_mesh;
}

const std::vector<zima::kernel::Vec3>& MeshView::transient_points() const {
    return impl_->transient_points;
}

void MeshView::set_transient_dimensions(
    std::vector<zima::kernel::ViewerDimension> dimensions) {
    ++impl_->picker_overlay_revision;
    if (impl_->transient_point_transform) {
        const auto origin = impl_->transient_point_transform({});
        for (auto& dimension : dimensions) {
            dimension.witness_first =
                impl_->transient_point_transform(dimension.witness_first);
            dimension.witness_second =
                impl_->transient_point_transform(dimension.witness_second);
            dimension.line_first =
                impl_->transient_point_transform(dimension.line_first);
            dimension.line_second =
                impl_->transient_point_transform(dimension.line_second);
            if (dimension.label_position) {
                dimension.label_position =
                    impl_->transient_point_transform(*dimension.label_position);
            }
            if(dimension.measurement_direction) {
                const auto endpoint=impl_->transient_point_transform(*dimension.measurement_direction);
                dimension.measurement_direction=kernel::Vec3{endpoint.x-origin.x,endpoint.y-origin.y,endpoint.z-origin.z};
            }
            const auto normal_endpoint =
                impl_->transient_point_transform(dimension.plane_normal);
            dimension.plane_normal = {
                normal_endpoint.x - origin.x,
                normal_endpoint.y - origin.y,
                normal_endpoint.z - origin.z};
        }
    }
    const std::size_t persisted_count = impl_->mesh.dimensions.size();
    if (impl_->confirmed_candidate &&
        impl_->confirmed_candidate->kind == CandidateKind::Dimension &&
        impl_->confirmed_candidate->geometry_index >= persisted_count) {
        impl_->confirmed_candidate.reset();
    }
    std::erase_if(impl_->candidates, [persisted_count](const auto& candidate) {
        return candidate.kind == CandidateKind::Dimension &&
            candidate.geometry_index >= persisted_count;
    });
    impl_->source_transient_dimensions=dimensions;
    if(impl_->dimension_layout_resolver)for(auto& d:dimensions)
        if(auto layout=impl_->dimension_layout_resolver(d.reference))d=kernel::layout_dimension(d,impl_->object_bounds.contains({d.reference.owner_id,d.reference.instance_path})&&impl_->object_bounds.at({d.reference.owner_id,d.reference.instance_path}).valid?impl_->object_bounds.at({d.reference.owner_id,d.reference.instance_path}):impl_->dimension_bounds,*layout);
    impl_->transient_dimensions = std::move(dimensions);
    update();
}

std::size_t MeshView::base_mesh_revision() const {
    return impl_->base_mesh_revision;
}
std::size_t MeshView::reference_mesh_build_count() const {
    return impl_->reference_mesh_build_count;
}

void MeshView::set_command_snap_points(std::vector<zima::kernel::ViewerPoint> points,bool visible,
        std::map<EdgeKey,QColor> colors) {
    ++impl_->picker_overlay_revision;
    impl_->command_snap_point_provider={};
    impl_->command_snap_points_visible=visible;
    impl_->command_snap_points=std::move(points);
    impl_->command_snap_point_colors=std::move(colors);
    impl_->candidates.clear();
    impl_->active_candidate=0;
    update();
}

void MeshView::set_command_snap_point_provider(std::function<std::vector<kernel::ViewerPoint>(
        const kernel::Vec3&,const kernel::Vec3&)> provider) {
    set_command_snap_points({});
    impl_->command_snap_point_provider=std::move(provider);
}

void MeshView::set_transient_points(std::vector<zima::kernel::Vec3> points) {
    impl_->transient_model_points.clear();
    if (impl_->transient_point_transform) {
        for (auto& point : points) point = impl_->transient_point_transform(point);
    }
    impl_->transient_points = std::move(points);
    update();
}

void MeshView::set_transient_model_points(std::vector<kernel::ViewerPoint> points) {
    if(impl_->transient_point_transform)for(auto& point:points)point.position=impl_->transient_point_transform(point.position);
    impl_->transient_points.clear();impl_->transient_model_points=std::move(points);update();
}
const std::vector<kernel::ViewerPoint>& MeshView::transient_model_points() const {return impl_->transient_model_points;}

const std::vector<std::pair<kernel::Vec3,std::string>>& MeshView::transient_labels() const {
    return impl_->transient_labels;
}
void MeshView::set_transient_labels(
    std::vector<std::pair<zima::kernel::Vec3, std::string>> labels) {
    if (impl_->transient_point_transform) {
        for (auto& [point, label] : labels) {
            static_cast<void>(label);
            point = impl_->transient_point_transform(point);
        }
    }
    impl_->transient_labels = std::move(labels);
    update();
}

const std::vector<InteractiveLabel>& MeshView::interactive_labels() const {
    return impl_->interactive_labels;
}

std::optional<QPoint> MeshView::interactive_label_position(
        const std::string& key) const {
    if(width()<=0||height()<=0)return std::nullopt;
    const auto label=std::ranges::find(impl_->interactive_labels,key,
        &InteractiveLabel::key);
    if(label==impl_->interactive_labels.end())return std::nullopt;
    const auto mvp=impl_->projection(width(),height())*impl_->view();
    auto clip=mvp*QVector4D(label->position.x,label->position.y,
        label->position.z,1.F);
    if(std::abs(clip.w())>1.0e-9F)clip/=clip.w();
    return QPointF((clip.x()+1.F)*width()/2.F,
        (1.F-clip.y())*height()/2.F).toPoint();
}

std::optional<std::string> MeshView::interactive_label_at(
        const QPointF& position) const {
    if(width()<=0||height()<=0||impl_->interactive_labels.empty())
        return std::nullopt;
    const auto mvp=impl_->projection(width(),height())*impl_->view();
    const auto project=[&](kernel::Vec3 point) {
        auto clip=mvp*QVector4D(point.x,point.y,point.z,1.F);
        if(std::abs(clip.w())>1.0e-9F)clip/=clip.w();
        return QPointF((clip.x()+1.F)*width()/2.F,
            (1.F-clip.y())*height()/2.F);
    };
    const QFontMetricsF metrics(font());
    for(auto label=impl_->interactive_labels.rbegin();
            label!=impl_->interactive_labels.rend();++label) {
        if(!label->choice)continue;
        const auto baseline=project(label->position)+QPointF(8.,-8.);
        auto bounds=metrics.boundingRect(QString::fromStdString(label->text));
        bounds.translate(baseline);
        if(bounds.adjusted(-5.,-5.,5.,5.).contains(position))
            return label->key;
    }
    return std::nullopt;
}

void MeshView::set_interactive_labels(std::vector<InteractiveLabel> labels,
        std::function<bool(const std::string&,const QPoint&)> double_click,
        bool scene_coordinates) {
    if(!scene_coordinates&&impl_->transient_point_transform)
        for(auto& label:labels)
            label.position=impl_->transient_point_transform(label.position);
    impl_->interactive_labels=std::move(labels);
    impl_->interactive_label_double_click=std::move(double_click);
    if(std::ranges::none_of(impl_->interactive_labels,[&](const auto& label) {
            return label.key==impl_->hovered_interactive_label_key;
        }))impl_->hovered_interactive_label_key.clear();
    update();
}

bool MeshView::activate_interactive_label(const std::string& key,const QPoint& global_position) {
    if(std::ranges::none_of(impl_->interactive_labels,[&](const auto& label) {
            return label.key==key&&label.choice;
        }))return false;
    // Opening an editor can replace this callback and its labels. Keep the
    // active callable alive until it returns from that scene transition.
    const auto callback=impl_->interactive_label_double_click;
    return callback&&callback(key,global_position);
}

void MeshView::set_sketch_cursor(std::optional<zima::kernel::Vec3> point,
    bool snapped, std::string relation_label) {
    if (point && impl_->transient_point_transform) {
        *point = impl_->transient_point_transform(*point);
    }
    impl_->sketch_cursor = std::move(point);
    impl_->sketch_cursor_snapped = snapped;
    impl_->sketch_cursor_label = std::move(relation_label);
    update();
}

void MeshView::set_extent_manipulator(
    std::optional<ExtentManipulator> manipulator) {
    set_extent_manipulators(manipulator
        ? std::vector<ExtentManipulator>{std::move(*manipulator)}
        : std::vector<ExtentManipulator>{});
}

void MeshView::set_extent_manipulators(
    std::vector<ExtentManipulator> manipulators) {
    for (auto& value : manipulators) {
      if (impl_->transient_point_transform) {
        const auto transformed_origin =
            impl_->transient_point_transform(value.origin);
        const auto transformed_end = impl_->transient_point_transform({
            value.origin.x + value.direction.x,
            value.origin.y + value.direction.y,
            value.origin.z + value.direction.z});
        value.origin = transformed_origin;
        value.direction = {transformed_end.x - transformed_origin.x,
            transformed_end.y - transformed_origin.y,
            transformed_end.z - transformed_origin.z};
      }
    }
    impl_->extent_manipulators = std::move(manipulators);
    if (impl_->extent_manipulators.empty()) {
        impl_->hovered_extent_key.clear();
        if (impl_->dragged_extent_key.empty())
            impl_->dragged_extent_manipulator.reset();
    }
    update();
}

const std::vector<ExtentManipulator>& MeshView::extent_manipulators() const {
    return impl_->extent_manipulators;
}

void MeshView::set_operation_direction_indicator(
        std::optional<OperationDirectionIndicator> indicator) {
    set_operation_direction_indicators(indicator
        ? std::vector<OperationDirectionIndicator>{std::move(*indicator)}
        : std::vector<OperationDirectionIndicator>{});
}

void MeshView::set_operation_direction_indicators(
        std::vector<OperationDirectionIndicator> indicators) {
    for (auto& value : indicators) {
      if (impl_->transient_point_transform) {
        const auto transformed_origin =
            impl_->transient_point_transform(value.origin);
        const auto transformed_direction_end =
            impl_->transient_point_transform({
                value.origin.x + value.direction.x,
                value.origin.y + value.direction.y,
                value.origin.z + value.direction.z});
        const auto transformed_radial_end =
            impl_->transient_point_transform({
                value.origin.x + value.radial.x,
                value.origin.y + value.radial.y,
                value.origin.z + value.radial.z});
        value.origin = transformed_origin;
        value.direction = {
            transformed_direction_end.x - transformed_origin.x,
            transformed_direction_end.y - transformed_origin.y,
            transformed_direction_end.z - transformed_origin.z};
        value.radial = {
            transformed_radial_end.x - transformed_origin.x,
            transformed_radial_end.y - transformed_origin.y,
            transformed_radial_end.z - transformed_origin.z};
      }
    }
    impl_->operation_direction_indicators = std::move(indicators);
    update();
}

const std::vector<OperationDirectionIndicator>&
MeshView::operation_direction_indicators() const {
    return impl_->operation_direction_indicators;
}

void MeshView::set_extent_manipulator_callbacks(
    std::function<void(const std::string&)> begin,
    std::function<void(const std::string&, double)> update_callback,
    std::function<void()> end) {
    impl_->extent_begin_callback = std::move(begin);
    impl_->extent_update_callback = std::move(update_callback);
    impl_->extent_end_callback = std::move(end);
}

void MeshView::set_edge_treatment_selection_edges(std::set<EdgeKey> edges) {
    if (edges == impl_->edge_treatment_selection_edges) return;
    impl_->edge_treatment_selection_edges = std::move(edges);
    update();
}

void MeshView::set_feature_hover_edges(std::set<EdgeKey> edges) {
    if (edges == impl_->feature_hover_edges &&
        impl_->feature_hover_edge_indices.empty()) return;
    impl_->feature_hover_edges = std::move(edges);
    impl_->feature_hover_edge_indices.clear();
    update();
}

void MeshView::set_feature_selected_edges(std::set<EdgeKey> edges) {
    if (edges == impl_->feature_selected_edges &&
        impl_->feature_selected_edge_indices.empty()) return;
    impl_->feature_selected_edges = std::move(edges);
    impl_->feature_selected_edge_indices.clear();
    update();
}

void MeshView::set_feature_hover_edge_indices(
    std::set<std::size_t> edges) {
    if (edges == impl_->feature_hover_edge_indices &&
        impl_->feature_hover_edges.empty()) return;
    impl_->feature_hover_edge_indices = std::move(edges);
    impl_->feature_hover_edges.clear();
    update();
}

void MeshView::set_feature_selected_edge_indices(
    std::set<std::size_t> edges) {
    if (edges == impl_->feature_selected_edge_indices &&
        impl_->feature_selected_edges.empty()) return;
    impl_->feature_selected_edge_indices = std::move(edges);
    impl_->feature_selected_edges.clear();
    update();
}

void MeshView::set_feature_preview_owners(std::set<std::string> owner_ids) {
    if (owner_ids == impl_->feature_preview_owner_ids) return;
    impl_->feature_preview_owner_ids = std::move(owner_ids);
    update();
}

void MeshView::set_sketch_relation_highlights(std::set<EdgeKey> references) {
    impl_->sketch_relation_highlights=std::move(references);update();
}

void MeshView::set_constraint_reference_highlights(
    std::set<std::string> owner_ids, std::set<EdgeKey> edges) {
    impl_->constraint_reference_owner_ids = std::move(owner_ids);
    std::set<EdgeKey> route_members;
    for (const auto& key:edges) {
        if (!key.semantic_key.starts_with(kernel::placement_route_prefix)) continue;
        auto route=kernel::placement_route_pieces(impl_->mesh.original_references.edges,key.owner_id,
            key.semantic_key,key.instance_path);
        if (route.empty())
            route=kernel::placement_route_pieces(impl_->mesh.edges,key.owner_id,key.semantic_key,key.instance_path);
        for (const auto& piece:route) {
            const auto& ref=piece.edge->reference;
            route_members.insert({ref.owner_id,ref.semantic_key,ref.instance_path});
        }
    }
    edges.merge(route_members);
    if(edges.empty())impl_->confirmed_reference_faces.clear();
    if (impl_->constraint_reference_edges != edges) {
        impl_->constraint_reference_edges = std::move(edges);
        impl_->reference_faces_dirty = true;
    }
    update();
}

void MeshView::remember_reference_face(const ViewerCandidate& candidate) {
    if(candidate.kind!=CandidateKind::Face||candidate.geometry!=CandidateGeometry::Display)return;
    // Most recent confirmation wins when several fragments share a source.
    impl_->confirmed_reference_faces.insert(impl_->confirmed_reference_faces.begin(),candidate);
    impl_->reference_faces_dirty=true;update();
}

void MeshView::set_assembly_reference_edges(std::set<EdgeKey> edges) {
    if (edges == impl_->assembly_reference_edges) return;
    impl_->assembly_reference_edges = std::move(edges);
    update();
}

void MeshView::set_selected_container_contents(std::set<std::string> owner_ids) {
    if (owner_ids == impl_->selected_container_content_ids) return;
    impl_->selected_container_content_ids = std::move(owner_ids);
    update();
}

void MeshView::set_object_overlay_main_edges(std::set<EdgeKey> edges) {
    if (edges == impl_->object_overlay_main_edge_keys) return;
    impl_->object_overlay_main_edge_keys = std::move(edges);
    update();
}

void MeshView::set_edge_color_override(std::optional<QColor> color) {
    impl_->edge_color_override = std::move(color);
    update();
}

void MeshView::set_body_surface_styles(zima::kernel::SurfaceStyle base,
        std::map<std::string,zima::kernel::SurfaceStyle> instances,
        std::map<std::string,zima::kernel::SurfaceStyle> owners,
        std::map<std::string,zima::kernel::SurfaceStyle> faces) {
    if(impl_->surface_style==base&&impl_->instance_styles==instances&&
            impl_->owner_styles==owners&&impl_->face_styles==faces)return;
    if(impl_->visible_reference_selection) {
        impl_->candidates.clear();impl_->has_candidates_position=false;impl_->active_candidate=0;
    }
    impl_->surface_batches_dirty = true;
    impl_->surface_style=std::move(base);impl_->instance_styles=std::move(instances);
    impl_->owner_styles=std::move(owners);impl_->face_styles=std::move(faces);update();
}
void MeshView::set_result_face_selection(bool enabled) { impl_->offer_result_faces=enabled; clear_selection(); }
void MeshView::set_original_face_selection(bool enabled) {
    if (impl_->offer_original_faces == enabled) return;
    impl_->offer_original_faces = enabled;
    // The mode changes candidate eligibility immediately. Rebuild geometry only
    // when it also changes the local-face subset of the persisted pick packet.
    // Assembly occurrence faces and all edges/points/axes are identical in both
    // modes, as are local faces already enabled by original-container picking.
    if(impl_->reference_has_local_display_faces && !impl_->offer_original_containers)
        impl_->rebuild_persisted_reference_mesh();
    clear_selection();
}
void MeshView::set_original_container_selection(bool enabled) {
    if(impl_->offer_original_containers==enabled)return;
    impl_->offer_original_containers=enabled;
    if(impl_->reference_has_local_display_faces && !impl_->offer_original_faces)
        impl_->rebuild_persisted_reference_mesh();
    clear_selection();
}

void MeshView::set_inspected_faces(std::vector<ViewerCandidate> faces){impl_->inspected_faces=std::move(faces);update();}

const std::vector<double>& MeshView::triangle_scalar_field() const {return impl_->scalar_values;}

MeshView::ResultMeshRange MeshView::result_mesh_range() const {
    return impl_->result_range.value_or(ResultMeshRange{0,impl_->mesh.triangles.size()/3,0,impl_->mesh.vertices.size()});
}
void MeshView::set_result_mesh_range(ResultMeshRange range) {
    const auto triangles=impl_->mesh.triangles.size()/3,vertices=impl_->mesh.vertices.size();
    if(range.first_triangle>triangles||range.triangle_count>triangles-range.first_triangle||
            range.first_vertex>vertices||range.vertex_count>vertices-range.first_vertex)
        throw std::invalid_argument("The result field does not match the displayed mesh.");
    for(std::size_t i=range.first_triangle*3;i<(range.first_triangle+range.triangle_count)*3;++i) {
        const auto node=impl_->mesh.triangles[i];
        if(node<range.first_vertex||node-range.first_vertex>=range.vertex_count)
            throw std::invalid_argument("The result field does not match the displayed mesh.");
    }
    if(result_mesh_range()==range)return;
    set_triangle_scalar_field({});set_result_displacements({});
    impl_->result_range=range;
    impl_->result_wire_dirty=true;
}

void MeshView::set_triangle_scalar_field(std::vector<double> values,QString label,double minimum,double maximum) {
    if(!values.empty()&&(values.size()!=result_mesh_range().triangle_count||!std::isfinite(minimum)||
            !std::isfinite(maximum)||maximum<minimum||
            !std::ranges::all_of(values,[](double x){return std::isfinite(x);})))
        throw std::invalid_argument("The result field does not match the displayed mesh.");
    if(impl_->scalar_values==values&&impl_->scalar_label==label&&
            impl_->scalar_minimum==minimum&&impl_->scalar_maximum==maximum)return;
    impl_->result_patches.clear();
    impl_->scalar_values=std::move(values);impl_->scalar_label=std::move(label);
    impl_->scalar_minimum=minimum;impl_->scalar_maximum=maximum;impl_->scalar_colors_dirty=true;update();
}

void MeshView::set_result_displacements(std::vector<kernel::Vec3> values) {
    const auto range=result_mesh_range();
    if(!values.empty()&&values.size()!=range.vertex_count)
        throw std::invalid_argument("Result displacements do not match the displayed mesh");
    if(impl_->result_displacements==values)return;
    impl_->result_displacements=std::move(values);impl_->result_dirty=true;
    impl_->result_base_bounds={};impl_->result_vector_bounds={};impl_->result_display_bounds={};
    if(!impl_->result_displacements.empty())for(std::size_t i=0;i<impl_->result_displacements.size();++i) {
        impl_->result_base_bounds.include(impl_->mesh.vertices[range.first_vertex+i]);
        impl_->result_vector_bounds.include(impl_->result_displacements[i]);
    }
    impl_->result_patches.clear();impl_->result_markers.clear();impl_->result_caption.clear();impl_->result_probe={};
    impl_->result_factor=1;impl_->result_original=false;
    impl_->candidates.clear();impl_->confirmed_candidate.reset();update();
}
void MeshView::set_result_deformation(double factor,bool original) {
    if(!std::isfinite(factor)||factor<0)return;
    impl_->result_factor=factor;impl_->result_original=original;
    impl_->result_display_bounds={};
    if(impl_->result_base_bounds.valid) {
        const auto extend=[&](double offset) {
            const auto low=offset>=0?impl_->result_vector_bounds.minimum:impl_->result_vector_bounds.maximum;
            const auto high=offset>=0?impl_->result_vector_bounds.maximum:impl_->result_vector_bounds.minimum;
            impl_->result_display_bounds.include(kernel::dimension_add(impl_->result_base_bounds.minimum,kernel::dimension_scale(low,offset)));
            impl_->result_display_bounds.include(kernel::dimension_add(impl_->result_base_bounds.maximum,kernel::dimension_scale(high,offset)));
        };
        extend(factor-1);if(original)extend(-1);
    }
    update();
}
double MeshView::result_deformation_factor()const {return impl_->result_factor;}
void MeshView::set_result_probe(std::function<void(const ResultHit&)> callback){
    if(callback&&!impl_->result_probe){impl_->candidates.clear();impl_->confirmed_candidate.reset();}
    impl_->result_probe=std::move(callback);
}
void MeshView::set_result_patches(std::vector<ResultPatch> patches) {
    for(const auto& patch:patches)
        if(!std::isfinite(patch.value)||std::ranges::max(patch.nodes)>=impl_->result_displacements.size())
            throw std::invalid_argument("The result field does not match the displayed mesh.");
    // Keep only exposed edges of a contact patch. Internal element edges
    // would hide the stress field at small display scales.
    std::map<std::pair<std::uint32_t,std::uint32_t>,unsigned> uses;
    for(const auto& patch:patches)for(unsigned i=0;i<3;++i)
        ++uses[std::minmax(patch.nodes[i],patch.nodes[(i+1)%3])];
    impl_->result_patch_border.clear();
    for(const auto& [edge,count]:uses)if(count==1)impl_->result_patch_border.push_back(edge);
    impl_->result_patches=std::move(patches);
    update();
}
std::size_t MeshView::result_patch_count()const{return impl_->result_patches.size();}
void MeshView::set_result_markers(std::vector<ResultMarker> markers){impl_->result_markers=std::move(markers);update();}
const std::vector<MeshView::ResultMarker>& MeshView::result_markers()const{return impl_->result_markers;}
void MeshView::set_result_caption(QString text){impl_->result_caption=std::move(text);update();}
std::optional<MeshView::ResultHit> MeshView::result_hit_at(const QPointF& pixel)const {
    const auto ray=ray_at(pixel);
    if(!ray||impl_->result_displacements.empty())return {};
    double closest=std::numeric_limits<double>::infinity();std::optional<ResultHit> hit;
    const auto range=result_mesh_range();
    const auto length=[](kernel::Vec3 p){return std::hypot(p.x,p.y,p.z);};
    const auto point=[&](std::size_t node){return node>=range.first_vertex&&node-range.first_vertex<range.vertex_count
        ?kernel::dimension_add(impl_->mesh.vertices[node],kernel::dimension_scale(
            impl_->result_displacements[node-range.first_vertex],impl_->result_factor-1)):impl_->mesh.vertices[node];};
    for(std::size_t t=0;t<impl_->mesh.triangles.size()/3;++t) {
        const auto a=point(impl_->mesh.triangles[t*3]),b=point(impl_->mesh.triangles[t*3+1]),c=point(impl_->mesh.triangles[t*3+2]);
        const auto e1=kernel::dimension_sub(b,a),e2=kernel::dimension_sub(c,a);
        const auto p=kernel::dimension_cross(ray->second,e2);
        const double det=kernel::dimension_dot(e1,p);
        if(std::abs(det)<=1e-14*length(e1)*length(e2))continue;
        const auto offset=kernel::dimension_sub(ray->first,a);const auto q=kernel::dimension_cross(offset,e1);
        const double u=kernel::dimension_dot(offset,p)/det,v=kernel::dimension_dot(ray->second,q)/det;
        const double distance=kernel::dimension_dot(e2,q)/det;
        if(u<0||v<0||u+v>1||distance<0||distance>=closest)continue;
        closest=distance;
        // A foreground context surface occludes the analysis but is not a
        // result element. Do not return an unrelated Assembly node as FEM data.
        if(t<range.first_triangle||t-range.first_triangle>=range.triangle_count){hit.reset();continue;}
        const auto location=kernel::dimension_add(ray->first,kernel::dimension_scale(ray->second,distance));
        std::size_t node=impl_->mesh.triangles[t*3];double nearest=std::numeric_limits<double>::infinity();
        for(unsigned i=0;i<3;++i) {
            const auto candidate=impl_->mesh.triangles[t*3+i];
            const auto d=length(kernel::dimension_sub(point(candidate),location));
            if(d<nearest){nearest=d;node=candidate;}
        }
        hit=ResultHit{t-range.first_triangle,node-range.first_vertex,location};
    }
    return hit;
}

void MeshView::set_body_surface_colors(
    QColor default_color, std::map<std::string, QColor> instance_colors,
    std::map<std::string, QColor> face_colors) {
    if(impl_->visible_reference_selection) {
        impl_->candidates.clear();impl_->has_candidates_position=false;impl_->active_candidate=0;
    }
    impl_->surface_batches_dirty = true;
    impl_->body_surface_color = default_color.isValid()
        ? default_color : QColor("#B9C2CC");
    impl_->body_surface_instance_colors = instance_colors;
    impl_->surface_style.color=default_color.name(QColor::HexArgb).toStdString();
    impl_->instance_styles.clear();impl_->owner_styles.clear();impl_->face_styles.clear();
    for(const auto& [key,color]:instance_colors){auto style=impl_->surface_style;style.color=color.name(QColor::HexArgb).toStdString();impl_->instance_styles[key]=style;}
    for(const auto& [key,color]:face_colors){auto style=impl_->surface_style;style.color=color.name(QColor::HexArgb).toStdString();impl_->face_styles[key]=style;}
    impl_->body_surface_face_colors = std::move(face_colors);
    update();
}

void MeshView::set_transient_point_transform(
    std::function<zima::kernel::Vec3(const zima::kernel::Vec3&)> transform) {
    impl_->transient_point_transform = std::move(transform);
    // Changing the document/occurrence coordinate mapping is not a request
    // to destroy the command preview. refresh_scene() re-establishes this
    // mapping while Primitive Properties is open; clearing here made the
    // already calculated cyan Box/Cylinder/... wire disappear immediately,
    // and rollback editing triggered the same loss a second time. Preview
    // lifetime is owned explicitly by set_transient_edges({}) when the
    // dialog closes or its operation changes.
    update();
}

double MeshView::world_tolerance_for_pixels(double pixels) const {
    if (!std::isfinite(pixels) || pixels < 0.0 || height() <= 0) return 0.0;
    double visible_half_height = impl_->view_scale;
    if (impl_->fly_navigation_enabled &&
        impl_->projection_mode == ProjectionMode::Perspective) {
        const double distance = (impl_->center + impl_->orbit_center_offset - impl_->fly_position).length();
        visible_half_height = std::max(0.001, distance * std::tan(
            impl_->perspective_field_of_view * std::numbers::pi / 360.0));
    }
    return 2.0 * visible_half_height * pixels /
        static_cast<double>(height());
}

double MeshView::world_length_for_pixels_at(kernel::Vec3 anchor,double pixels) const {
    if(width()<=0||height()<=0||!std::isfinite(pixels)||pixels<=0)return 0.;
    const auto projection=impl_->projection(width(),height());
    const auto clip=projection*impl_->view()*QVector4D(anchor.x,anchor.y,anchor.z,1);
    if(!std::isfinite(clip.w())||clip.w()<=1.e-9||!(projection(1,1)>0.))return 0.;
    return pixels*2.*clip.w()/(double(height())*projection(1,1));
}

Qt::KeyboardModifiers MeshView::confirmation_modifiers() const {
    return impl_->confirmation_modifiers;
}

void MeshView::notify_confirmation(Qt::KeyboardModifiers modifiers) {
    if (impl_->confirmed_candidate && impl_->confirmation_callback) {
        // Confirmation handlers may immediately change the selection contract
        // or rebuild the scene. Both operations clear confirmed_candidate, so
        // never expose a reference into that optional to the callback.
        const ViewerCandidate candidate = *impl_->confirmed_candidate;
        const QScopedValueRollback guard(impl_->confirmation_modifiers,modifiers);
        impl_->confirmation_callback(candidate);
    }
}

void MeshView::fit_points(const std::vector<zima::kernel::Vec3>& points,bool preserve_navigation_frame) {
    if(points.empty())return;
    auto minimum=points.front(),maximum=minimum;
    for(const auto& p:points) {
        if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z))return;
        minimum={std::min(minimum.x,p.x),std::min(minimum.y,p.y),std::min(minimum.z,p.z)};
        maximum={std::max(maximum.x,p.x),std::max(maximum.y,p.y),std::max(maximum.z,p.z)};
    }
    impl_->resize_shift_pixels={};
    const QVector3D frame_center((minimum.x+maximum.x)/2,(minimum.y+maximum.y)/2,(minimum.z+maximum.z)/2);
    if(preserve_navigation_frame)impl_->orbit_center_offset=frame_center-impl_->center;
    else {impl_->center=frame_center;impl_->orbit_center_offset={};}
    const double radius=std::hypot(maximum.x-minimum.x,maximum.y-minimum.y,maximum.z-minimum.z)/2;
    const double dpi=physicalDpiY()>=50&&physicalDpiY()<=400?physicalDpiY():96.;
    const double aspect=static_cast<double>(std::max(width(),1))/std::max(height(),1);
    const auto frame_radius=static_cast<float>(radius>1e-9?radius:std::max(height(),1)*25.4/(2*dpi));
    if(!preserve_navigation_frame)impl_->radius=frame_radius;
    impl_->view_scale=radius>1e-9?static_cast<float>(radius*1.2/std::min(aspect,1.)):frame_radius;
    impl_->pan_pixels={};
    if(impl_->fly_navigation_enabled)impl_->place_fly_camera_at_orbit_position();
    impl_->candidates.clear();
    impl_->rescale_reference_helpers();
    update();
}

void MeshView::fit_all() {
    impl_->resize_shift_pixels={};
    impl_->orbit_center_offset={};
    // World coordinates are millimetres. Qt reports widget DPI in the same
    // logical-pixel units as height(), so startup is approximately 1:1 on
    // this monitor, independently of window size and desktop scaling.
    const double dpi = physicalDpiY() >= 50 && physicalDpiY() <= 400
        ? physicalDpiY() : 96.0;
    const float empty_half_extent = static_cast<float>(
        std::max(height(), 1) * 25.4 / (2.0 * dpi));
    std::vector<zima::kernel::Vec3> bounds = impl_->mesh.vertices;
    if(impl_->result_display_bounds.valid)for(const auto point:impl_->result_display_bounds.corners())bounds.push_back(point);
    std::vector<zima::kernel::Vec3> reference_centers;
    double reference_extent = 0.5;
    bool has_reference_extent = false;
    for (const auto& edge : impl_->mesh.edges) {
        if (is_screen_constant_plane(edge.reference.semantic_key)) {
            const std::size_t count = edge.points.size() > 1
                ? edge.points.size() - 1 : edge.points.size();
            if (count == 0) continue;
            has_reference_extent = true;
            zima::kernel::Vec3 center;
            for (std::size_t index = 0; index < count; ++index) {
                center.x += edge.points[index].x;
                center.y += edge.points[index].y;
                center.z += edge.points[index].z;
            }
            center = {center.x / count, center.y / count, center.z / count};
            reference_centers.push_back(center);
            for (std::size_t index = 0; index < count; ++index) {
                reference_extent = std::max(reference_extent,
                    std::hypot(std::hypot(edge.points[index].x - center.x,
                                         edge.points[index].y - center.y),
                               edge.points[index].z - center.z));
            }
            continue;
        }
        bounds.insert(bounds.end(), edge.points.begin(), edge.points.end());
    }
    for (const auto& point : impl_->mesh.points) {
                if (!impl_->origin_reference_visible(point.reference)) continue;
        const bool preview_helper =
            point.reference.semantic_key == "preview:plane-offset-point" ||
            impl_->feature_preview_owner_ids.contains(point.reference.owner_id);
        if (point.reference.semantic_key == "origin:point" ||
            point.reference.semantic_key == "external_point:sketch_origin" || preview_helper) {
            reference_centers.push_back(point.position);
        } else {
            bounds.push_back(point.position);
        }
    }
    for (const auto& axis : impl_->mesh.axes) {
                if (!impl_->origin_reference_visible(axis.reference)) continue;
        const bool origin = axis.reference.semantic_key.starts_with("origin:axis:");
        if (axis.reference.semantic_key.starts_with("sketch_axis:")) {
            reference_centers.push_back(axis.point);
            continue;
        }
        if (origin) {
            has_reference_extent = true;
            reference_centers.push_back(axis.point);
            reference_extent = std::max(reference_extent, axis.display_length);
            continue;
        }
        const double first = origin ? 0.0 : -axis.display_length * 0.5;
        const double second = origin ? axis.display_length : axis.display_length * 0.5;
        bounds.push_back({axis.point.x + axis.direction.x * first,
                          axis.point.y + axis.direction.y * first,
                          axis.point.z + axis.direction.z * first});
        bounds.push_back({axis.point.x + axis.direction.x * second,
                          axis.point.y + axis.direction.y * second,
                          axis.point.z + axis.direction.z * second});
    }
    for (const auto& dimension : impl_->mesh.dimensions) {
        bounds.push_back(dimension.witness_first);
        bounds.push_back(dimension.witness_second);
        bounds.push_back(dimension.line_first);
        bounds.push_back(dimension.line_second);
    }
    // Pending primitive bodies are analytical transient wires until OK, so
    // they are intentionally absent from mesh.vertices/mesh.edges. They are
    // nevertheless the primary object the user needs framed while entering
    // Box/Cylinder/etc. parameters.
    for (const auto& edge : impl_->transient_edges) {
        bounds.insert(bounds.end(), edge.points.begin(), edge.points.end());
    }
    if (bounds.empty() && reference_centers.empty()) {
        impl_->center = {};
        impl_->radius = empty_half_extent;
        impl_->view_scale = empty_half_extent;
        // This is the degenerate "nothing to frame yet" case (no origin
        // geometry has even been generated into the mesh yet) -- it must
        // NOT lock in reference_view_scale_initialized, otherwise a
        // premature call here (before the real origin-only fit below ever
        // runs) would permanently freeze the screen-constant baseline at an
        // arbitrary 1.4F, unrelated to the origin's actual rendered extent.
        if (!impl_->reference_view_scale_initialized) {
            impl_->reference_view_scale = 1.4F;
        }
        impl_->pan_pixels = {};
        if (impl_->fly_navigation_enabled)
            impl_->place_fly_camera_at_orbit_position();
        return;
    }
    if (bounds.empty()) {
        // No real body/user geometry yet (e.g. a brand-new empty Part): the
        // scene contains only origin axes/planes/points. Frame the view
        // around their actual rendered extent (reference_extent, tracking
        // axis display_length / plane half-diagonal) rather than around the
        // tiny cluster of near-zero center points in reference_centers,
        // which would otherwise make the fixed-length origin axes appear
        // enormous relative to an overly tight fit radius.
        zima::kernel::Vec3 center{};
        if (!reference_centers.empty()) {
            for (const auto& point : reference_centers) {
                center.x += point.x;
                center.y += point.y;
                center.z += point.z;
            }
            const double count = static_cast<double>(reference_centers.size());
            center = {center.x / count, center.y / count, center.z / count};
        }
        impl_->center = QVector3D(static_cast<float>(center.x),
                                   static_cast<float>(center.y),
                                   static_cast<float>(center.z));
        // Add headroom around the origin's own extent so the axes/planes
        // do not fill the entire viewport edge-to-edge (matches the visual
        // margin a body with real bounds gets from its own surrounding
        // whitespace once panned/zoomed by the user).
        const float reference_frame_scale = static_cast<float>(
            std::max(reference_extent, 0.5) * 2.0);
        impl_->radius = std::max(
            reference_frame_scale, empty_half_extent);
        impl_->view_scale = impl_->radius;
        // Only establish the screen-constant reference baseline the FIRST
        // time it is ever needed. Once set, it must survive every later
        // fit_all() -- including calls made after real geometry (an Axis,
        // Plane, body...) has been added -- so the Origin (and every
        // container's own origin) keeps an identical apparent size in the
        // View no matter how far the camera has to zoom out to frame newly
        // added, more distant geometry. Resetting it on every fit_all() call
        // (the previous behaviour) made the Origin visibly shrink each time
        // "Zobrazit vše" had to zoom out further than before.
        // A point alone does not define datum display size. Keep initialization
        // pending until real plane/axis display geometry reaches the viewer.
        if (!impl_->reference_view_scale_initialized && has_reference_extent) {
            // Decouple real-world startup scale from screen-constant datum
            // size: use the monitor metric scale for the world, but keep document
            // and container Origins at their established LCD size.
            impl_->reference_view_scale = reference_frame_scale;
            impl_->reference_view_scale_initialized = true;
        }
        impl_->pan_pixels = {};
        if (impl_->fly_navigation_enabled)
            impl_->place_fly_camera_at_orbit_position();
        return;
    }
    zima::kernel::Vec3 minimum{
        std::numeric_limits<double>::max(), std::numeric_limits<double>::max(),
        std::numeric_limits<double>::max()};
    zima::kernel::Vec3 maximum{
        std::numeric_limits<double>::lowest(), std::numeric_limits<double>::lowest(),
        std::numeric_limits<double>::lowest()};
    for (const auto& point : bounds) {
        minimum.x = std::min(minimum.x, point.x);
        minimum.y = std::min(minimum.y, point.y);
        minimum.z = std::min(minimum.z, point.z);
        maximum.x = std::max(maximum.x, point.x);
        maximum.y = std::max(maximum.y, point.y);
        maximum.z = std::max(maximum.z, point.z);
    }
    impl_->center = QVector3D(
        static_cast<float>((minimum.x + maximum.x) / 2.0),
        static_cast<float>((minimum.y + maximum.y) / 2.0),
        static_cast<float>((minimum.z + maximum.z) / 2.0));
    const QVector3D diagonal(
        static_cast<float>(maximum.x - minimum.x),
        static_cast<float>(maximum.y - minimum.y),
        static_cast<float>(maximum.z - minimum.z));
    impl_->radius = std::max(diagonal.length() / 2.0F, 0.5F);
    // A bounding sphere guarantees that every corner fits the orthographic
    // projection, but using its radius verbatim leaves the outermost corner
    // directly on the viewport edge.  Keep a modest frame around newly
    // created geometry so the complete primitive is visible immediately.
    // In a portrait/narrow viewport the horizontal half-extent is
    // view_scale * aspect, therefore compensate for aspect ratios below 1.
    constexpr float fit_margin = 1.20F;
    const float aspect = height() > 0
        ? static_cast<float>(std::max(width(), 1)) /
            static_cast<float>(height())
        : 1.0F;
    const float narrow_view_compensation = 1.0F / std::min(aspect, 1.0F);
    impl_->view_scale = bounds.size() == 1
        ? std::max(impl_->reference_view_scale,
              empty_half_extent)
        : impl_->radius * fit_margin * narrow_view_compensation;
    // Only establish the screen-constant reference baseline once (see the
    // identical guard/comment in the origin-only branch above). A document
    // that already has an established reference_view_scale (from an earlier
    // fit, or restored from a saved camera state) must keep it unchanged
    // here, otherwise every "Zobrazit vše" after adding new, farther-away
    // geometry would re-baseline the ratio to 1.0 and make the Origin (and
    // every container's own origin) visibly shrink.
    if (!impl_->reference_view_scale_initialized && has_reference_extent) {
        // A document may be opened for the first time with an already large
        // persisted body. The body controls only the camera fit; it must not
        // establish the LCD size of datum axes/planes. Use the datum's own
        // model extent exactly like the origin-only branch above, so opening
        // a 10 mm and a 10 m Part presents an identical Origin on screen.
        impl_->reference_view_scale = static_cast<float>(
            std::max(reference_extent, 0.5) * 2.0);
        impl_->reference_view_scale_initialized = true;
    }
    impl_->pan_pixels = {};
    if (impl_->fly_navigation_enabled)
        impl_->place_fly_camera_at_orbit_position();
    update();
}

void MeshView::set_display_mode(DisplayMode mode) {
    if(impl_->visible_reference_selection) {
        impl_->candidates.clear();impl_->has_candidates_position=false;impl_->active_candidate=0;
    }
    impl_->display_mode = mode;
    update();
}

void MeshView::set_analysis_mesh_edges(bool visible) {
    if(impl_->analysis_mesh_edges==visible)return;
    impl_->analysis_mesh_edges=visible;update();
}

DisplayMode MeshView::display_mode() const { return impl_->display_mode; }

void MeshView::set_projection_mode(ProjectionMode mode) {
    if (impl_->projection_mode == mode) return;
    if (impl_->camera_animation != nullptr) {
        impl_->camera_animation->stop();
        impl_->camera_animation = nullptr;
    }
    impl_->projection_mode = mode;
    impl_->candidates.clear();
    update();
}

ProjectionMode MeshView::projection_mode() const {
    return impl_->projection_mode;
}

void MeshView::set_fly_navigation_enabled(bool enabled) {
    if (impl_->fly_navigation_enabled == enabled) return;
    if (impl_->camera_animation != nullptr) {
        impl_->camera_animation->stop();
        impl_->camera_animation = nullptr;
    }
    if (enabled) {
        impl_->place_fly_camera_at_orbit_position();
        impl_->fly_navigation_enabled = true;
        setFocus(Qt::OtherFocusReason);
        impl_->candidates.clear();
        update();
        return;
    }
    // Fly navigation is independent of projection. Leaving it restores the
    // ordinary isometric CAD camera but keeps the selected Ortho/Perspective
    // projection unchanged.
    impl_->fly_navigation_enabled = false;
    impl_->orientation = default_camera_orientation();
    impl_->pan_pixels = {};
    fit_all();
}

bool MeshView::fly_navigation_enabled() const {
    return impl_->fly_navigation_enabled;
}

void MeshView::set_cursor_orbit_enabled(bool enabled) {
    impl_->cursor_orbit_enabled=enabled;
    impl_->middle_orbit_pivot.reset();
}

bool MeshView::cursor_orbit_enabled() const {return impl_->cursor_orbit_enabled;}

namespace {
// Shared camera transition helper for set_standard_view/set_view_direction,
// matching Python's animate_standard_view/animate_view_normal: slerp the
// orientation and ease pan back to zero over ANIMATION_DURATION_MS with an
// InOutCubic curve instead of a hard jump cut.
constexpr int kAnimationDurationMs = 850;
}  // namespace

void MeshView::animate_orientation_to(const QQuaternion& target, bool preserve_pan,int duration_ms) {
    if (impl_->camera_animation != nullptr) {
        impl_->camera_animation->stop();
        impl_->camera_animation = nullptr;
    }
    const QQuaternion start_orientation = impl_->orientation;
    const QPointF start_pan = impl_->pan_pixels;
    const auto start_center_offset=impl_->orbit_center_offset;
    auto* animation = new QVariantAnimation(this);
    animation->setStartValue(0.0);
    animation->setEndValue(1.0);
    animation->setDuration(std::max(0,duration_ms));
    animation->setEasingCurve(QEasingCurve::InOutCubic);
    connect(animation, &QVariantAnimation::valueChanged, this,
        [this, start_orientation, target, start_pan, start_center_offset, preserve_pan](const QVariant& raw) {
            const float progress = static_cast<float>(raw.toDouble());
            impl_->orientation =
                QQuaternion::slerp(start_orientation, target, progress);
            impl_->pan_pixels = preserve_pan ? start_pan : start_pan * (1.0 - progress);
            impl_->orbit_center_offset=preserve_pan?start_center_offset:start_center_offset*(1.0F-progress);
            update();
        });
    connect(animation, &QVariantAnimation::finished, this, [this, animation] {
        if (impl_->camera_animation == animation) impl_->camera_animation = nullptr;
    });
    impl_->camera_animation = animation;
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}

void MeshView::animate_camera_state(const std::array<float, 11>& state) {
    if (!std::all_of(state.begin(), state.end(), [](float value) {
            return std::isfinite(value);
        }) || state[4] <= 0.0F) return;
    if (impl_->camera_animation != nullptr) {
        impl_->camera_animation->stop();
        impl_->camera_animation = nullptr;
    }
    const QQuaternion start_orientation = impl_->orientation;
    const QPointF start_pan = impl_->pan_pixels;
    const float start_scale = impl_->view_scale;
    const float start_reference_scale = impl_->reference_view_scale;
    const auto start_center_offset=impl_->orbit_center_offset;
    const QVector3D target_center_offset(state[8],state[9],state[10]);
    const QQuaternion target_orientation =
        QQuaternion(state[0], state[1], state[2], state[3]).normalized();
    const QPointF target_pan(state[5], state[6]);
    const float target_scale = state[4];
    // reference_view_scale must be restored alongside view_scale, otherwise
    // the screen-constant origin axis/plane ratio drifts to a stale value
    // after restoring a saved "Pohledy" view.
    const float target_reference_scale = state[7] > 0.0F ? state[7] : target_scale;
    auto* animation = new QVariantAnimation(this);
    animation->setStartValue(0.0);
    animation->setEndValue(1.0);
    animation->setDuration(kAnimationDurationMs);
    animation->setEasingCurve(QEasingCurve::InOutCubic);
    connect(animation, &QVariantAnimation::valueChanged, this,
        [this, start_orientation, target_orientation, start_pan, target_pan,
            start_scale, target_scale, start_reference_scale,
            target_reference_scale,start_center_offset,target_center_offset](const QVariant& raw) {
            const float progress = static_cast<float>(raw.toDouble());
            impl_->orientation = QQuaternion::slerp(
                start_orientation, target_orientation, progress);
            impl_->pan_pixels = start_pan +
                (target_pan - start_pan) * static_cast<double>(progress);
            impl_->view_scale = start_scale +
                (target_scale - start_scale) * progress;
            impl_->reference_view_scale = start_reference_scale +
                (target_reference_scale - start_reference_scale) * progress;
            impl_->orbit_center_offset=start_center_offset+(target_center_offset-start_center_offset)*progress;
            impl_->candidates.clear();
            update();
        });
    connect(animation, &QVariantAnimation::finished, this, [this, animation] {
        if (impl_->camera_animation == animation) impl_->camera_animation = nullptr;
        impl_->rescale_reference_helpers();
    });
    impl_->camera_animation = animation;
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}


void MeshView::reset_model_orientation() {
    if (impl_->camera_animation) {
        impl_->camera_animation->stop();
        impl_->camera_animation = nullptr;
    }
    impl_->orientation = default_camera_orientation();
    // Let the new model's own datum geometry establish its screen scale.
    impl_->reference_view_scale_initialized = false;
    impl_->pan_pixels = {};
    impl_->orbit_center_offset = {};
    impl_->candidates.clear();
    if (impl_->fly_navigation_enabled) impl_->place_fly_camera_at_orbit_position();
    update();
}

void MeshView::set_standard_view(StandardView view) {
    float yaw{};
    float pitch{};
    switch (view) {
        case StandardView::Isometric:
            yaw = 215.264F; pitch = -45.0F;
            break;
        case StandardView::Front:
            yaw = 180.0F; pitch = -90.0F;
            break;
        case StandardView::Back:
            yaw = 0.0F; pitch = -90.0F;
            break;
        case StandardView::Left:
            yaw = -90.0F; pitch = -90.0F;
            break;
        case StandardView::Right:
            yaw = 90.0F; pitch = -90.0F;
            break;
        case StandardView::Top:
            yaw = 0.0F; pitch = 0.0F;
            break;
        case StandardView::Bottom:
            yaw = 180.0F; pitch = 180.0F;
            break;
    }
    const QQuaternion target =
        QQuaternion::fromAxisAndAngle(1.0F, 0.0F, 0.0F, pitch) *
        QQuaternion::fromAxisAndAngle(0.0F, 0.0F, 1.0F, yaw);
    impl_->candidates.clear();
    animate_orientation_to(target);
}

void MeshView::set_view_direction(const zima::kernel::Vec3& direction) {
    set_view_direction(direction, 0.0F);
}

void MeshView::set_view_direction(
    const zima::kernel::Vec3& direction, float roll_degrees, bool preserve_pan,int duration_ms) {
    const double length = std::sqrt(direction.x * direction.x +
        direction.y * direction.y + direction.z * direction.z);
    if (!std::isfinite(length) || length <= 1.0e-12) {
        throw std::invalid_argument("View direction must be finite and non-zero");
    }
    const double x = direction.x / length;
    const double y = direction.y / length;
    const double z = direction.z / length;
    const double horizontal = std::hypot(x, y);
    const float yaw = horizontal > 1.0e-12
        ? static_cast<float>(std::atan2(x, y) * 180.0 / std::numbers::pi) : 0.0F;
    const float pitch = static_cast<float>(
        std::atan2(-horizontal, -z) * 180.0 / std::numbers::pi);
    const QQuaternion target =
        QQuaternion::fromAxisAndAngle(0.0F, 0.0F, 1.0F, roll_degrees) *
        QQuaternion::fromAxisAndAngle(1.0F, 0.0F, 0.0F, pitch) *
        QQuaternion::fromAxisAndAngle(0.0F, 0.0F, 1.0F, yaw);
    impl_->candidates.clear();
    animate_orientation_to(target,preserve_pan,duration_ms);
}

void MeshView::set_dimension_visibility_filter(std::function<bool(const zima::kernel::ViewerDimension&)> filter) {
    impl_->dimension_visibility_filter=std::move(filter);impl_->candidates.clear();update();
}
void MeshView::set_dimension_relations(std::map<std::pair<std::string,std::string>,std::string> values) {
    if(impl_->dimension_relations==values)return;
    impl_->dimension_relations=std::move(values);impl_->relation_marks->labels.clear();impl_->relation_marks->update();update();
}
bool MeshView::event(QEvent* event) {
    if(impl_&&(event->type()==QEvent::Hide||event->type()==QEvent::WindowDeactivate||event->type()==QEvent::UngrabMouse))
        finish_motion_control(true);
    if(event->type()==QEvent::ToolTip) {
        const auto candidate=hovered_candidate();
        if(candidate&&candidate->kind==CandidateKind::Dimension) {
            if(candidate->semantic_key=="parameter:corner_first"||candidate->semantic_key=="parameter:corner_last") {
                const auto* help=static_cast<QHelpEvent*>(event);
                QToolTip::showText(help->globalPos(),tr("Uzavření rohu")+QStringLiteral(" · ")+
                    (candidate->semantic_key=="parameter:corner_first"?tr("První konec"):tr("Druhý konec")),this);
                return true;
            }
            const auto relation=impl_->dimension_relations.find({candidate->owner_id,candidate->semantic_key});
            if(relation!=impl_->dimension_relations.end()) {
                const auto* help=static_cast<QHelpEvent*>(event);
                QToolTip::showText(help->globalPos(),"<pre>"+QString::fromStdString(relation->second).toHtmlEscaped()+"</pre>",this);
                return true;
            }
        }
        QToolTip::hideText();
    }
    return QOpenGLWidget::event(event);
}
void MeshView::set_reference_visibility(
    ReferenceVisibility reference, bool visible) {
    switch (reference) {
        case ReferenceVisibility::Surfaces:
            if(impl_->show_surfaces!=visible){impl_->show_surfaces=visible;if(impl_->surface_source_mesh)set_mesh(*impl_->surface_source_mesh,false);}
            break;
        case ReferenceVisibility::Origins:
            impl_->show_origins = visible;
            impl_->candidates.clear();
            if (!visible && impl_->component_origin_handle && impl_->confirmed_candidate &&
                !impl_->origin_visible({impl_->confirmed_candidate->owner_id,
                    impl_->confirmed_candidate->semantic_key,impl_->confirmed_candidate->instance_path})) clear_selection();
            break;
        case ReferenceVisibility::Points: impl_->show_points = visible; impl_->candidates.clear(); break;
        case ReferenceVisibility::AxisPoints: impl_->show_axis_points = visible; impl_->candidates.clear(); break;
        case ReferenceVisibility::Axes: impl_->show_axes = visible; impl_->candidates.clear(); break;
        case ReferenceVisibility::Planes: impl_->show_planes = visible; impl_->candidates.clear(); break;
        case ReferenceVisibility::Symbols:
            impl_->show_symbols=visible;impl_->candidates.clear();
            if(!visible&&impl_->confirmed_candidate&&impl_->confirmed_candidate->kind==CandidateKind::Symbol)clear_selection();
            break;
        case ReferenceVisibility::Sketches: impl_->show_sketches = visible; impl_->candidates.clear(); break;
        case ReferenceVisibility::Dimensions:
            impl_->show_dimensions = visible;
            impl_->candidates.clear();
            if (!visible && impl_->confirmed_candidate && impl_->confirmed_candidate->kind == CandidateKind::Dimension) clear_selection();
            break;
    }
    update();
}

bool MeshView::reference_visible(ReferenceVisibility reference) const {
    switch (reference) {
        case ReferenceVisibility::Surfaces: return impl_->show_surfaces;
        case ReferenceVisibility::Origins: return impl_->show_origins;
        case ReferenceVisibility::Points: return impl_->show_points;
        case ReferenceVisibility::AxisPoints: return impl_->show_axis_points;
        case ReferenceVisibility::Axes: return impl_->show_axes;
        case ReferenceVisibility::Planes: return impl_->show_planes;
        case ReferenceVisibility::Symbols: return impl_->show_symbols;
        case ReferenceVisibility::Sketches: return impl_->show_sketches;
        case ReferenceVisibility::Dimensions: return impl_->show_dimensions;
    }
    return false;
}

void MeshView::set_component_origin_handle(std::optional<EdgeKey> reference,
        std::vector<std::pair<kernel::Vec3,kernel::Vec3>> guides,std::string value_label) {
    impl_->component_origin_handle = std::move(reference);
    impl_->component_origin_guides=std::move(guides);impl_->component_origin_value_label=std::move(value_label);
    update();
}

void MeshView::set_origin_visibility_filter(std::function<bool(const EdgeKey&)> filter,
        std::function<bool()> all_occurrence_origins_hidden) {
    impl_->origin_visibility_filter = std::move(filter);
    impl_->all_occurrence_origins_hidden=std::move(all_occurrence_origins_hidden);
    impl_->candidates.clear();
    update();
}

void MeshView::set_document_origin(const std::string& owner_id) {
    if(impl_->document_origin_id==owner_id)return;
    impl_->document_origin_id=owner_id;update();
}

void MeshView::set_editing_origin_visible(bool visible) {
    if (impl_->editing_origin_visible == visible) return;
    impl_->editing_origin_visible = visible;
    update();
}

void MeshView::initializeGL() {
    end_rigid_motion();
    initializeOpenGLFunctions();
    impl_->surface_images.clear();
    glEnable(GL_DEPTH_TEST);
    // Viewer meshes are persisted/reference geometry, not an OCCT
    // presentation.  Their winding is not a visibility contract and can be
    // reversed by mirrors or occurrence transforms.  Python consequently
    // renders both sides as well.  Back-face culling here made whole faces
    // disappear from the depth pass, which in turn broke both hidden-line
    // modes and made the visible body disagree with the two-sided picker.
    glDisable(GL_CULL_FACE);
    glClearColor(0.14F, 0.16F, 0.18F, 1.0F);
    impl_->program.addShaderFromSourceCode(QOpenGLShader::Vertex,
        "#version 330 core\n"
        "layout(location=0) in vec3 position;\n"
        "layout(location=1) in vec3 normal;\n"
        "layout(location=2) in vec3 fieldColor;\n"
        "layout(location=3) in vec3 resultDisplacement;\n"
        "layout(location=4) in float motionSlot;\n"
        "uniform int motionEnabled;uniform sampler2D motionMatrices;\n"
        "uniform float deformationOffset;uniform vec4 quickClipPlane;\n"
        "out vec3 resultColor;\n"
        "uniform mat4 mvp;\n"
        "uniform mat3 normalMatrix;\n"
        "out vec3 viewNormal;\n"
        "uniform mat4 zebraView;uniform int zebra;out vec3 zebraRay;\n"
        "uniform vec4 textureU;uniform vec4 textureV;out vec2 materialUV;\n"
        "uniform int textureEnabled;uniform int unlit;uniform int scalarField;\n"
        "void main(){ mat4 motion=mat4(1);if(motionEnabled!=0){int slot=int(motionSlot);"
        "motion=mat4(texelFetch(motionMatrices,ivec2(0,slot),0),texelFetch(motionMatrices,ivec2(1,slot),0),"
        "texelFetch(motionMatrices,ivec2(2,slot),0),texelFetch(motionMatrices,ivec2(3,slot),0));}"
        " zebraRay=zebra==2?(zebraView*motion*vec4(position,1.0)).xyz:vec3(0,0,-1);"
        " resultColor=fieldColor; viewNormal = normalize(normalMatrix * mat3(motion) * normal);"
        " materialUV=vec2(0);if(textureEnabled!=0 && unlit==0 && scalarField==0)"
        " materialUV=vec2(dot(textureU,vec4(position,1)),dot(textureV,vec4(position,1)));"
        " vec4 p=vec4(position + deformationOffset * resultDisplacement, 1.0);"
        " gl_ClipDistance[0]=dot(quickClipPlane,motion*p);gl_Position=mvp*motion*p; }\n");
    impl_->program.addShaderFromSourceCode(QOpenGLShader::Fragment, R"GLSL(
#version 330 core
uniform vec4 color;
uniform int unlit;
uniform int scalarField;
in vec3 resultColor;
uniform float roughness;
uniform float metallic;
uniform int textureEnabled;
uniform sampler2D surfaceImage;
in vec2 materialUV;
in vec3 viewNormal;
in vec3 zebraRay;
uniform int zebra;
out vec4 fragmentColor;
// Procedural studio radiance: broad fill plus two softbox reflections.
// This is view shading only; no OCCT or scene-geometry reconstruction.
vec3 studio(vec3 r,float rough){
    float width=mix(150.0,3.0,rough*rough);
    float a=pow(max(dot(r,normalize(vec3(-.65,.6,.5))),0.0),width);
    float b=pow(max(dot(r,normalize(vec3(.8,.25,.4))),0.0),width*.55);
    float horizon=smoothstep(-.6,.8,r.y);
    return mix(vec3(.055,.065,.085),vec3(.4,.44,.5),horizon)+vec3(1.8)*a+vec3(.8,.9,1.1)*b;
}
void main(){
    if(scalarField!=0){fragmentColor=vec4(resultColor,1.0);return;}
    if(unlit!=0){fragmentColor=color;return;}
    vec3 n=normalize(viewNormal);if(n.z<0.0)n=-n;
    if(zebra!=0){
        // Camera-fixed environment. Preserve face normals at sharp boundaries
        // and filter the stripes where the reflected signal is undersampled.
        vec3 r=reflect(normalize(zebraRay),n);
        float phase=dot(r,normalize(vec3(0.35,1.0,0.12)))*36.0;
        float width=max(0.001,fwidth(phase));
        float stripe=smoothstep(-min(width,1.0),min(width,1.0),sin(phase));
        float band=mix(stripe,0.5,smoothstep(1.0,3.14,width));
        fragmentColor=vec4(mix(vec3(0.045),vec3(0.97),band),color.a);
        return;
    }
    vec3 v=vec3(0,0,1);vec3 l=normalize(vec3(.25,.35,.902));
    vec3 h=normalize(l+v);float nv=max(dot(n,v),.001),nl=max(dot(n,l),0.0);
    float rough=clamp(roughness,.04,1.0);float metal=clamp(metallic,0.0,1.0);
    vec3 albedo=color.rgb;
    if(textureEnabled!=0)albedo*=texture(surfaceImage,materialUV).rgb;
    vec3 base=pow(albedo,vec3(2.2));vec3 f0=mix(vec3(.04),base,metal);
    vec3 fresnel=f0+(1.0-f0)*pow(1.0-nv,5.0);
    float a=rough*rough,a2=a*a;float nh=max(dot(n,h),0.0);
    float d=a2/(3.14159*pow(nh*nh*(a2-1.0)+1.0,2.0));
    float k=(rough+1.0)*(rough+1.0)/8.0;
    float visibility=nv/(nv*(1.0-k)+k)*nl/(nl*(1.0-k)+k);
    vec3 reflected=studio(reflect(-v,n),rough)*fresnel;
    vec3 direct=d*visibility*fresnel/(4.0*nv*max(nl,.001))*nl*.65;
    vec3 diffuse=base*(1.0-metal)*(.32+.68*nl);
    vec3 linear=diffuse+reflected+direct;
    fragmentColor=vec4(pow(clamp(linear,0.0,1.0),vec3(1.0/2.2)),color.a);
}
)GLSL");
    impl_->program.link();
    impl_->decal_program.addShaderFromSourceCode(QOpenGLShader::Vertex,
        "#version 330 core\nlayout(location=0) in vec3 position;layout(location=1) in vec2 texcoord;"
        "uniform mat4 mvp;uniform vec4 quickClipPlane;out vec2 uv;void main(){uv=texcoord;"
        "gl_ClipDistance[0]=dot(quickClipPlane,vec4(position,1.0));gl_Position=mvp*vec4(position,1.0);}");
    impl_->decal_program.addShaderFromSourceCode(QOpenGLShader::Fragment,
        "#version 330 core\nin vec2 uv;uniform sampler2D artwork;uniform float opacity;out vec4 fragmentColor;"
        "void main(){fragmentColor=texture(artwork,uv);fragmentColor.a*=opacity;if(fragmentColor.a<0.001)discard;}");
    impl_->decal_program.link();impl_->decals_dirty=true;
    impl_->vertex_array.create();
    impl_->vertex_array.bind();
    impl_->vertices.create();
    impl_->transparent_triangles.create();
    impl_->scalar_colors.create();impl_->scalar_colors_dirty=true;
    impl_->result_vectors.create();impl_->result_wire.create();impl_->result_dirty=true;impl_->result_wire_dirty=true;
    impl_->lines.create();
    impl_->editing_sketch_lines.create();impl_->uploaded_editing_sketch_wire_generation=0;
    impl_->selected_source_lines.create();
    impl_->selected_source_key.reset();impl_->selected_source_data.clear();
    impl_->selected_sheet_state_key.reset();
    impl_->selected_sheet_state_ranges.clear();
    impl_->silhouette.create();
    impl_->silhouette_view_direction.reset();
    impl_->silhouette_vertex_count = 0;
    upload_mesh();
    impl_->vertex_array.release();
}

void MeshView::set_preserve_screen_position_on_resize(bool enabled){
    impl_->preserve_screen_position_on_resize=enabled;
    if(!enabled)impl_->resize_shift_pixels={};
}

void MeshView::resizeGL(int, int) {
    const int current_width=width(),current_height=height();
    if(impl_->preserve_screen_position_on_resize&&impl_->viewport_width>0&&current_height==impl_->viewport_height){
        impl_->resize_shift_pixels.rx()+=(impl_->viewport_width-current_width)*.5;
    }
    impl_->viewport_width=current_width;
    impl_->viewport_height = std::max(1, current_height);
}

void MeshView::upload_mesh() {
    if (!isValid() || !impl_->gpu_dirty) return;
    impl_->rigid_translation_preview.reset();
    // A parked scene owns its existing buffers. A replacement allocates new
    // buffers once; restoring that scene reuses the original uploaded data.
    impl_->vertices.create();impl_->lines.create();impl_->silhouette.create();
    QElapsedTimer upload_timer;upload_timer.start();
    const auto upload_phase=[&](const char* name) {
        if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,"Viewer upload %s: %.3f ms\n",name,upload_timer.nsecsElapsed()/1e6);
        upload_timer.restart();
    };
    setProperty("gpuMeshUploadCount",property("gpuMeshUploadCount").toULongLong()+1);
    auto previous_smooth=std::move(impl_->smooth_silhouette_triangles);
    auto previous_candidates=std::move(impl_->silhouette_candidates);
    const auto previous_direction=impl_->silhouette_view_direction;
    const auto previous_vertex_count=impl_->silhouette_vertex_count;
    std::optional<std::vector<float>> retained_shading;
    if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND")&&retained_scene_)
        std::fprintf(stderr,"Viewer shading prefix source: dirty=%d translated=%zu vertices=%zu/%zu triangles=%zu/%zu smooth=%zu refs=%zu/%zu\n",
            int(retained_scene_->gpu_dirty),retained_scene_->retained_translation_serial,
            retained_scene_->mesh.vertices.size(),impl_->mesh.vertices.size(),
            retained_scene_->mesh.triangles.size()/3,impl_->mesh.triangles.size()/3,
            retained_scene_->smooth_silhouette_triangles.size(),
            retained_scene_->mesh.triangle_references.size(),impl_->mesh.triangle_references.size());
    if(retained_scene_&&!retained_scene_->gpu_dirty&&!retained_scene_->retained_translation_serial&&
            !property("forceAdjacencyBuild").toBool())
        retained_shading=shaded_triangle_vertices_with_prefix(impl_->mesh,
            retained_scene_->mesh,retained_scene_->smooth_silhouette_triangles);
    if(retained_shading)setProperty("gpuShadingPrefixReuseCount",
        property("gpuShadingPrefixReuseCount").toULongLong()+1);
    auto packet_shading=retained_shading?std::optional<std::vector<float>>{}:impl_->assembly_shading.prepare(impl_->mesh);
    if(packet_shading&&qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_SHADING_EQUIVALENCE")) {
        const auto whole=shaded_triangle_vertices(impl_->mesh);
        if(whole.size()!=packet_shading->size()||std::memcmp(whole.data(),packet_shading->data(),whole.size()*sizeof(float)))
            throw std::runtime_error("Prepared Assembly shading differs from complete scene shading");
        std::fprintf(stderr,"Viewer Assembly shading equivalence passed: %zu triangles\n",impl_->mesh.triangles.size()/3);
    }
    if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND")&&packet_shading)
        std::fprintf(stderr,"Viewer Assembly shading reused_triangles=%zu built_triangles=%zu\n",
            impl_->assembly_shading.reused_triangles(),impl_->assembly_shading.built_triangles());
    const auto vertex_data = retained_shading?std::move(*retained_shading):
        packet_shading?std::move(*packet_shading):shaded_triangle_vertices(impl_->mesh);
    impl_->smooth_silhouette_triangles=zima::viewer::smooth_silhouette_triangles(impl_->mesh,vertex_data);
    impl_->smooth_silhouette_blocks=zima::viewer::smooth_silhouette_blocks(impl_->smooth_silhouette_triangles);
    impl_->silhouette_color_key.reset();impl_->silhouette_highlight_ranges.clear();
    impl_->vertices.bind();
    impl_->vertices.allocate(vertex_data.data(),
        static_cast<int>(vertex_data.size() * sizeof(float)));

    upload_phase("triangles");
    std::vector<float> line_data;
    impl_->line_ranges.clear();
    impl_->container_color_key.reset();impl_->wire_has_individual_colors=false;
    impl_->line_mesh_edge_indices.clear();
    impl_->display_helper_line_indices.clear();
    // A first paint or GL rebuild can happen while the private editor is
    // already open. Its model wires still belong only to the small buffer;
    // including them here would leave ghost edges after the layer is removed.
    const auto material_edge_count=impl_->editing_sketch_layer
        ?impl_->editing_sketch_layer->counts[0]:impl_->mesh.edges.size();
    for (std::size_t mesh_edge_index = 0;
         mesh_edge_index < material_edge_count; ++mesh_edge_index) {
        const auto& edge = impl_->mesh.edges[mesh_edge_index];
        // Datum/work-plane rectangles are rendered later by QPainter after
        // applying the screen-constant reference scale. Uploading their raw
        // model-space border to the GL line pass as well draws a second,
        // differently-sized rectangle that separates from the real one
        // during zoom (the small flickering plane visible in 01.png).
        if (edge.overlay || is_screen_constant_plane(edge.reference.semantic_key) ||
            edge.points.size() < 2) continue;
        const auto first = static_cast<GLint>(line_data.size() / 6);
        const auto count = static_cast<GLsizei>(
            (edge.points.size() - 1) * 2);
        impl_->line_ranges.emplace_back(first, count);
        const auto& key=edge.reference.semantic_key;
        impl_->wire_has_individual_colors|=!edge.color.empty()||edge.construction||edge.dash_dot||edge.annotation.has_value()||key.starts_with("hole:cosmetic-thread:")||
            key.starts_with("thread:wire:")||key.starts_with("thread:boundary:");
        if(Impl::is_display_helper_line(edge))
            impl_->display_helper_line_indices.push_back(impl_->line_mesh_edge_indices.size());
        impl_->line_mesh_edge_indices.push_back(mesh_edge_index);
        // GL_LINES permits the complete ordinary wire to be rendered in one
        // draw call.  GL_LINE_STRIP required one call per persisted edge,
        // which meant about 29,000 driver calls per frame for the large STEP
        // reference model.
        for (std::size_t index = 1; index < edge.points.size(); ++index) {
            for (const auto& point :
                    {edge.points[index - 1], edge.points[index]}) {
                line_data.insert(line_data.end(), {
                    static_cast<float>(point.x), static_cast<float>(point.y),
                    static_cast<float>(point.z), 0.0F, 0.0F, 1.0F});
            }
        }
    }
    impl_->line_vertex_count = static_cast<GLsizei>(line_data.size() / 6);
    impl_->lines.bind();
    impl_->lines.allocate(line_data.data(),
        static_cast<int>(line_data.size() * sizeof(float)));

    upload_phase("edges");
    // Candidate silhouette edges: internal triangulation edges shared by
    // exactly two triangles of the same owning face (owner_id + semantic_key)
    // that are not already a persisted topological edge. Exact connectivity
    // may be retained across uploads; positions and normals always come from
    // the actual mesh. The visible subset is re-selected every frame from
    // the current camera direction in paintGL.
    {
        const bool profile_adjacency=qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND");
        // Native faces already use smooth_silhouette_triangles in paintGL.
        // Their triangulation-side candidates are never drawn or picked.
        // Keep the complete previous calculation available as a GUI oracle.
        const bool faceted_only=!property("forceFullSilhouetteAdjacency").toBool();
        const auto triangle_count=impl_->mesh.triangles.size()/3;
        // The selective path never consumes triangulation adjacency for a
        // native face. With no faceted candidate, coordinate classes and
        // topological exclusions cannot contribute any output. Smooth native
        // outlines still use their complete current vertices/normals above.
        const bool has_adjacency_inputs=!faceted_only||std::any_of(
            impl_->mesh.triangle_references.cbegin(),
            impl_->mesh.triangle_references.cbegin()+std::min(triangle_count,impl_->mesh.triangle_references.size()),
            [](const auto& reference){return !reference.valid();});
        QElapsedTimer adjacency_timer;
        if(profile_adjacency)adjacency_timer.start();
        const auto adjacency_phase=[&](const char* name) {
            if(profile_adjacency) {
                std::fprintf(stderr,"Viewer adjacency %s: %.3f ms\n",name,adjacency_timer.nsecsElapsed()/1e6);
                adjacency_timer.restart();
            }
        };
        using RoundedPoint=std::array<double,3>;
        struct PointHash {
            std::size_t operator()(const RoundedPoint& point) const {
                std::size_t hash=0;
                for(const auto value:point)
                    hash^=std::hash<double>{}(value)+0x9e3779b9+(hash<<6)+(hash>>2);
                return hash;
            }
        };
        using SharedKey=std::pair<std::string_view,std::pair<std::size_t,std::size_t>>;
        struct SharedHash {
            std::size_t operator()(const SharedKey& key) const {
                auto hash=std::hash<std::string_view>{}(key.first);
                for(const auto value:{key.second.first,key.second.second})
                    hash^=std::hash<std::size_t>{}(value)+0x9e3779b9+(hash<<6)+(hash>>2);
                return hash;
            }
        };
        std::unordered_set<SharedKey,SharedHash> topology_segments;
        std::size_t segment_count=0;
        for(const auto& edge:std::span(impl_->mesh.edges).first(material_edge_count))
            if(!edge.overlay&&edge.points.size()>1&&(!faceted_only||edge.reference.owner_id.empty()))
            segment_count+=edge.points.size()-1;
        topology_segments.reserve(segment_count);
        const auto rounded = [](const zima::kernel::Vec3& point) {
            constexpr double scale = 1.0e7;
            return std::array<double, 3>{
                std::round(point.x * scale) / scale,
                std::round(point.y * scale) / scale,
                std::round(point.z * scale) / scale};
        };
        // Identical rounded coordinates get one operation-local address.
        // Retain the exact established rounding and coordinate ordering; the
        // addresses only avoid copying/hashing six doubles per incident edge.
        std::vector<RoundedPoint> rounded_points;
        std::unordered_map<RoundedPoint,std::size_t,PointHash> point_addresses;
        if(has_adjacency_inputs) {
            rounded_points.reserve(impl_->mesh.vertices.size());
            point_addresses.reserve(impl_->mesh.vertices.size());
        }
        const auto point_address=[&](const zima::kernel::Vec3& point) {
            const auto coordinates=rounded(point);
            const auto [found,inserted]=point_addresses.emplace(coordinates,rounded_points.size());
            if(inserted)rounded_points.push_back(coordinates);
            return found->second;
        };
        std::vector<std::size_t> vertex_addresses;
        if(has_adjacency_inputs) {
            vertex_addresses.reserve(impl_->mesh.vertices.size());
            for(const auto& vertex:impl_->mesh.vertices)vertex_addresses.push_back(point_address(vertex));
        }
        adjacency_phase("coordinate classes");
        const auto ordered_segment=[&](std::size_t first,std::size_t second) {
            if(rounded_points[second]<rounded_points[first])std::swap(first,second);
            return std::pair{first,second};
        };
        if(has_adjacency_inputs)for (const auto& edge : std::span(impl_->mesh.edges).first(material_edge_count)) {
            if (edge.overlay || (faceted_only&&!edge.reference.owner_id.empty())) continue;
            for (std::size_t index = 0; index + 1 < edge.points.size(); ++index) {
                topology_segments.insert(
                    {edge.reference.owner_id, ordered_segment(point_address(edge.points[index]),
                        point_address(edge.points[index+1]))});
            }
        }
        // Verify the actual combinatorial inputs before reusing adjacency.
        adjacency_phase("topology segments");
        // Rounded coordinate classes are recomputed for every upload: a real
        // class merge/split, topology edit, triangle edit or face-key change
        // takes the full path. Coordinate values themselves are never reused.
        decltype(Impl::SilhouetteConnectivity::topology) topology_signature;
        for(const auto& entry:topology_segments) {
            auto addresses=entry.second;
            if(addresses.second<addresses.first)std::swap(addresses.first,addresses.second);
            auto owner=topology_signature.find(entry.first);
            if(owner==topology_signature.end())
                owner=topology_signature.emplace(std::string(entry.first),std::vector<std::pair<std::size_t,std::size_t>>{}).first;
            owner->second.push_back(addresses);
        }
        for(auto& [owner,segments]:topology_signature)std::ranges::sort(segments);
        std::vector<std::pair<std::size_t,std::string>> face_runs;
        std::string_view run_owner,run_semantic;
        bool have_run=false;
        for(std::size_t triangle=0;triangle<std::min(triangle_count,impl_->mesh.triangle_references.size());++triangle) {
            const auto& ref=std::as_const(impl_->mesh.triangle_references)[triangle];
            const std::string_view owner=ref.valid()?std::string_view(ref.owner_id):std::string_view{};
            if(!have_run||run_owner!=owner||run_semantic!=ref.semantic_key) {
                face_runs.emplace_back(1,std::string(owner)+"|"+ref.semantic_key);
                run_owner=owner;run_semantic=ref.semantic_key;have_run=true;
            } else ++face_runs.back().first;
        }
        const auto matches_connectivity=[&](const auto& candidate) {
            return candidate && candidate->faceted_only==faceted_only && candidate->vertex_addresses==vertex_addresses &&
                candidate->triangles==impl_->mesh.triangles && candidate->face_runs==face_runs &&
                candidate->topology==topology_signature;
        };
        adjacency_phase("topology and face signatures");
        // Retain one prior scene for Assembly/source-tab round trips. Validate
        // every combinatorial input just as for same-scene reuse; coordinates,
        // normals, candidate ordering and GPU data are still prepared afresh.
        if(!property("forceAdjacencyBuild").toBool() && !matches_connectivity(impl_->silhouette_connectivity) &&
                matches_connectivity(impl_->previous_silhouette_connectivity)) {
            impl_->silhouette_connectivity.swap(impl_->previous_silhouette_connectivity);
            setProperty("gpuAdjacencyCachedRestoreCount",property("gpuAdjacencyCachedRestoreCount").toULongLong()+1);
        }
        const bool current_connectivity_matches=matches_connectivity(impl_->silhouette_connectivity);
        const bool reuse_connectivity=current_connectivity_matches && !property("forceAdjacencyBuild").toBool();
        const auto matches_prefix=[&](const auto& candidate) {
            if(!candidate||candidate->faceted_only!=faceted_only||candidate->triangles.empty()||impl_->mesh.triangles.empty()||
                    candidate->triangles.size()==impl_->mesh.triangles.size()||candidate->triangles.size()%3||
                    impl_->mesh.triangle_references.size()<triangle_count)return false;
            const bool shrinking=impl_->mesh.triangles.size()<candidate->triangles.size();
            const auto& shorter_vertices=shrinking?vertex_addresses:candidate->vertex_addresses;
            const auto& longer_vertices=shrinking?candidate->vertex_addresses:vertex_addresses;
            const auto& shorter_triangles=shrinking?impl_->mesh.triangles:candidate->triangles;
            const auto& longer_triangles=shrinking?candidate->triangles:impl_->mesh.triangles;
            const auto& shorter_runs=shrinking?face_runs:candidate->face_runs;
            const auto& longer_runs=shrinking?candidate->face_runs:face_runs;
            if(shorter_vertices.size()>longer_vertices.size()||shorter_runs.size()>longer_runs.size()||
                    !std::equal(shorter_vertices.begin(),shorter_vertices.end(),longer_vertices.begin())||
                    !std::equal(shorter_triangles.begin(),shorter_triangles.end(),longer_triangles.begin()))return false;
            std::size_t covered=0;
            std::unordered_set<std::string_view> old_faces;
            for(std::size_t i=0;i<shorter_runs.size();++i) {
                const auto& [count,key]=shorter_runs[i];
                if(key!=longer_runs[i].second||count>longer_runs[i].first||
                        (i+1<shorter_runs.size()&&count!=longer_runs[i].first))return false;
                covered+=count;old_faces.insert(key);
            }
            if(covered!=shorter_triangles.size()/3)return false;
            const auto first_new_class=shorter_vertices.empty()?0:*std::ranges::max_element(shorter_vertices)+1;
            // Exact face identity separates adjacency. Repeated source faces
            // can also qualify when their suffix vertices share no rounded
            // coordinate class with the prefix. This excludes every possible
            // cross-boundary incident side, including non-manifold triples.
            std::size_t offset=0;
            for(const auto& [count,key]:longer_runs) {
                const auto end=offset+count;
                if(old_faces.contains(key))for(std::size_t triangle=std::max(offset,covered);triangle<end;++triangle) {
                    const std::array indices{longer_triangles[3*triangle],longer_triangles[3*triangle+1],longer_triangles[3*triangle+2]};
                    if(std::ranges::any_of(indices,[&](auto index){return index>=longer_vertices.size();}))continue;
                    if(std::ranges::any_of(indices,[&](auto index){return longer_vertices[index]<first_new_class;}))return false;
                }
                offset=end;
            }
            return offset==longer_triangles.size()/3;
        };
        const Impl::SilhouetteConnectivity* prefix{};
        if(!reuse_connectivity&&!property("forceAdjacencyBuild").toBool()) {
            if(matches_prefix(impl_->silhouette_connectivity))prefix=&*impl_->silhouette_connectivity;
            else if(matches_prefix(impl_->previous_silhouette_connectivity))prefix=&*impl_->previous_silhouette_connectivity;
            else if(retained_scene_&&matches_prefix(retained_scene_->silhouette_connectivity))prefix=&*retained_scene_->silhouette_connectivity;
        }
        if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND")&&impl_->silhouette_connectivity) {
            const auto& previous=*impl_->silhouette_connectivity;
            std::fprintf(stderr,"Viewer adjacency reuse=%d forced=%d vertices=%d triangles=%d faces=%d topology=%d\n",
                int(reuse_connectivity),int(property("forceAdjacencyBuild").toBool()),
                int(previous.vertex_addresses==vertex_addresses),int(previous.triangles==impl_->mesh.triangles),
                int(previous.face_runs==face_runs),int(previous.topology==topology_signature));
        }
        adjacency_phase("reuse validation");
        impl_->silhouette_candidates.clear();
        impl_->silhouette_view_direction.reset();
        impl_->silhouette_vertex_count=0;
        const auto append_candidates=[&](const Impl::SilhouetteConnectivity& connectivity) {
            std::vector<const Impl::SilhouetteSource*> ordered;
            ordered.reserve(connectivity.sources.size());
            for(const auto& source:connectivity.sources)ordered.push_back(&source);
            const auto less=[&](const auto* first,const auto* second) {
                const auto a=ordered_segment(first->first_address,first->second_address);
                const auto b=ordered_segment(second->first_address,second->second_address);
                return std::tie(connectivity.face_keys[first->face_key],rounded_points[a.first],rounded_points[a.second])<
                    std::tie(connectivity.face_keys[second->face_key],rounded_points[b.first],rounded_points[b.second]);
            };
            if(!std::ranges::is_sorted(ordered,less))std::ranges::sort(ordered,less);
            adjacency_phase("candidate ordering");
            const auto triangle_points=[&](std::size_t triangle) {
                std::array<QVector3D,3> points;
                for(std::size_t corner=0;corner<3;++corner) {
                    const auto& point=impl_->mesh.vertices[impl_->mesh.triangles[triangle*3+corner]];
                    points[corner]=QVector3D(static_cast<float>(point.x),static_cast<float>(point.y),static_cast<float>(point.z));
                }
                return points;
            };
            const auto triangle_normal=[](const auto& points) {
                auto normal=QVector3D::crossProduct(points[1]-points[0],points[2]-points[0]);
                if(normal.lengthSquared()>1.0e-12F)normal.normalize();
                return normal;
            };
            for(const auto* source:ordered) {
                const std::string_view key=connectivity.face_keys[source->face_key];
                const auto separator=key.find('|');
                const auto owner=separator==std::string_view::npos?key:key.substr(0,separator);
                if(topology_segments.contains({owner,ordered_segment(source->first_address,source->second_address)}))continue;
                const auto first=triangle_points(source->first_triangle);
                const auto second=triangle_points(source->second_triangle);
                impl_->silhouette_candidates.push_back({first[source->first_side],first[(source->first_side+1)%3],
                    triangle_normal(first),triangle_normal(second),
                    std::as_const(impl_->mesh.triangle_references)[source->first_triangle].valid(),source->first_triangle});
            }
        };
        if(reuse_connectivity) {
            append_candidates(*impl_->silhouette_connectivity);
            adjacency_phase("candidate coordinates and normals");
            setProperty("gpuAdjacencyReuseCount",property("gpuAdjacencyReuseCount").toULongLong()+1);
        } else {
        struct SharedRecords {
            unsigned count{};
            std::size_t first_triangle{},second_triangle{},first_side{};
        };
        // Intern each exact face key once for this upload. Set nodes keep
        // their strings stable until the adjacency map has been destroyed.
        std::set<std::string> face_keys;
        if(prefix)face_keys.insert(prefix->face_keys.begin(),prefix->face_keys.end());
        // Set-node addresses identify exact interned strings within this one
        // upload. Hashing that address avoids hashing a long face identity for
        // every incident triangle side. Only the original text determines
        // publication order; no pointer escapes into retained connectivity.
        using FaceSegment=std::pair<const std::string*,std::pair<std::size_t,std::size_t>>;
        struct FaceSegmentHash {
            std::size_t operator()(const FaceSegment& key) const {
                auto hash=std::hash<const std::string*>{}(key.first);
                for(const auto value:{key.second.first,key.second.second})
                    hash^=std::hash<std::size_t>{}(value)+0x9e3779b9+(hash<<6)+(hash>>2);
                return hash;
            }
        };
        std::unordered_map<FaceSegment,SharedRecords,FaceSegmentHash> shared;
        const auto first_triangle=prefix?std::min(prefix->triangles.size()/3,triangle_count):0;
        if(prefix&&qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
            "Viewer adjacency prefix reused triangles=%zu rebuilt=%zu\n",first_triangle,triangle_count-first_triangle);
        const auto eligible_count=faceted_only?std::count_if(
            impl_->mesh.triangle_references.cbegin()+std::min(first_triangle,impl_->mesh.triangle_references.size()),
            impl_->mesh.triangle_references.cbegin()+std::min(triangle_count,impl_->mesh.triangle_references.size()),
            [](const auto& reference){return !reference.valid();}):triangle_count-first_triangle;
        shared.reserve(eligible_count);
        std::string_view previous_owner,previous_semantic;
        const std::string* face_key{};
        bool have_previous_face=false;
        for (std::size_t triangle = first_triangle; triangle < triangle_count; ++triangle) {
            if (triangle >= impl_->mesh.triangle_references.size()) continue;
            const auto& face_reference = std::as_const(impl_->mesh.triangle_references)[triangle];
            if(faceted_only&&face_reference.valid())continue;
            const std::array<std::uint32_t, 3> indices{
                impl_->mesh.triangles[triangle * 3],
                impl_->mesh.triangles[triangle * 3 + 1],
                impl_->mesh.triangles[triangle * 3 + 2]};
            if (indices[0] >= impl_->mesh.vertices.size() ||
                indices[1] >= impl_->mesh.vertices.size() ||
                indices[2] >= impl_->mesh.vertices.size()) continue;
            const std::string_view owner=face_reference.valid()
                ? std::string_view(face_reference.owner_id) : std::string_view{};
            if(!have_previous_face||previous_owner!=owner||previous_semantic!=face_reference.semantic_key) {
                face_key=&*face_keys.insert(std::string(owner)+"|"+face_reference.semantic_key).first;
                previous_owner=owner;previous_semantic=face_reference.semantic_key;have_previous_face=true;
            }
            for (std::size_t side = 0; side < 3; ++side) {
                const auto segment=ordered_segment(vertex_addresses[indices[side]],
                    vertex_addresses[indices[(side+1)%3]]);
                auto& records = shared[{face_key, segment}];
                // Only an exact pair can become a silhouette candidate.
                // Retain its original order; three means permanently ineligible.
                if (records.count == 0) {
                    records.first_triangle=triangle;records.first_side=side;
                } else if (records.count == 1) {
                    records.second_triangle=triangle;
                }
                if (records.count < 3) ++records.count;
            }
        }
        // Preserve the original ordered-map publication order exactly. Hash
        // lookup avoids a tree search and allocation per incident triangle;
        // sorting is needed only once for the eligible candidate records.
        // The set already defines the exact lexicographic face order. Carry
        // its rank into sorting instead of comparing long source identities
        // at every comparison. The same rank indexes retained face_keys.
        std::unordered_map<const std::string*,std::size_t> face_ranks;
        face_ranks.reserve(face_keys.size());
        for(const auto& key:face_keys)face_ranks.emplace(&key,face_ranks.size());
        struct OrderedRecord {
            std::size_t face_rank;
            const decltype(shared)::value_type* entry;
        };
        std::vector<OrderedRecord> ordered;
        ordered.reserve(shared.size());
        for(const auto& entry:shared) {
            const auto& [key,records]=entry;
            if(records.count!=2)continue;
            ordered.push_back({face_ranks.at(key.first),&entry});
        }
        std::ranges::sort(ordered,[&](const auto& first,const auto& second){
            const auto& a=first.entry->first;const auto& b=second.entry->first;
            if(first.face_rank!=second.face_rank)return first.face_rank<second.face_rank;
            return std::tie(rounded_points[a.second.first],rounded_points[a.second.second])<
                std::tie(rounded_points[b.second.first],rounded_points[b.second.second]);
        });
        Impl::SilhouetteConnectivity connectivity;
        connectivity.faceted_only=faceted_only;
        connectivity.vertex_addresses=std::move(vertex_addresses);
        connectivity.triangles=impl_->mesh.triangles;
        connectivity.face_runs=std::move(face_runs);
        connectivity.topology=std::move(topology_signature);
        connectivity.face_keys.assign(face_keys.begin(),face_keys.end());
        connectivity.sources.reserve(ordered.size()+(prefix?prefix->sources.size():0));
        if(prefix) {
            std::vector<std::size_t> ranks; ranks.reserve(prefix->face_keys.size());
            for(const auto& key:prefix->face_keys)
                ranks.push_back(std::ranges::lower_bound(connectivity.face_keys,key)-connectivity.face_keys.begin());
            for(auto source:prefix->sources) {
                if(source.first_triangle>=first_triangle||source.second_triangle>=first_triangle)continue;
                source.face_key=ranks[source.face_key];connectivity.sources.push_back(source);
            }
            setProperty("gpuAdjacencyPrefixReuseCount",property("gpuAdjacencyPrefixReuseCount").toULongLong()+1);
        }
        for(const auto& item:ordered) {
            const auto* entry=item.entry;
            const auto& records=entry->second;
            connectivity.sources.push_back({records.first_triangle,records.second_triangle,records.first_side,
                entry->first.second.first,entry->first.second.second,
                item.face_rank});
        }
        append_candidates(connectivity);
        adjacency_phase("candidate coordinates and normals");
        if(!current_connectivity_matches)
            impl_->previous_silhouette_connectivity=std::move(impl_->silhouette_connectivity);
        impl_->silhouette_connectivity=std::move(connectivity);
        setProperty("gpuAdjacencyBuildCount",property("gpuAdjacencyBuildCount").toULongLong()+1);
        }
        adjacency_phase("connectivity publication");
    }
    impl_->faceted_silhouette_indices.clear();
    for(std::size_t i=0;i<impl_->silhouette_candidates.size();++i)
        if(!impl_->silhouette_candidates[i].smooth_face)impl_->faceted_silhouette_indices.push_back(i);
    // Navigation may refresh screen-sized reference helpers without changing
    // any surface. Retain the completed outline only when all of its actual
    // point/normal/faceted-fallback inputs are exactly unchanged.
    if(previous_smooth==impl_->smooth_silhouette_triangles&&
       previous_candidates==impl_->silhouette_candidates) {
        impl_->silhouette_view_direction=previous_direction;
        impl_->silhouette_vertex_count=previous_vertex_count;
    }
    upload_phase("adjacency");
    // Hashing the complete upload is a correctness oracle, not profiling.
    // Keep it explicit so measuring a publication does not add a full SHA-256
    // pass over the scene to the user-visible operation being measured.
    if(qEnvironmentVariableIsSet("ZIMA_CPP_VERIFY_GPU_UPLOAD")) {
        QCryptographicHash hash(QCryptographicHash::Sha256);
        hash.addData(QByteArrayView(reinterpret_cast<const char*>(vertex_data.data()),vertex_data.size()*sizeof(float)));
        hash.addData(QByteArrayView(reinterpret_cast<const char*>(line_data.data()),line_data.size()*sizeof(float)));
        for(const auto& edge:impl_->silhouette_candidates) {
            // Hash all actual rendering inputs. Smooth candidate records are
            // unused by paintGL; their normals are in vertex_data above.
            if(edge.smooth_face)continue;
            for(const auto& value:{edge.first,edge.second,edge.normal_a,edge.normal_b}) {
                const std::array<float,3> coordinates{value.x(),value.y(),value.z()};
                hash.addData(QByteArrayView(reinterpret_cast<const char*>(coordinates.data()),sizeof(coordinates)));
            }
            const std::uint8_t smooth=edge.smooth_face;
            hash.addData(QByteArrayView(reinterpret_cast<const char*>(&smooth),sizeof(smooth)));
            hash.addData(QByteArrayView(reinterpret_cast<const char*>(&edge.source_triangle),sizeof(edge.source_triangle)));
        }
        setProperty("gpuMeshUploadDigest",hash.result().toHex());
        upload_phase("verification digest");
    }
    impl_->gpu_dirty = false;
}

void MeshView::paintGL() {
    const bool profile_paint=qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_VIEW_PAINT");
    QElapsedTimer paint_timer;paint_timer.start();
    const auto paint_phase=[&](const char* name){if(profile_paint)std::fprintf(stderr,"View paint %s: %.3f ms\n",name,paint_timer.nsecsElapsed()/1e6);paint_timer.restart();};
    const auto paint_output_frame=[&](QPainter& painter) {
        const auto frame=camera_output_rect();if(!frame)return;
        painter.save();const QColor shade(0,0,0,100);
        painter.fillRect(QRectF(0,0,width(),frame->top()),shade);
        painter.fillRect(QRectF(0,frame->bottom(),width(),height()-frame->bottom()),shade);
        painter.fillRect(QRectF(0,frame->top(),frame->left(),frame->height()),shade);
        painter.fillRect(QRectF(frame->right(),frame->top(),width()-frame->right(),frame->height()),shade);
        painter.setPen(QPen(interaction::selected,1));painter.setBrush(Qt::NoBrush);painter.drawRect(*frame);painter.restore();
    };
    if(!impl_->active_sketch_owner_id.empty())
        static_cast<void>(sketch_hv_swapped(impl_->active_sketch_owner_id,impl_->editing_curve_path));
    impl_->relation_marks->labels.clear();
    impl_->relation_marks->setGeometry(rect());impl_->relation_marks->raise();impl_->relation_marks->update();
    update_annotation_presentation();
    // Reuse storage for long occurrence paths within this paint only. The
    // filter still evaluates the current selection and exact datum each time.
    EdgeKey origin_key;
    const auto origin_reference_visible=[&](const auto& reference) {
        const auto& key=reference.semantic_key;
        if(key!="origin"&&!key.starts_with("origin:"))return true;
        if(!impl_->component_origin_handle&&!impl_->origin_visibility_filter)return true;
        origin_key.owner_id=reference.owner_id;
        origin_key.semantic_key=key;
        origin_key.instance_path=reference.instance_path;
        return impl_->origin_visible(origin_key);
    };
    // Coincident local planes are common while entering Curve/Sweep Points.
    // Paint inspected frames last so a later ordinary frame cannot erase
    // their cyan outline while leaving only the label visibly highlighted.
    std::vector<const zima::kernel::ViewerEdge*> plane_edges;
    const bool local_only=!impl_->component_origin_handle && impl_->origin_visibility_filter &&
        impl_->all_occurrence_origins_hidden && impl_->all_occurrence_origins_hidden();
    for(const auto index:local_only?impl_->subsets.local_planes:impl_->presentation_plane_edges) {
        const auto& edge=impl_->mesh.edges[index];
        if(origin_reference_visible(edge.reference))plane_edges.push_back(&edge);
    }
    for(const auto& edge:impl_->transient_context_mesh.edges)
        if(edge.reference.semantic_key=="border" ||
           edge.reference.semantic_key=="plane:end" ||
           edge.reference.semantic_key.starts_with("origin:plane:"))
            plane_edges.push_back(&edge);
    for(const auto& edge:impl_->document_origin_context.edges)
        if(edge.reference.semantic_key.starts_with("origin:plane:")&&origin_reference_visible(edge.reference))
            plane_edges.push_back(&edge);
    auto highlighted_plane = impl_->confirmed_candidate;
    if (!highlighted_plane && !impl_->candidates.empty() &&
        impl_->active_candidate < impl_->candidates.size())
        highlighted_plane = impl_->candidates[impl_->active_candidate];
    std::stable_partition(plane_edges.begin(), plane_edges.end(),
        [&](const auto* edge) {
            const auto& ref = edge->reference;
            const bool selected = highlighted_plane &&
                highlighted_plane->instance_path == ref.instance_path &&
                ((!edge->display_owner_id.empty() &&
                  highlighted_plane->kind == CandidateKind::Container &&
                  highlighted_plane->semantic_key.empty() &&
                  highlighted_plane->owner_id == edge->display_owner_id) ||
                 (highlighted_plane->owner_id == ref.owner_id &&
                  ((highlighted_plane->kind == CandidateKind::Container &&
                    highlighted_plane->semantic_key == "origin") ||
                   (highlighted_plane->kind == CandidateKind::Plane &&
                    highlighted_plane->semantic_key == ref.semantic_key))));
            return !selected &&
                !(ref.semantic_key=="border"&&impl_->feature_preview_owner_ids.contains(ref.owner_id)) &&
                !impl_->constraint_reference_edges.contains(edge_key(ref));
        });
    paint_phase("annotation and plane preparation");
    glClear(GL_DEPTH_BUFFER_BIT);
    // QPainter overlays and the individual display-mode passes modify GL
    // state.  Re-establish the Python viewer's common baseline every frame.
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_SCISSOR_TEST);
    const auto theme = view_theme(palette());
    constexpr int background_bands = 64;
    const qreal pixel_ratio = devicePixelRatioF();
    const int framebuffer_width = std::max(
        1, static_cast<int>(std::lround(width() * pixel_ratio)));
    const int framebuffer_height = std::max(
        1, static_cast<int>(std::lround(height() * pixel_ratio)));
    for (int band = 0; band < background_bands; ++band) {
        const float factor = (static_cast<float>(band) + 0.5F) /
            static_cast<float>(background_bands);
        const auto channel = [factor](int bottom, int top) {
            return (bottom + (top - bottom) * factor) / 255.0F;
        };
        const int first_y = framebuffer_height * band / background_bands;
        const int last_y = framebuffer_height * (band + 1) / background_bands;
        glScissor(0, first_y, framebuffer_width, std::max(1, last_y - first_y));
        glClearColor(channel(theme.bottom.red(), theme.top.red()), channel(theme.bottom.green(), theme.top.green()), channel(theme.bottom.blue(), theme.top.blue()), 1.0F);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    glDisable(GL_SCISSOR_TEST);
    impl_->vertex_array.bind();
    if(qEnvironmentVariableIsSet("ZIMA_CPP_VERIFY_GPU_UPLOAD")&&property("forceMeshUpload").toBool()) {
        setProperty("forceMeshUpload",false);impl_->gpu_dirty=true;
    }
    if (impl_->gpu_dirty) upload_mesh();
    const auto overlay_projection = [this] {
        const QMatrix4x4 mvp = impl_->projection(width(), height()) * impl_->view();
        return [this,mvp](const zima::kernel::Vec3& point) {
            QVector4D clip = mvp * QVector4D(point.x, point.y, point.z, 1.0F);
            if (std::abs(clip.w()) > 1.0e-9F) clip /= clip.w();
            return QPointF((clip.x() + 1.0F) * width() / 2.0F,
                           (1.0F - clip.y()) * height() / 2.0F);
        };
    };
    // Passive origins are shared by the shader fallback and editing previews.
    // They never enable reference entry or picking in a moving scene.
    const auto paint_passive_origins = [&](QPainter& painter, const auto& project, double axis_width) {
        const double reference_scale = impl_->view_scale /
            std::max(impl_->reference_view_scale, 1.0e-6F);
        const auto draw_reference_segment = [&](const QPointF& first,
                const QPointF& second, const QColor& color, double width) {
            const QLineF line(first, second);
            if (line.length() <= 1.0e-6) return;
            const QPointF normal{-line.dy() / line.length() * width * 0.5,
                                 line.dx() / line.length() * width * 0.5};
            painter.save();
            painter.setPen(Qt::NoPen);
            painter.setBrush(color);
            painter.drawPolygon(QPolygonF{first + normal, second + normal,
                                          second - normal, first - normal});
            painter.restore();
        };
        if (impl_->show_origins) {
            painter.setPen(QPen(interaction::axis, 1.5));
            for (const auto* plane_edge : plane_edges) {
                const auto& edge = *plane_edge;
                const bool origin = edge.reference.semantic_key.starts_with(
                    "origin:plane:");
                if (!origin) continue;
                // Origin planes are painted as a screen-space QPainter overlay
                // (not the depth-tested GL edge pass), so they must consult the
                // same constraint-reference highlight state as
                // edge_is_highlighted()/edge_display_color() above; otherwise
                // clicking a reference row in a placement dialog never shows a
                // visible highlight for an Origin-plane reference.
                const bool referenced =
                    impl_->constraint_reference_owner_ids.contains(edge.reference.owner_id) ||
                    impl_->constraint_reference_edges.contains(edge_key(edge.reference));
                const QColor plane_color = referenced
                    ? interaction::selected : interaction::axis;
                zima::kernel::Vec3 center;
                const std::size_t corner_count = edge.points.size() > 1
                    ? edge.points.size() - 1 : edge.points.size();
                for (std::size_t index = 0; index < corner_count; ++index) {
                    const auto& point = edge.points[index];
                    center.x += point.x; center.y += point.y; center.z += point.z;
                }
                if (corner_count != 0) {
                    center.x /= corner_count; center.y /= corner_count;
                    center.z /= corner_count;
                }
                const double plane_scale = is_screen_constant_plane(
                    edge.reference.semantic_key) ? reference_scale : 1.0;
                const auto plane_point = [&](const auto& point) {
                    return zima::kernel::Vec3{
                        center.x + (point.x - center.x) * plane_scale,
                        center.y + (point.y - center.y) * plane_scale,
                        center.z + (point.z - center.z) * plane_scale};
                };
                for (std::size_t index = 1; index < edge.points.size(); ++index) {
                    draw_reference_segment(project(plane_point(edge.points[index - 1])),
                        project(plane_point(edge.points[index])), plane_color, 1.5);
                }
                if (!edge.points.empty()) {
                    painter.setPen(QPen(plane_color, 1.5));
                    painter.drawText(project(plane_point(edge.points.front())) + QPointF(6.0, -5.0),
                        QString::fromStdString(edge.reference.semantic_key.substr(
                            std::string("origin:plane:").size())).toUpper());
                }
            }
        }
        if (impl_->show_origins) {
            for (const auto& axis : impl_->mesh.axes) {
                if (!origin_reference_visible(axis.reference)) continue;
                if (!axis.reference.semantic_key.starts_with("origin:axis:")) continue;
                const QColor color = axis.reference.semantic_key == "origin:axis:x"
                    ? QColor(232, 76, 61)
                    : axis.reference.semantic_key == "origin:axis:y"
                        ? QColor(46, 204, 112) : QColor(51, 153, 219);
                painter.setPen(QPen(color, 1.5));
                const QPointF start = project(axis.point);
                const QPointF end = project({
                    axis.point.x + axis.direction.x * axis.display_length * reference_scale,
                    axis.point.y + axis.direction.y * axis.display_length * reference_scale,
                    axis.point.z + axis.direction.z * axis.display_length * reference_scale});
                draw_reference_segment(start, end, color, axis_width);
                const QLineF line(start, end);
                if (line.length() > 1.0) {
                    const QPointF unit = (line.p2() - line.p1()) / line.length();
                    const QPointF normal{-unit.y(), unit.x()};
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(color);
                    painter.drawPolygon(QPolygonF{end, end - unit * 20.0 + normal * 3.526,
                                                  end - unit * 20.0 - normal * 3.526});
                }
                painter.setPen(QPen(color, 1.5));
                painter.drawText(end + QPointF(5.0, -4.0),
                    axis.label.empty() ? QString::fromStdString(
                        axis.reference.semantic_key.substr(
                            std::string("origin:axis:").size())).toUpper()
                    : QString::fromStdString(axis.label).toUpper());
            }
        }
        if (impl_->show_origins) {
                painter.setPen(QPen(QColor(0, 0, 0), 1.0));
                painter.setBrush(QColor(0, 0, 0));
            for (const auto index : impl_->presentation_origin_points) {
                const auto& point = impl_->mesh.points[index];
                if (!origin_reference_visible(point.reference)) continue;
                if (point.reference.semantic_key != "origin:point") continue;
                const QPointF center = project(point.position);
                const auto color=impl_->origin_point_color(point);
                draw_circular_marker(painter, center, color);
                painter.setPen(QPen(color,1.0));
                if (!point.label.empty()) {
                    painter.drawText(center + QPointF(8.0, -6.0),
                                     QString::fromStdString(point.label));
                }
            }
        }
    };
    if (!impl_->program.isLinked()) {
        impl_->vertex_array.release();
        // Reference geometry is viewer-owned 2D overlay data and must remain
        // usable even when the solid-body OpenGL shader is unavailable.  In
        // particular, a newly created empty Part has no body at all, but its
        // persisted Origin must still be visible.
        const auto project = overlay_projection();
        QOpenGLPaintDevice overlay_device(QSize(framebuffer_width,framebuffer_height));
        overlay_device.setDevicePixelRatio(pixel_ratio);
        QPainter painter(&overlay_device);
        std::vector<DimensionTextLabel> dimension_texts;
        painter.setRenderHint(QPainter::Antialiasing);
        if(impl_->show_dimension_frame) {
            painter.setPen(QPen(QColor("#808080"),1,Qt::DashLine));
            const auto key=impl_->confirmed_candidate?kernel::ObjectEnvelopeKey{impl_->confirmed_candidate->owner_id,impl_->confirmed_candidate->instance_path}:kernel::ObjectEnvelopeKey{};
            const auto corners=(impl_->object_bounds.contains(key)&&impl_->object_bounds.at(key).valid?impl_->object_bounds.at(key):impl_->dimension_bounds).corners();
            for(unsigned i=0;i<8;++i)for(unsigned bit:{1U,2U,4U})if(!(i&bit))painter.drawLine(project(corners[i]),project(corners[i|bit]));
        }
        paint_transient_screen_icons(painter);
        paint_normal_text(painter,impl_->mesh.edges,impl_->presentation_text_edges,impl_->transient_edges,project,impl_->show_sketches,impl_->show_symbols);
        for(const auto* images:{&impl_->mesh.images,&impl_->transient_context_mesh.images})
        for(const auto& image:*images) {
            if(!image.surface_vertices.empty())continue;
            QPolygonF target;for(const auto& p:image.corners)target<<project(p);
            painter.save();painter.setOpacity(image.opacity);
            paint_embedded_image(painter,image.data_base64,image.format,target);
            painter.restore();
            const auto matches=[&](const auto& c){return c && c->kind==CandidateKind::TemplateImage && c->owner_id==image.reference.owner_id && c->semantic_key==image.reference.semantic_key;};
            if(matches(impl_->confirmed_candidate)||matches(hovered_candidate())) {
                painter.setPen(QPen(matches(impl_->confirmed_candidate)?interaction::selected:interaction::hover,2));painter.setBrush(Qt::NoBrush);painter.drawPolygon(target);
            }
        }
        paint_passive_origins(painter, project, 1.5);
        std::map<std::pair<int,int>,int> render_label_rows;
        for(const auto* markers:{&impl_->mesh.constraint_markers,&impl_->transient_context_mesh.constraint_markers})
        if (!markers->empty()) {
            auto marker_font = painter.font();
            marker_font.setBold(true);
            painter.setFont(marker_font);
            painter.setPen(QPen(QColor("#7CFF6B"), 2.0));
            std::map<std::pair<int, int>, int> occupied_slots;
            for (std::size_t marker_index = 0;
                 marker_index < markers->size(); ++marker_index) {
                const auto& marker = (*markers)[marker_index];
                const bool transient_render=markers==&impl_->transient_context_mesh.constraint_markers&&marker.reference.semantic_key=="render:label";
                painter.setPen(QPen(transient_render?interaction::selected:(marker.reference.semantic_key=="fem:label"||marker.reference.semantic_key=="render:label")?QColor(245,205,80):QColor("#7CFF6B"),2.0));
                const QPointF anchor = project(marker.position);
                const auto key = std::pair{
                    static_cast<int>(std::lround(anchor.x())),
                    static_cast<int>(std::lround(anchor.y()))};
                const auto offset=marker.reference.semantic_key=="render:label"
                    ? QPointF(7.,-7.-render_label_rows[key]++*painter.fontMetrics().lineSpacing())
                    : QPointF(7.+occupied_slots[key]++*16.,-7.);
                painter.drawText(anchor + offset,
                    QString::fromStdString(sketch_hv_label(marker.label,marker.reference.owner_id,marker.reference.instance_path)));
            }
        }
        paint_output_frame(painter);
        return;
    }
    impl_->program.bind();
    const QMatrix4x4 view = impl_->view();
    impl_->program.setUniformValue("mvp",
        impl_->projection(width(), height()) * view);
    impl_->program.setUniformValue("normalMatrix", view.normalMatrix());
    const bool zebra=property("zebraStripes").toBool();
    // Clip the existing material, depth and wire passes in the same world frame.
    // No change to the mesh, picking index or retained document scenes.
    const auto quick_plane=property("quickClipPlane");
    if(quick_plane.isValid()) {
        impl_->program.setUniformValue("quickClipPlane",quick_plane.value<QVector4D>());
        glEnable(GL_CLIP_DISTANCE0);
    }
    impl_->program.setUniformValue("zebra",zebra?(impl_->projection_mode==ProjectionMode::Perspective?2:1):0);
    if(zebra)impl_->program.setUniformValue("zebraView",view);
    upload_rigid_motion();
    impl_->program.setUniformValue("motionMatrices",1);
    const auto bind_attributes = [&](QOpenGLBuffer& buffer,std::size_t first_vertex=0) {
        impl_->program.setUniformValue("motionEnabled",0);
        impl_->program.disableAttributeArray(4);impl_->program.setAttributeValue(4,0.F);
        if(impl_->rigid_motion&&(&buffer==&impl_->vertices||&buffer==&impl_->lines)) {
            auto& indices=&buffer==&impl_->vertices?impl_->rigid_motion->triangle_slots:impl_->rigid_motion->line_slots;
            indices.bind();impl_->program.enableAttributeArray(4);
            impl_->program.setAttributeBuffer(4,GL_FLOAT,int(first_vertex*sizeof(float)),1,sizeof(float));
            impl_->program.setUniformValue("motionEnabled",1);
        }
        impl_->program.setUniformValue("deformationOffset",0.F);
        impl_->program.disableAttributeArray(3);
        impl_->program.setAttributeValue(3,QVector3D{});
        buffer.bind();
        impl_->program.enableAttributeArray(0);
        impl_->program.setAttributeBuffer(0, GL_FLOAT, static_cast<int>(first_vertex*6*sizeof(float)), 3, 6 * sizeof(float));
        impl_->program.enableAttributeArray(1);
        impl_->program.setAttributeBuffer(
            1, GL_FLOAT, static_cast<int>((first_vertex*6+3)*sizeof(float)), 3, 6 * sizeof(float));
    };

    const auto result_range=result_mesh_range();
    const auto prepare_result_wire = [&] {
        if(!impl_->result_wire_dirty)return;
        std::vector<std::uint32_t> wire;wire.reserve(result_range.triangle_count*6);
        for(std::uint32_t t=0;t<result_range.triangle_count*3;t+=3)
            wire.insert(wire.end(),{t,t+1,t+1,t+2,t+2,t});
        impl_->result_wire.bind();impl_->result_wire.allocate(wire.data(),static_cast<int>(wire.size()*sizeof(std::uint32_t)));
        impl_->result_wire.release();impl_->result_wire_dirty=false;
    };
    const auto bind_result_vectors = [&] {
        if(!impl_->result_displacements.empty()) {
            prepare_result_wire();
            impl_->result_vectors.bind();
            if(impl_->result_dirty) {
                std::vector<float> vectors;vectors.reserve(result_range.triangle_count*9);
                for(std::size_t i=result_range.first_triangle*3;i<(result_range.first_triangle+result_range.triangle_count)*3;++i) {
                    const auto node=impl_->mesh.triangles[i];
                    const auto u=impl_->result_displacements.at(node-result_range.first_vertex);
                    vectors.insert(vectors.end(),{float(u.x),float(u.y),float(u.z)});
                }
                impl_->result_vectors.allocate(vectors.data(),static_cast<int>(vectors.size()*sizeof(float)));
                impl_->result_dirty=false;
                setProperty("resultVectorUploadCount",property("resultVectorUploadCount").toULongLong()+1);
            }
            impl_->program.enableAttributeArray(3);impl_->program.setAttributeBuffer(3,GL_FLOAT,0,3,3*sizeof(float));
            impl_->program.setUniformValue("deformationOffset",float(impl_->result_factor-1));
        }
    };
    const auto draw_triangles = [&](bool depth_only=false) {
        impl_->program.setUniformValue("unlit", 0);
        bind_attributes(impl_->vertices);
        const bool result_drawn=depth_only?!impl_->result_displacements.empty():!impl_->scalar_values.empty();
        if(result_drawn) {
            impl_->program.setUniformValue("textureEnabled",0);
            bind_attributes(impl_->vertices,result_range.first_triangle*3);bind_result_vectors();
            if(!depth_only) {
            impl_->scalar_colors.bind();
            if(impl_->scalar_colors_dirty) {
                std::vector<float> colors;colors.reserve(impl_->scalar_values.size()*9);
                const double span=impl_->scalar_maximum-impl_->scalar_minimum;
                for(const auto value:impl_->scalar_values) {
                    const auto color=scalar_field_color(span>0?(value-impl_->scalar_minimum)/span:0);
                    for(unsigned i=0;i<3;++i)colors.insert(colors.end(),{float(color.redF()),float(color.greenF()),float(color.blueF())});
                }
                impl_->scalar_colors.allocate(colors.data(),static_cast<int>(colors.size()*sizeof(float)));
                impl_->scalar_colors_dirty=false;
                setProperty("scalarFieldUploadCount",property("scalarFieldUploadCount").toULongLong()+1);
            }
            impl_->program.enableAttributeArray(2);impl_->program.setAttributeBuffer(2,GL_FLOAT,0,3,3*sizeof(float));
            impl_->program.setUniformValue("scalarField",1);
            }
            glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(1.0F,1.0F);
            glDrawArrays(GL_TRIANGLES,0,static_cast<GLsizei>(result_range.triangle_count*3));
            glDisable(GL_POLYGON_OFFSET_FILL);
            impl_->program.setUniformValue("scalarField",0);impl_->program.disableAttributeArray(2);
            if(!depth_only&&!impl_->result_displacements.empty()&&impl_->display_mode==DisplayMode::ShadedWithEdges) {
                impl_->program.setUniformValue("unlit",1);
                impl_->program.setUniformValue("color",QVector4D(.2F,.23F,.28F,1.F));
                impl_->result_wire.bind();
                glDrawElements(GL_LINES,static_cast<GLsizei>(result_range.triangle_count*6),GL_UNSIGNED_INT,nullptr);
                impl_->result_wire.release();
            }
            if(!depth_only&&!impl_->result_displacements.empty()&&impl_->result_original) {
                // Neutral, non-pickable comparison skin. Depth testing retains
                // foreground result surfaces; alpha never writes result depth.
                impl_->program.setUniformValue("unlit",1);
                impl_->program.setUniformValue("deformationOffset",-1.F);
                impl_->program.setUniformValue("color",QVector4D(.7F,.76F,.82F,.18F));
                glEnable(GL_BLEND);glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);glDepthMask(GL_FALSE);
                glDrawArrays(GL_TRIANGLES,0,static_cast<GLsizei>(result_range.triangle_count*3));
                glDepthMask(GL_TRUE);glDisable(GL_BLEND);
            }
            impl_->program.setUniformValue("deformationOffset",0.F);impl_->program.disableAttributeArray(3);
            impl_->scalar_colors.release();
            if(result_range.triangle_count==impl_->mesh.triangles.size()/3)return;
            impl_->program.setUniformValue("unlit",0);
            bind_attributes(impl_->vertices);
        }
        // Keep body edges in front of their supporting surface.  Without the
        // same polygon offset used by the Python viewer, coplanar fragments
        // z-fight and the three edge display modes look nearly identical or
        // lose arbitrary edge sections depending on the driver.
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(1.0F, 1.0F);
        const auto color_vector = [](const QColor& color) {
            return QVector4D(static_cast<float>(color.redF()),
                static_cast<float>(color.greenF()),
                static_cast<float>(color.blueF()),
                static_cast<float>(color.alphaF()));
        };
        const bool changed_surface_batches=impl_->surface_batches_dirty;
        if(changed_surface_batches)
            setProperty("surfaceBatchBuildCount",property("surfaceBatchBuildCount").toULongLong()+1);
        impl_->prepare_surface_batches();
        if(changed_surface_batches&&!impl_->surface_images.empty()) {
            std::set<std::string> used;
            for(const auto& batch:impl_->surface_batches)if(batch.style.texture)used.insert(batch.style.texture->image->digest);
            std::erase_if(impl_->surface_images,[&](const auto& entry){return !used.contains(entry.first);});
        }
        const auto set_material = [&](const auto& batch) {
            const auto& style = batch.style;
            const auto& color = batch.color;
            const bool technological_thread = batch.technological_thread;
            // The solid is pushed slightly back for edge readability. A
            // coincident technological sheet needs the unshifted depth so
            // its grey face remains visible on an outside cylinder, while
            // genuinely nearer solid geometry still occludes it.
            // Prefer opaque material where transparent stock lies on the same
            // plane. Bias only blended fill, leaving native coordinates and
            // the shared edge-depth pass intact. Technological sheets retain
            // their intentional foreground presentation.
            const float offset=technological_thread?0.0F:
                (!depth_only&&color.alpha()<255?2.0F:1.0F);
            glPolygonOffset(offset,offset);
            impl_->program.setUniformValue("roughness",static_cast<float>(style.roughness));
            impl_->program.setUniformValue("metallic",static_cast<float>(style.metallic));
            impl_->program.setUniformValue("color", color_vector(color));
            impl_->program.setUniformValue("textureEnabled",!depth_only&&style.texture?1:0);
            if(!depth_only&&style.texture) {
                const auto& t=*style.texture;const auto& source=*t.image;
                auto& image=impl_->surface_images[source.digest];
                if(!image) {
                    image=std::make_unique<QOpenGLTexture>(QOpenGLTexture::Target2D);
                    image->setSize(static_cast<int>(source.width),static_cast<int>(source.height));
                    image->setFormat(QOpenGLTexture::RGB8_UNorm);
                    image->setMipLevels(image->maximumMipLevels());
                    image->setAutoMipMapGenerationEnabled(false);
                    image->allocateStorage(QOpenGLTexture::RGB,QOpenGLTexture::UInt8);
                    QOpenGLPixelTransferOptions transfer;transfer.setAlignment(1);
                    image->setData(QOpenGLTexture::RGB,QOpenGLTexture::UInt8,source.rgb.data(),&transfer);
                    image->generateMipMaps();image->setWrapMode(QOpenGLTexture::Repeat);
                    image->setMinMagFilters(QOpenGLTexture::LinearMipMapLinear,QOpenGLTexture::Linear);
                    setProperty("surfaceTextureUploadCount",property("surfaceTextureUploadCount").toULongLong()+1);
                }
                image->bind(0);impl_->program.setUniformValue("surfaceImage",0);
                const auto& rows=batch.texture_rows;
                impl_->program.setUniformValue("textureU",QVector4D(rows[0][0],rows[0][1],rows[0][2],rows[0][3]));
                impl_->program.setUniformValue("textureV",QVector4D(rows[1][0],rows[1][1],rows[1][2],rows[1][3]));
            }
        };
        // Surface alpha controls fill blending only. The separate edge-depth
        // pass must include every surface, even a fully transparent one.
        // During fill rendering only opaque geometry establishes depth.
        const auto result_end=result_range.first_triangle+result_range.triangle_count;
        const auto in_result=[&](std::size_t triangle) {
            return triangle>=result_range.first_triangle&&triangle<result_end;
        };
        const auto draw_material_range=[&](std::size_t first,std::size_t count) {
            const auto end=first+count;
            const auto draw=[&](std::size_t begin,std::size_t finish) {
                if(finish>begin)glDrawArrays(GL_TRIANGLES,static_cast<GLint>(begin*3),static_cast<GLsizei>((finish-begin)*3));
            };
            if(!result_drawn&&impl_->result_displacements.empty()){draw(first,end);return;}
            draw(first,std::min(end,result_range.first_triangle));
            draw(std::max(first,result_end),end);
            if(!result_drawn&&first<result_end&&end>result_range.first_triangle) {
                bind_attributes(impl_->vertices,result_range.first_triangle*3);bind_result_vectors();
                draw(std::max(first,result_range.first_triangle)-result_range.first_triangle,
                    std::min(end,result_end)-result_range.first_triangle);
                bind_attributes(impl_->vertices);
            }
        };
        for (const auto& batch : impl_->surface_batches) {
            if(!depth_only&&batch.color.alpha()<255)continue;
            set_material(batch);
            draw_material_range(batch.first,batch.count);
        }
        if(!depth_only) {
            struct TransparentTriangle { std::uint32_t triangle; const Impl::SurfaceBatch* batch; float depth; };
            std::vector<TransparentTriangle> sorted;
            for(const auto& batch:impl_->surface_batches)if(batch.color.alpha()>0&&batch.color.alpha()<255)
                for(std::size_t triangle=batch.first;triangle<batch.first+batch.count;++triangle) {
                    if(result_drawn&&in_result(triangle))continue;
                    QVector3D center;
                    for(std::size_t corner=0;corner<3;++corner) {
                        auto p=impl_->mesh.vertices[impl_->mesh.triangles[triangle*3+corner]];
                        if(impl_->rigid_motion)p=impl_->rigid_motion->point(triangle,p);
                        center+=QVector3D(p.x,p.y,p.z);
                    }
                    sorted.push_back({static_cast<std::uint32_t>(triangle),&batch,(view*(center/3)).z()});
                }
            std::stable_sort(sorted.begin(),sorted.end(),[](const auto& a,const auto& b){return a.depth<b.depth;});
            if(!sorted.empty()) {
                std::vector<std::uint32_t> indices;indices.reserve(sorted.size()*3);
                for(const auto& triangle:sorted)for(unsigned corner=0;corner<3;++corner)
                    indices.push_back(triangle.triangle*3+corner);
                impl_->transparent_triangles.bind();
                impl_->transparent_triangles.allocate(indices.data(),static_cast<int>(indices.size()*sizeof(std::uint32_t)));
                // The framebuffer contains an opaque background. Source-over
                // alpha must keep it opaque: multiplying source alpha by itself
                // makes Qt unpremultiply already-composited RGB, overflowing
                // bright channels when this QOpenGLWidget is composited/read.
                glEnable(GL_BLEND);glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);glDepthMask(GL_FALSE);
                for(std::size_t first=0;first<sorted.size();) {
                    std::size_t end=first+1;
                    while(end<sorted.size()&&sorted[end].batch==sorted[first].batch)++end;
                    set_material(*sorted[first].batch);
                    if(!result_drawn&&!impl_->result_displacements.empty()) {
                        for(auto i=first;i<end;++i)draw_material_range(sorted[i].triangle,1);
                    } else glDrawElements(GL_TRIANGLES,static_cast<GLsizei>((end-first)*3),GL_UNSIGNED_INT,
                            reinterpret_cast<const void*>(first*3*sizeof(std::uint32_t)));
                    first=end;
                }
                glDepthMask(GL_TRUE);glDisable(GL_BLEND);impl_->transparent_triangles.release();
            }
        }
        glPolygonOffset(1.0F, 1.0F);
        glDisable(GL_POLYGON_OFFSET_FILL);
    };
    // Resolves one final edge colour by priority, mirroring Python's
    // _edge_display_color() in zima_cad/viewer.py: selected > object overlay
    // > hovered > feature preview (line-drawing modes only) > colour
    // override > base colour (white). `hovered`/`selected` here are driven
    // by the existing single-candidate hover/confirm mechanism rather than
    // Python's separate _hovered_edge/_selected_edge fields, since C++ has
    // one shared candidate-cycling model instead of a dedicated edge cursor.
    const auto exact_edge_treatment_wire = [&](const auto& highlighted)
            -> const std::vector<std::size_t>* {
        if (!highlighted || highlighted->kind != CandidateKind::Container ||
            !highlighted->semantic_key.empty()) return nullptr;
        const auto found = impl_->edge_treatment_boundary_edge_indices.find(
            {highlighted->owner_id, highlighted->instance_path});
        return found == impl_->edge_treatment_boundary_edge_indices.end()
            ? nullptr : &found->second;
    };
    const auto ordinary_preview_candidate=[&]()->std::optional<ViewerCandidate> {
        if(impl_->geometry_editing_presentation||impl_->rigid_motion||impl_->deformation)return {};
        auto candidate=impl_->confirmed_candidate;
        if((!candidate||candidate->kind==CandidateKind::Dimension)&&impl_->inspected_container)
            candidate=impl_->inspected_container;
        if(!candidate&&!impl_->candidates.empty())candidate=impl_->candidates[impl_->active_candidate];
        if(candidate&&candidate->kind==CandidateKind::Occurrence&&impl_->container_preview_provider&&
                candidate->geometry==CandidateGeometry::Display&&!candidate->instance_path.empty()&&
                candidate->geometry_index<impl_->mesh.triangle_references.size()) {
            const auto& hit=impl_->mesh.triangle_references[candidate->geometry_index];
            if(hit.instance_path==candidate->instance_path&&kernel::figure::display_only(hit.semantic_key))
                return candidate;
        }
        if(candidate&&candidate->kind==CandidateKind::Container&&
            (candidate->semantic_key.empty()||candidate->semantic_key=="solid"||
                ((candidate->semantic_key=="sketch"||candidate->semantic_key=="axis")&&impl_->container_preview_authoritative&&
                    impl_->container_preview_authoritative(candidate->owner_id,candidate->instance_path)))&&
            impl_->has_authored_container_wire(*candidate))return candidate;
        return {};
    }();
    const bool authored_preview=!impl_->geometry_editing_presentation&&!impl_->rigid_motion&&!impl_->deformation&&
        (ordinary_preview_candidate||impl_->inspected_container||!impl_->container_inspection_wire.empty());
    std::vector<kernel::ViewerEdge> new_preview_wire;
    std::set<std::string> ordinary_sketch_point_owners;
    if(ordinary_preview_candidate) {
        const auto& candidate=*ordinary_preview_candidate;
        // Inspection uses a revision key for its GPU batch. Reuse its exact
        // packet (even when empty) for markers on the same occurrence.
        const auto& wire=[&]() -> const std::vector<kernel::ViewerEdge>& {
            if(impl_->inspected_container&&candidate.kind==CandidateKind::Container&&
               candidate.owner_id==impl_->inspected_container->owner_id&&
               candidate.instance_path==impl_->inspected_container->instance_path)
                return impl_->container_inspection_wire;
            if(impl_->selected_source_key==Impl::SourceWireKey{candidate.owner_id,candidate.instance_path,0})
                return impl_->selected_source_wire;
            new_preview_wire=candidate.kind==CandidateKind::Occurrence
                ?impl_->container_preview_provider({},candidate.instance_path)
                :impl_->container_preview_wire(candidate.owner_id,candidate.instance_path);
            return new_preview_wire;
        }();
        for(const auto& edge:wire)
            if(is_sketch_wire_edge(edge))
                ordinary_sketch_point_owners.insert(edge.reference.owner_id);
    }
    // Source-less imported wire and explicit editing still use their existing
    // result-edge batches. Authored feature hover/selection uses one preview.
    const auto feature_edge_state=[&] {
        return !impl_->feature_selected_edges.empty()||!impl_->feature_hover_edges.empty()||
            !impl_->feature_selected_edge_indices.empty()||!impl_->feature_hover_edge_indices.empty();
    };
    const auto line_candidate=[&] {
        if(impl_->rigid_motion||impl_->deformation)return std::optional<ViewerCandidate>{};
        auto candidate=impl_->confirmed_candidate;
        if((!candidate||candidate->kind==CandidateKind::Dimension)&&impl_->inspected_container)
            candidate=impl_->inspected_container;
        if(!candidate&&!impl_->candidates.empty())candidate=impl_->candidates[impl_->active_candidate];
        if(authored_preview)candidate.reset();
        return candidate;
    }();
    const bool whole_wire_candidate=line_candidate&&(
        (line_candidate->kind==CandidateKind::Container&&
            (line_candidate->semantic_key.empty()||line_candidate->semantic_key=="solid"))||
        line_candidate->kind==CandidateKind::Occurrence);
    // The cache key also records the candidate kind. Occurrences have no
    // owner ID, so using a private semantic marker keeps an occurrence and a
    // Tree-only local body selection at the same path distinct.
    const std::optional<EdgeKey> color_key=whole_wire_candidate
        ?std::optional<EdgeKey>{{line_candidate->owner_id,
            line_candidate->kind==CandidateKind::Occurrence?"@occurrence":std::string{},
            line_candidate->instance_path}}:std::nullopt;
    if(color_key&&color_key!=impl_->container_color_key) {
        impl_->container_color_edges.clear();impl_->container_color_edges.reserve(impl_->mesh.edges.size());
        for(const auto& edge:impl_->mesh.edges)
            impl_->container_color_edges.push_back(candidate_recolors_wire_edge(*line_candidate,edge));
        impl_->container_selected_ranges.clear();impl_->container_other_ranges.clear();
        for(std::size_t i=0;i<impl_->line_ranges.size();++i) {
            auto& ranges=impl_->container_color_edges.at(impl_->line_mesh_edge_indices.at(i))
                ?impl_->container_selected_ranges:impl_->container_other_ranges;
            const auto [first,count]=impl_->line_ranges[i];
            if(!ranges.empty()&&ranges.back().first+ranges.back().second==first)ranges.back().second+=count;
            else ranges.emplace_back(first,count);
        }
        impl_->container_color_key=color_key;
        setProperty("containerColorBuildCount",property("containerColorBuildCount").toULongLong()+1);
    }
    const auto candidate_colors_edge=[&](const ViewerCandidate& candidate,const kernel::ViewerEdge& edge,std::size_t index) {
        const bool cached_candidate=color_key&&index<impl_->container_color_edges.size()&&
            candidate.owner_id==color_key->owner_id&&candidate.instance_path==color_key->instance_path&&(
                (candidate.kind==CandidateKind::Container&&
                    (candidate.semantic_key.empty()||candidate.semantic_key=="solid")&&
                    color_key->semantic_key.empty())||
                (candidate.kind==CandidateKind::Occurrence&&
                    color_key->semantic_key=="@occurrence"));
        if(cached_candidate)return bool(impl_->container_color_edges[index]);
        return candidate_recolors_wire_edge(candidate,edge);
    };
    const auto component_edges=confirmed_component_edge_indices();
    const auto edge_is_highlighted = [&](const zima::kernel::ViewerEdge& edge,
            std::size_t mesh_edge_index,
            const std::optional<ViewerCandidate>& highlighted,
            bool separate_candidate_wire) {
        const auto key = edge_key(edge.reference);
        const bool preview = impl_->feature_preview_owner_ids.contains(edge.reference.owner_id) &&
            (impl_->display_mode == DisplayMode::Wire ||
             impl_->display_mode == DisplayMode::HiddenEdges ||
             impl_->display_mode == DisplayMode::NoHiddenEdges);
        const bool candidate_match = highlighted && !separate_candidate_wire &&
            candidate_colors_edge(*highlighted,edge,mesh_edge_index);
        return candidate_match ||
            impl_->edge_treatment_selection_edges.contains(key) ||
            impl_->feature_selected_edges.contains(key)||impl_->feature_hover_edges.contains(key)||
            impl_->feature_selected_edge_indices.contains(mesh_edge_index)||impl_->feature_hover_edge_indices.contains(mesh_edge_index) ||
            component_edges.contains(mesh_edge_index) ||
            impl_->constraint_reference_edges.contains(key) ||
            impl_->assembly_reference_edges.contains(key) ||
            impl_->object_overlay_main_edge_keys.contains(key) ||
            impl_->constraint_reference_owner_ids.contains(edge.reference.owner_id) ||
            impl_->selected_container_content_ids.contains(edge.reference.owner_id) ||
            preview;
    };
    const auto edge_display_color = [&](const zima::kernel::ViewerEdge& edge,
            std::size_t mesh_edge_index,
            const std::optional<ViewerCandidate>& highlighted,
            bool candidate_is_confirmed, bool separate_candidate_wire) {
        const auto key = edge_key(edge.reference);
        const bool candidate_match = highlighted && !separate_candidate_wire &&
            candidate_colors_edge(*highlighted,edge,mesh_edge_index);
        const bool reference_selected =
            impl_->edge_treatment_selection_edges.contains(key) ||
            impl_->feature_selected_edges.contains(key)||impl_->feature_selected_edge_indices.contains(mesh_edge_index) ||
            component_edges.contains(mesh_edge_index) ||
            impl_->constraint_reference_edges.contains(key) ||
            impl_->assembly_reference_edges.contains(key) ||
            impl_->selected_container_content_ids.contains(edge.reference.owner_id) ||
            impl_->constraint_reference_owner_ids.contains(edge.reference.owner_id);
        if (reference_selected) return interaction::rgba(interaction::selected);
        if (candidate_match && candidate_is_confirmed)
            return interaction::rgba(interaction::selected);
        if (impl_->object_overlay_main_edge_keys.contains(key)) {
            return interaction::rgba(interaction::hover);
        }
        const bool hovered =
            (candidate_match && !candidate_is_confirmed) ||
            impl_->feature_hover_edges.contains(key)||impl_->feature_hover_edge_indices.contains(mesh_edge_index);
        if (hovered) return interaction::rgba(interaction::hover);
        const bool preview = impl_->feature_preview_owner_ids.contains(edge.reference.owner_id) &&
            (impl_->display_mode == DisplayMode::Wire ||
             impl_->display_mode == DisplayMode::HiddenEdges ||
             impl_->display_mode == DisplayMode::NoHiddenEdges);
        if (preview) return interaction::rgba(interaction::selected);
        if(edge.surface_result) return interaction::rgba(interaction::surface);
        if (impl_->edge_color_override) {
            const auto& color = *impl_->edge_color_override;
            return QVector4D(static_cast<float>(color.redF()),
                static_cast<float>(color.greenF()),
                static_cast<float>(color.blueF()), 1.0F);
        }
        const auto& semantic = edge.reference.semantic_key;
        if (semantic.starts_with("hole:cosmetic-thread:") ||
            semantic.starts_with("thread:wire:") ||
            semantic.starts_with("thread:boundary:")) {
            return QVector4D(0.62F, 0.62F, 0.62F, 1.0F);
        }
        return interaction::rgba(theme.foreground);
    };
    const auto draw_base_lines = [&](bool force_black_if_not_highlighted = false,
                                bool highlighted_only = false) {
        impl_->program.setUniformValue("unlit", 1);
        if(!highlighted_only&&!impl_->result_displacements.empty()&&impl_->display_mode!=DisplayMode::ShadedWithEdges) {
            bind_attributes(impl_->vertices,result_range.first_triangle*3);bind_result_vectors();
            const auto color=force_black_if_not_highlighted?QColor(110,110,110):theme.foreground;
            impl_->program.setUniformValue("color",QVector4D(color.redF(),color.greenF(),color.blueF(),1));
            impl_->result_wire.bind();
            glDrawElements(GL_LINES,static_cast<GLsizei>(result_range.triangle_count*6),GL_UNSIGNED_INT,nullptr);
            impl_->result_wire.release();
        }
        bind_attributes(impl_->lines);
        const auto& highlighted=line_candidate;
        const bool confirmed=impl_->confirmed_candidate.has_value()||impl_->inspected_container.has_value();
        // Current result edges retain their normal GL pass and width. The
        // confirmed source wire has its own cached, single GPU batch below.
        const bool separate_candidate_wire = impl_->geometry_editing_presentation&&exact_edge_treatment_wire(highlighted) != nullptr;
        const bool full_edge_classification=property("verifyFullEdgeClassification").toBool();
        const bool preview_colors_lines=!impl_->feature_preview_owner_ids.empty()&&
            (full_edge_classification||impl_->display_mode==DisplayMode::Wire||
             impl_->display_mode==DisplayMode::HiddenEdges||impl_->display_mode==DisplayMode::NoHiddenEdges);
        const bool simple_container=color_key&&!separate_candidate_wire&&!impl_->wire_has_individual_colors&&
            impl_->edge_treatment_selection_edges.empty()&&impl_->feature_selected_edges.empty()&&
            impl_->feature_hover_edges.empty()&&impl_->feature_selected_edge_indices.empty()&&
            component_edges.empty()&&impl_->feature_hover_edge_indices.empty()&&
            impl_->constraint_reference_edges.empty()&&impl_->assembly_reference_edges.empty()&&
            impl_->object_overlay_main_edge_keys.empty()&&impl_->constraint_reference_owner_ids.empty()&&
            impl_->selected_container_content_ids.empty()&&!preview_colors_lines;
        if(simple_container) {
            const auto draw_cached=[&](const auto& ranges) {
                for(const auto& [first,count]:ranges)glDrawArrays(GL_LINES,first,count);
            };
            if(force_black_if_not_highlighted) {
                impl_->program.setUniformValue("color",QVector4D(0,0,0,1));
                draw_cached(impl_->container_other_ranges);
            } else {
                if(!highlighted_only) {
                    const auto base=impl_->edge_color_override
                        ?QVector4D(impl_->edge_color_override->redF(),impl_->edge_color_override->greenF(),impl_->edge_color_override->blueF(),1.F)
                        :interaction::rgba(theme.foreground);
                    impl_->program.setUniformValue("color",base);
                    glDrawArrays(GL_LINES,0,static_cast<GLsizei>(impl_->line_vertex_count));
                }
                impl_->program.setUniformValue("color",interaction::rgba(confirmed?interaction::selected:interaction::hover));
                draw_cached(impl_->container_selected_ranges);
            }
            return;
        }
        // Faces use their exact boundary overlay and never recolor base edges.
        // Do not classify every edge merely because a face is under the cursor.
        const bool has_highlight_state = (highlighted && !separate_candidate_wire&&
                (full_edge_classification||highlighted->kind!=CandidateKind::Face)) ||
            !impl_->edge_treatment_selection_edges.empty() ||
            feature_edge_state() || !component_edges.empty() ||
            !impl_->constraint_reference_edges.empty() || !impl_->assembly_reference_edges.empty() ||
            !impl_->object_overlay_main_edge_keys.empty() || !impl_->constraint_reference_owner_ids.empty() ||
            !impl_->selected_container_content_ids.empty() || preview_colors_lines;
        // Ordinary navigation has no per-edge highlight to resolve. Keep the
        // same whole-buffer draw without constructing reference keys for it.
        if(!force_black_if_not_highlighted && !has_highlight_state) {
            if(!highlighted_only) {
                const QVector4D color=impl_->edge_color_override
                    ? QVector4D(impl_->edge_color_override->redF(),impl_->edge_color_override->greenF(),
                        impl_->edge_color_override->blueF(),1.0F)
                    : interaction::rgba(theme.foreground);
                impl_->program.setUniformValue("color",color);
                glDrawArrays(GL_LINES,0,static_cast<GLsizei>(impl_->line_vertex_count));
            }
            return;
        }
        const auto draw_ranges = [&](const std::vector<GLint>& first,
                                     const std::vector<GLsizei>& count) {
            for (std::size_t index = 0; index < first.size(); ++index) {
                glDrawArrays(GL_LINES,first[index],count[index]);
            }
        };
        if (force_black_if_not_highlighted) {
            std::vector<GLint> ordinary_first;
            std::vector<GLsizei> ordinary_count;
            std::vector<GLint> thread_first;
            std::vector<GLsizei> thread_count;
            ordinary_first.reserve(impl_->line_ranges.size());
            ordinary_count.reserve(impl_->line_ranges.size());
            for (std::size_t index = 0;
                 index < impl_->line_ranges.size(); ++index) {
                if (edge_is_highlighted(
                        impl_->mesh.edges[impl_->line_mesh_edge_indices[index]],
                        impl_->line_mesh_edge_indices[index], highlighted, separate_candidate_wire)) continue;
                const auto& semantic =
                    impl_->mesh.edges[impl_->line_mesh_edge_indices[index]].reference.semantic_key;
                const bool cosmetic_thread = semantic.starts_with(
                        "hole:cosmetic-thread:") ||
                    semantic.starts_with("thread:wire:");
                auto& first = cosmetic_thread ? thread_first : ordinary_first;
                auto& count = cosmetic_thread ? thread_count : ordinary_count;
                first.push_back(impl_->line_ranges[index].first);
                count.push_back(impl_->line_ranges[index].second);
            }
            if (thread_first.empty() && ordinary_first.size() ==
                    impl_->line_ranges.size()) {
                impl_->program.setUniformValue(
                    "color", QVector4D(0.0F, 0.0F, 0.0F, 1.0F));
                glDrawArrays(GL_LINES,0,static_cast<GLsizei>(impl_->line_vertex_count));
                return;
            }
            impl_->program.setUniformValue(
                "color", QVector4D(0.0F, 0.0F, 0.0F, 1.0F));
            draw_ranges(ordinary_first, ordinary_count);
            // A cosmetic thread commonly lies entirely behind/on its
            // supporting cylinder. Pure black made its two rings and two
            // boundary lines disappear against the dark View background.
            impl_->program.setUniformValue(
                "color", QVector4D(0.55F, 0.55F, 0.55F, 1.0F));
            draw_ranges(thread_first, thread_count);
            return;
        }

        const QVector4D base_color = impl_->edge_color_override
            ? QVector4D(static_cast<float>(impl_->edge_color_override->redF()),
                  static_cast<float>(impl_->edge_color_override->greenF()),
                  static_cast<float>(impl_->edge_color_override->blueF()), 1.0F)
            : interaction::rgba(theme.foreground);
        struct ColorBatch {
            QVector4D color;
            std::vector<GLint> first;
            std::vector<GLsizei> count;
        };
        std::vector<ColorBatch> batches;
        for (std::size_t index = 0; index < impl_->line_ranges.size(); ++index) {
            const auto& edge = impl_->mesh.edges[impl_->line_mesh_edge_indices[index]];
            const auto mesh_edge_index = impl_->line_mesh_edge_indices[index];
            if (!edge_is_highlighted(
                    edge, mesh_edge_index, highlighted, separate_candidate_wire)) continue;
            const auto color = edge_display_color(
                edge, mesh_edge_index, highlighted, confirmed, separate_candidate_wire);
            auto batch = std::find_if(batches.begin(), batches.end(),
                [&](const auto& value) { return value.color == color; });
            if (batch == batches.end()) {
                batches.push_back({color, {}, {}});
                batch = std::prev(batches.end());
            }
            batch->first.push_back(impl_->line_ranges[index].first);
            batch->count.push_back(impl_->line_ranges[index].second);
        }
        if (highlighted_only) {
            // Plain Shaded deliberately hides the ordinary body wire, but it
            // must not hide the feedback for the one candidate produced by
            // the common picker. Draw only hover/selected persisted edges; do
            // not reintroduce a complete second wire for large models.
            for (const auto& batch : batches) {
                impl_->program.setUniformValue("color", batch.color);
                draw_ranges(batch.first, batch.count);
            }
            return;
        }
        if (batches.size() == 1 &&
            batches.front().first.size() == impl_->line_ranges.size()) {
            // The complete ordinary/hovered/selected wire has one colour.
            // This is the common large-STEP case and remains one basic
            // glDrawArrays call without requiring glMultiDrawArrays or a
            // newer OpenGL profile on Linux/Wayland.
            impl_->program.setUniformValue("color", batches.front().color);
            glDrawArrays(GL_LINES,0,static_cast<GLsizei>(impl_->line_vertex_count));
            return;
        }
        impl_->program.setUniformValue("color", base_color);
        glDrawArrays(GL_LINES,0,static_cast<GLsizei>(impl_->line_vertex_count));
        for (const auto& batch : batches) {
            impl_->program.setUniformValue("color", batch.color);
            draw_ranges(batch.first, batch.count);
        }
    };
    const auto draw_lines = [&](bool force_black_if_not_highlighted = false,bool highlighted_only = false) {
        draw_base_lines(force_black_if_not_highlighted,highlighted_only);
        if(!impl_->editing_sketch_layer||impl_->editing_sketch_layer->wire_data.empty())return;
        const auto& layer=*impl_->editing_sketch_layer;
        bind_attributes(impl_->editing_sketch_lines);
        if(impl_->uploaded_editing_sketch_wire_generation!=layer.wire_generation) {
            impl_->editing_sketch_lines.allocate(layer.wire_data.data(),static_cast<int>(layer.wire_data.size()*sizeof(float)));
            impl_->uploaded_editing_sketch_wire_generation=layer.wire_generation;
            setProperty("gpuEditingSketchWireUploadCount",property("gpuEditingSketchWireUploadCount").toULongLong()+1);
        }
        const bool confirmed=impl_->confirmed_candidate.has_value()||impl_->inspected_container.has_value();
        const bool separate=impl_->geometry_editing_presentation&&exact_edge_treatment_wire(line_candidate)!=nullptr;
        for(std::size_t i=0;i<layer.wire_ranges.size();++i) {
            const auto index=layer.wire_edge_indices[i];const auto& edge=impl_->mesh.edges[index];
            const bool highlighted=edge_is_highlighted(edge,index,line_candidate,separate);
            if((highlighted_only&&!highlighted)||(force_black_if_not_highlighted&&highlighted))continue;
            const auto base=impl_->edge_color_override?QVector4D(impl_->edge_color_override->redF(),
                impl_->edge_color_override->greenF(),impl_->edge_color_override->blueF(),1.F):interaction::rgba(theme.foreground);
            impl_->program.setUniformValue("color",force_black_if_not_highlighted?QVector4D(0,0,0,1):
                highlighted?edge_display_color(edge,index,line_candidate,confirmed,separate):base);
            const auto [first,count]=layer.wire_ranges[i];glDrawArrays(GL_LINES,first,count);
        }
    };
    const auto depth_prepass = [&] {
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        draw_triangles(true);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    };
    const auto draw_visible_lines = [&] {
        glDepthFunc(GL_LEQUAL);
        draw_lines();
        glDepthFunc(GL_LESS);
    };
    // Per-edge colour now comes from edge_display_color() by priority
    // (selected/overlay/hover/preview/override/base white), matching
    // zima_cad/viewer.py's _edge_display_color(). Display-mode switch below
    // only toggles depth handling and the hidden_edges black underlay pass.
    switch (impl_->display_mode) {
        case DisplayMode::Wire:
            glDisable(GL_DEPTH_TEST);
            draw_lines();
            glEnable(GL_DEPTH_TEST);
            break;
        case DisplayMode::HiddenEdges:
            depth_prepass();
            glDisable(GL_DEPTH_TEST);
            draw_lines(/*force_black_if_not_highlighted=*/true);
            glEnable(GL_DEPTH_TEST);
            draw_visible_lines();
            break;
        case DisplayMode::NoHiddenEdges:
            depth_prepass();
            draw_visible_lines();
            break;
        case DisplayMode::ShadedWithEdges:
            // Default body fill matches Python's ViewerMesh surface color
            // #B9C2CC (zima_cad/viewer.py:565), not a hardcoded green.
            draw_triangles();
            depth_prepass();
            draw_visible_lines();
            break;
        case DisplayMode::Shaded:
            draw_triangles();
            if(impl_->analysis_mesh_edges) {
                depth_prepass();
                if(result_range.triangle_count==impl_->mesh.triangles.size()/3)draw_visible_lines();
                else {
                    // The generated analysis grid belongs to its active
                    // occurrence. Shaded passive components keep no base wire.
                    prepare_result_wire();bind_attributes(impl_->vertices,result_range.first_triangle*3);
                    impl_->program.setUniformValue("unlit",1);impl_->program.setUniformValue("textureEnabled",0);
                    impl_->program.setUniformValue("color",interaction::rgba(theme.foreground));
                    glDepthFunc(GL_LEQUAL);impl_->result_wire.bind();
                    glDrawElements(GL_LINES,static_cast<GLsizei>(result_range.triangle_count*6),GL_UNSIGNED_INT,nullptr);
                    impl_->result_wire.release();glDepthFunc(GL_LESS);
                    draw_lines(false,true);
                }
                break;
            }
            glDepthFunc(GL_LEQUAL);
            draw_lines(/*force_black_if_not_highlighted=*/false,
                       /*highlighted_only=*/true);
            glDepthFunc(GL_LESS);
            break;
    }
    #include "wrapped_image_paint.inc"
    paint_phase("solid and edge drawing");
    // Whole-object and individual-face selection are wire-only.
    setProperty("selectedFeatureFaceTriangleCount",QVariant::fromValue<qulonglong>(0));
    if(color_key&&!impl_->geometry_editing_presentation&&impl_->display_mode!=DisplayMode::Wire) {
        // The same cached edge ranges show the offered/confirmed whole wire
        // through occluders. This includes Assembly occurrences: their first
        // depth-tested pass used to colour only the visible portions. Reuse
        // the existing VBO at ordinary width, without a model calculation,
        // source-wire upload or screen-space reprojection.
        glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glLineWidth(1.F);
        draw_lines(/*force_black_if_not_highlighted=*/false,/*highlighted_only=*/true);
        glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);
    }

    // Cosmetic threads, Render markers and unreferenced coloured display helpers
    // (Section hatching) remain visible in Shaded, obeying the body's depth buffer.
    // Render strokes retain their authored yellow/broken-reference colour even
    // when the ordinary wire pass batches the complete scene in one base colour.
    // LEQUAL keeps the portion lying on an
    // outside cylindrical face legible while ordinary LESS/occlusion hides
    // the part running inside material. Hidden Edges and Wire still reveal
    // the complete symbol through their normal display-mode passes.
    {
        const auto& thread_highlight=line_candidate;
        const bool thread_confirmed=impl_->confirmed_candidate.has_value();
        setProperty("gpuDisplayHelperLineCount",static_cast<qulonglong>(impl_->display_helper_line_indices.size()));
        glDepthFunc(GL_LEQUAL);
        bind_attributes(impl_->lines);
        for (const auto index : impl_->display_helper_line_indices) {
            const auto& edge = impl_->mesh.edges[impl_->line_mesh_edge_indices[index]];
            const auto& semantic = edge.reference.semantic_key;
            const bool display_helper = !edge.reference.valid() &&
                !edge.color.empty();
            const bool render_marker = semantic.starts_with("render:marker:");
            if(render_marker)continue;
            QVector4D color(0.62F, 0.62F, 0.62F, 1.0F);
            if (display_helper || render_marker) {
                const QColor source(QString::fromStdString(edge.color));
                color = QVector4D(source.redF(), source.greenF(), source.blueF(), 1.0F);
            }
            if (!display_helper && thread_highlight &&
                candidate_recolors_wire_edge(*thread_highlight, edge)) {
                color = thread_confirmed
                    ? interaction::rgba(interaction::selected)
                    : interaction::rgba(interaction::hover);
            }
            impl_->program.setUniformValue("color", color);
            glDrawArrays(GL_LINES, impl_->line_ranges[index].first,
                impl_->line_ranges[index].second);
        }
        glDepthFunc(GL_LESS);
    }

    paint_phase("display helper drawing");
    // Boundary/silhouette edges on curved surfaces (cylinders, spheres, ...)
    // that have no real sharp topology edge there. Gated the same way as
    // Python's _draw_gpu_silhouette_edges() in zima_cad/viewer.py: only in
    // the line-drawing display modes, never in plain Shaded.
    const auto silhouette_hover_key=!impl_->geometry_editing_presentation&&!impl_->inspected_container&&
        line_candidate&&line_candidate->kind==CandidateKind::Container
        ?color_key:std::nullopt;
    if ((impl_->display_mode != DisplayMode::Shaded||silhouette_hover_key) &&
        (!impl_->silhouette_candidates.empty()||!impl_->smooth_silhouette_triangles.empty())) {
        const QVector3D view_direction =
            impl_->orientation.inverted().rotatedVector(QVector3D(0.0F, 0.0F, 1.0F));
        const std::array<float, 3> direction_key{
            view_direction.x(), view_direction.y(), view_direction.z()};
        // Exact comparison: do not round away a small rotation near a silhouette
        // threshold. Geometry uploads and GL-buffer creation invalidate reuse.
        if (impl_->silhouette_view_direction != direction_key) {
            // Reuse storage for emitted segments, rather than allocating for
            // every adjacency candidate (including native smooth faces).
            auto& silhouette_data=impl_->silhouette_data;silhouette_data.clear();
            impl_->silhouette_source_triangles.clear();impl_->silhouette_color_key.reset();
            const auto append_segment=[&](const QVector3D& a,const QVector3D& b,std::size_t triangle) {
                auto first=a,second=b;
                if(impl_->rigid_motion) {
                    const auto p=impl_->rigid_motion->point(triangle,{a.x(),a.y(),a.z()});
                    const auto q=impl_->rigid_motion->point(triangle,{b.x(),b.y(),b.z()});
                    first={float(p.x),float(p.y),float(p.z)};second={float(q.x),float(q.y),float(q.z)};
                }
                silhouette_data.insert(silhouette_data.end(),{
                    first.x(),first.y(),first.z(),0.0F,0.0F,1.0F,
                    second.x(),second.y(),second.z(),0.0F,0.0F,1.0F});
                impl_->silhouette_source_triangles.push_back(triangle);
            };
            std::size_t tested_smooth{};
            if(impl_->rigid_motion) {
                for(const auto& group:impl_->rigid_motion->smooth_groups) {
                    const auto d=impl_->rigid_motion->poses[group.slot].inverse_direction({view_direction.x(),view_direction.y(),view_direction.z()});
                    tested_smooth+=visit_smooth_silhouette_segments(impl_->smooth_silhouette_triangles,
                        group.blocks,QVector3D(float(d.x),float(d.y),float(d.z)),append_segment);
                }
            } else tested_smooth=visit_smooth_silhouette_segments(impl_->smooth_silhouette_triangles,
                impl_->smooth_silhouette_blocks,view_direction,append_segment);
            for (const auto i : impl_->faceted_silhouette_indices) {
                const auto& candidate=impl_->silhouette_candidates[i];
                // Unreferenced faceted meshes retain their established outline.
                // Native faces follow the actual smooth shading field instead.
                const auto local_direction=impl_->rigid_motion?impl_->rigid_motion->direction(candidate.source_triangle,view_direction):view_direction;
                const float side_a = QVector3D::dotProduct(candidate.normal_a, local_direction);
                const float side_b = QVector3D::dotProduct(candidate.normal_b, local_direction);
                constexpr float epsilon = 1.0e-4F;
                if ((side_a >= -epsilon) == (side_b >= -epsilon)) continue;
                append_segment(candidate.first,candidate.second,candidate.source_triangle);
            }
            impl_->silhouette_vertex_count = static_cast<GLsizei>(silhouette_data.size() / 6);
            if(qEnvironmentVariableIsSet("ZIMA_CPP_VERIFY_GPU_UPLOAD")) {
                setProperty("gpuSilhouetteBuildCount",property("gpuSilhouetteBuildCount").toULongLong()+1);
                setProperty("gpuSilhouetteVertexCount",impl_->silhouette_vertex_count);
                setProperty("gpuSilhouetteTestedTriangleCount",static_cast<qulonglong>(tested_smooth));
                setProperty("gpuSilhouetteSourceTriangleCount",static_cast<qulonglong>(impl_->smooth_silhouette_triangles.size()));
                setProperty("gpuSilhouetteFacetedCandidateCount",static_cast<qulonglong>(impl_->faceted_silhouette_indices.size()));
                setProperty("gpuSilhouetteAdjacencyCandidateCount",static_cast<qulonglong>(impl_->silhouette_candidates.size()));
            }
            if (impl_->silhouette_vertex_count != 0) {
                impl_->silhouette.bind();
                impl_->silhouette.allocate(silhouette_data.data(),
                    static_cast<int>(silhouette_data.size() * sizeof(float)));
                setProperty("gpuSilhouetteUploadCount",property("gpuSilhouetteUploadCount").toULongLong()+1);
            }
            // Cache the empty result too; the next rotation may make it visible.
            impl_->silhouette_view_direction = direction_key;
        }
        if(impl_->silhouette_color_key!=silhouette_hover_key) {
            impl_->silhouette_highlight_ranges.clear();
            if(silhouette_hover_key)for(std::size_t i=0;i<impl_->silhouette_source_triangles.size();++i) {
                const auto triangle=impl_->silhouette_source_triangles[i];
                if(triangle>=impl_->mesh.triangle_references.size())continue;
                const auto& face=std::as_const(impl_->mesh.triangle_references)[triangle];
                if(face.instance_path!=silhouette_hover_key->instance_path||visible_face_owner(face)!=silhouette_hover_key->owner_id)continue;
                auto& ranges=impl_->silhouette_highlight_ranges;const auto first=static_cast<GLint>(i*2);
                if(!ranges.empty()&&ranges.back().first+ranges.back().second==first)ranges.back().second+=2;
                else ranges.emplace_back(first,2);
            }
            impl_->silhouette_color_key=silhouette_hover_key;
            setProperty("silhouetteColorBuildCount",property("silhouetteColorBuildCount").toULongLong()+1);
        }
        if (impl_->silhouette_vertex_count != 0) {
            impl_->silhouette.bind();
            bind_attributes(impl_->silhouette);
            if (impl_->display_mode == DisplayMode::HiddenEdges) {
                glDisable(GL_DEPTH_TEST);
                impl_->program.setUniformValue(
                    "color", QVector4D(0.0F, 0.0F, 0.0F, 1.0F));
                glDrawArrays(GL_LINES, 0,
                    impl_->silhouette_vertex_count);
                glEnable(GL_DEPTH_TEST);
            }
            impl_->program.setUniformValue(
                "color", interaction::rgba(theme.foreground));
            glDepthFunc(GL_LEQUAL);
            if(impl_->display_mode!=DisplayMode::Shaded)
                glDrawArrays(GL_LINES, 0,impl_->silhouette_vertex_count);
            if(silhouette_hover_key) {
                glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glLineWidth(1.F);
                impl_->program.setUniformValue("color",interaction::rgba(impl_->confirmed_candidate?interaction::selected:interaction::hover));
                for(const auto& [first,count]:impl_->silhouette_highlight_ranges)glDrawArrays(GL_LINES,first,count);
                glDepthMask(GL_TRUE);glEnable(GL_DEPTH_TEST);
            }
            glDepthFunc(GL_LESS);
        }
    }

    paint_phase("silhouette drawing");
    // A developed sheet-state contribution is presentation-only correspondence
    // to the authored feature. Keep it separate from the authored preview and
    // reuse ranges in the existing display-line buffer. The persisted
    // sheet-state prefix distinguishes this from ordinary later result edges.
    std::optional<Impl::SheetStateWireKey> sheet_state_wire_key;
    if(ordinary_preview_candidate)
        sheet_state_wire_key=Impl::SheetStateWireKey{
            ordinary_preview_candidate->owner_id,
            ordinary_preview_candidate->instance_path};
    if(sheet_state_wire_key&&sheet_state_wire_key!=impl_->selected_sheet_state_key) {
        impl_->selected_sheet_state_ranges.clear();
        impl_->selected_sheet_state_vertex_count=0;
        for(std::size_t index=0;index<impl_->line_mesh_edge_indices.size();++index) {
            const auto& edge=impl_->mesh.edges[impl_->line_mesh_edge_indices[index]];
            if(edge.construction||edge.parameter_seam||
                edge.display_owner_id!=sheet_state_wire_key->first||
                edge.reference.instance_path!=sheet_state_wire_key->second||
                !edge.reference.semantic_key.starts_with("sheet-state:from:"))continue;
            const auto [first,count]=impl_->line_ranges[index];
            auto& ranges=impl_->selected_sheet_state_ranges;
            if(!ranges.empty()&&ranges.back().first+ranges.back().second==first)
                ranges.back().second+=count;
            else ranges.emplace_back(first,count);
            impl_->selected_sheet_state_vertex_count+=count;
        }
        impl_->selected_sheet_state_key=sheet_state_wire_key;
        setProperty("gpuSheetStateWireBuildCount",
            property("gpuSheetStateWireBuildCount").toULongLong()+1);
    }
    const bool sheet_state_wire_visible=sheet_state_wire_key.has_value()&&
        impl_->selected_sheet_state_vertex_count>0;
    setProperty("gpuSheetStateWireVertexCount",sheet_state_wire_visible?
        impl_->selected_sheet_state_vertex_count:0);
    if(sheet_state_wire_visible) {
        impl_->program.setUniformValue("unlit",1);
        impl_->program.setUniformValue("color",interaction::rgba(interaction::selected));
        bind_attributes(impl_->lines);
        glDisable(GL_DEPTH_TEST);glLineWidth(1.F);
        for(const auto& [first,count]:impl_->selected_sheet_state_ranges)
            glDrawArrays(GL_LINES,first,count);
        glEnable(GL_DEPTH_TEST);
    }

    // Hover, click and inspection share the same authored preview wire.
    // Keep one packet in a GPU buffer; pan,
    // zoom, rotation, repaint and reselecting it never project/rebuild its
    // segments. set_mesh invalidates this cache with its actual source data.
    std::optional<Impl::SourceWireKey> source_wire_key;
    // Empty is also an authoritative inspection result. Its revision must
    // invalidate a preceding nonempty batch, without reading the source twice.
    const bool inspecting_source=!impl_->rigid_motion&&(impl_->inspected_container.has_value()||!impl_->container_inspection_wire.empty());
    // A command can offer a whole Body through a temporary display packet.
    // Its owner may have no authored feature (e.g. a Body containing STEP).
    // Only its tagged command edges belong to this hover, never leaf topology.
    const bool body_offer=impl_->offer_original_containers&&line_candidate&&
        line_candidate->kind==CandidateKind::Container&&
        line_candidate->geometry==CandidateGeometry::OriginalReference&&
        // Local Part picks have no semantic key. The edge tag below is authoritative.
        (line_candidate->semantic_key.empty()||line_candidate->semantic_key=="container:display");
    if(inspecting_source)source_wire_key=Impl::SourceWireKey{"@inspection",{},impl_->inspection_wire_revision};
    else if(body_offer)
        source_wire_key=Impl::SourceWireKey{line_candidate->owner_id,line_candidate->instance_path,1};
    else if(ordinary_preview_candidate)
        source_wire_key=Impl::SourceWireKey{ordinary_preview_candidate->owner_id,ordinary_preview_candidate->instance_path,0};
    if(source_wire_key&&source_wire_key!=impl_->selected_source_key) {
        std::vector<float> data;
        bool native_strokes=false,model_strokes=false;
        const auto append=[&](const kernel::ViewerEdge& edge) {
            // Camera and light strokes are offsets from a screen-sized symbol.
            // The marker painter below owns both normal and highlighted ink.
            if(edge.construction||edge.parameter_seam||edge.reference.semantic_key.starts_with("render:marker:"))return;
            if(is_sketch_wire_edge(edge)||is_projection_wire_edge(edge)||is_fem_wire_edge(edge))native_strokes=true;else model_strokes=true;
            for(std::size_t i=1;i<edge.points.size();++i)for(const auto& p:{edge.points[i-1],edge.points[i]})
                data.insert(data.end(),{float(p.x),float(p.y),float(p.z),0.F,0.F,1.F});
        };
        if(inspecting_source)for(const auto& edge:impl_->container_inspection_wire)append(edge);
        else if(body_offer) {
            const auto group=impl_->original_container_edge_indices.find(
                {line_candidate->owner_id,line_candidate->instance_path});
            if(group!=impl_->original_container_edge_indices.end())for(const auto index:group->second) {
                if(index>=impl_->mesh.original_references.edges.size())continue;
                const auto& edge=impl_->mesh.original_references.edges[index];
                if(edge.reference.semantic_key=="container:display")append(edge);
            }
        } else for(const auto& edge:new_preview_wire)append(edge);
        impl_->selected_source_vertex_count=static_cast<GLsizei>(data.size()/6);
        impl_->selected_source_native_sketch=native_strokes&&!model_strokes;
        if(!data.empty()&&data!=impl_->selected_source_data) {
            impl_->selected_source_lines.bind();
            impl_->selected_source_lines.allocate(data.data(),static_cast<int>(data.size()*sizeof(float)));
            setProperty("gpuSourceWireUploadCount",property("gpuSourceWireUploadCount").toULongLong()+1);
        }
        impl_->selected_source_data=std::move(data);
        impl_->selected_source_wire=inspecting_source
            ?impl_->container_inspection_wire:std::move(new_preview_wire);
        impl_->selected_source_key=std::move(source_wire_key);
    }
    const bool source_wire_visible=source_wire_key.has_value()&&impl_->selected_source_vertex_count>0;
    setProperty("gpuSourceWireVertexCount",source_wire_visible?impl_->selected_source_vertex_count:0);
    // Native Sketch and 3D Curve wires use the same antialiased QPainter
    // stroke below. Do not add the ordinary one-pixel GPU stroke beneath it.
    // Only the source preview itself decides whether its native Sketch
    // strokes are painted below. A modeling feature may also publish a
    // construction Sketch axis; that helper must never suppress its tool wire.
    if(source_wire_visible&&!impl_->selected_source_native_sketch) {
        impl_->program.setUniformValue("unlit",1);
        impl_->program.setUniformValue("color",interaction::rgba(interaction::selected));
        bind_attributes(impl_->selected_source_lines);
        glDisable(GL_DEPTH_TEST);glLineWidth(1.F);
        glDrawArrays(GL_LINES,0,impl_->selected_source_vertex_count);
        glEnable(GL_DEPTH_TEST);
    }
    std::optional<ViewerCandidate> highlighted = impl_->confirmed_candidate;
    if (!highlighted && !impl_->candidates.empty()) {
        highlighted = impl_->candidates[impl_->active_candidate];
    }
    if(authored_preview&&highlighted&&highlighted->kind==CandidateKind::Container)highlighted.reset();
    // An Assembly Sketch can be published directly as a profile layer.
    // Its wire carries the selectable container and the native Sketch ID.
    // Match its markers with that same pair and occurrence, even when no
    // separate feature preview was requested.
    const auto& sketch_candidate=ordinary_preview_candidate?ordinary_preview_candidate:highlighted;
    const bool direct_sketch=!authored_preview&&!impl_->geometry_editing_presentation&&
        !impl_->rigid_motion&&!impl_->deformation&&highlighted&&highlighted->kind==CandidateKind::Container&&
        (highlighted->semantic_key.empty()||highlighted->semantic_key=="solid"||highlighted->semantic_key=="sketch");
    paint_phase("source wire drawing");
    impl_->prepare_reference_faces();
    auto inspected_faces=impl_->inspected_faces;
    for(const auto& reference:impl_->reference_faces)
        if(std::ranges::none_of(inspected_faces,[&](const auto& face) {
            return face.owner_id==reference.owner_id && face.semantic_key==reference.semantic_key && face.instance_path==reference.instance_path;
        }))inspected_faces.push_back(reference);
    if (!highlighted && !inspected_faces.empty()) {
        highlighted=inspected_faces.front();
    }
    impl_->program.disableAttributeArray(0);
    impl_->program.disableAttributeArray(1);
    impl_->program.disableAttributeArray(4);
    impl_->program.release();
    paint_phase("main GL scene");
    impl_->vertex_array.release();
    if(quick_plane.isValid()) {
        glDisable(GL_CLIP_DISTANCE0);
        // Screen-space inspection graphics have no per-fragment world depth.
        return;
    }

    // The purple grip moves the solid packet on the GPU. Keep passive
    // Sketch strokes in that same frame without mutating native references.
    const auto paint_sketch_wires=[&](QPainter& painter,const auto& project_world,
            std::vector<QLineF>* sketch_strokes) {
        qulonglong painted_transient_sketch_edges{};
        // All references first; native construction/profile strokes retain
        // their existing relative order above read-only reference strokes.
        for (const bool reference_pass : {true, false})
        for (const bool construction_pass : {false, true})
        for (const auto* sketch_edges : {&impl_->mesh.edges,
                                         &impl_->transient_context_mesh.edges})
        for (std::size_t edge_index=0;edge_index<(sketch_edges==&impl_->mesh.edges
                ?impl_->presentation_sketch_edges.size():sketch_edges->size());++edge_index) {
            const bool base=sketch_edges==&impl_->mesh.edges;
            const auto& edge=(*sketch_edges)[base?impl_->presentation_sketch_edges[edge_index]:edge_index];
            if (!base&&!is_sketch_wire_edge(edge)) continue;
            if (edge.construction != construction_pass) continue;
            if(!impl_->sketch_wire_visible(edge))continue;
            if(edge.filled_text)continue; // Filled annotation; selection still draws its exact wire.
            const bool text = edge.reference.semantic_key.starts_with("text:");
            const bool external = edge.reference.semantic_key.starts_with(
                    "external_edge:") ||
                edge.reference.semantic_key.starts_with("external_axis:");
            const bool external_face = edge.reference.semantic_key.starts_with(
                "external_face:");
            if ((external || external_face) != reference_pass) continue;
            if (sketch_edges == &impl_->transient_context_mesh.edges)
                ++painted_transient_sketch_edges;
            const auto* motion=impl_->rigid_motion.get();
            const auto slot=motion&&!edge.reference.instance_path.empty()
                ?motion->slot(edge.reference.instance_path):0;
            const auto project=[&](kernel::Vec3 p) {
                return project_world(slot?motion->poses[slot].point(p):p);
            };
            if(impl_->tangent&&impl_->active_sketch_geometry(edge.reference)&&
               impl_->tangent->owner==edge.reference.owner_id&&
               impl_->tangent->curve==edge.reference.semantic_key) {
                painter.save();
                painter.setPen(QPen(interaction::selected,2.,edge.construction?Qt::DashLine:Qt::SolidLine));
                QPolygonF path;
                for(const auto& p:impl_->tangent->wire)path<<project(p);
                painter.drawPolyline(path);
                painter.restore();
                continue;
            }
            const bool candidate_match=highlighted&&candidate_recolors_wire_edge(*highlighted,edge);
            const bool direct_profile=direct_sketch&&candidate_match&&sketch_edges==&impl_->mesh.edges&&
                !edge.display_owner_id.empty()&&!external&&!external_face;
            const bool ordinary_sketch_highlight=direct_profile||(ordinary_preview_candidate&&!external&&!external_face&&
                candidate_recolors_wire_edge(*ordinary_preview_candidate,edge));
            const QColor text_color = edge.reference.semantic_key.ends_with(":red") ? QColor(255,0,0)
                : edge.reference.semantic_key.ends_with(":yellow")
                ? QColor(245, 205, 80)
                : edge.reference.semantic_key.ends_with(":white")
                    ? theme.foreground : QColor(77, 216, 17);
            const QColor external_color = edge.reference.semantic_key.ends_with(
                ":broken") ? QColor(179, 74, 60) : QColor(145, 105, 72);
            QPen edge_pen = text ? QPen(text_color, 1.8)
                : (external || external_face)
                    ? QPen(external_color, 1.5, Qt::DashLine)
                : edge.construction
                    ? QPen(edge.dash_dot ? interaction::axis : interaction::auxiliary, 1.5, Qt::DashLine)
                    : QPen(theme.foreground,interaction::curve_wire_width);
            if (!edge.color.empty()) {const QColor color(QString::fromStdString(edge.color));edge_pen.setColor(color==QColor(Qt::white)?theme.foreground:color);}
            if (edge.construction && !external && !external_face &&
                edge.reference.owner_id==impl_->active_sketch_owner_id &&
                edge.reference.instance_path==impl_->editing_curve_path)
                edge_pen.setColor(edge.dash_dot?interaction::sketch_construction:interaction::auxiliary);
            const auto key = edge_key(edge.reference);
            const bool selected =
                (candidate_match && impl_->confirmed_candidate) ||
                impl_->edge_treatment_selection_edges.contains(key) ||
                impl_->feature_selected_edges.contains(key) ||
                impl_->constraint_reference_edges.contains(key) ||
                impl_->assembly_reference_edges.contains(key) ||
                impl_->selected_container_content_ids.contains(
                    edge.reference.owner_id) ||
                impl_->constraint_reference_owner_ids.contains(
                    edge.reference.owner_id);
            const bool hovered =
                (candidate_match && !impl_->confirmed_candidate) ||
                impl_->feature_hover_edges.contains(key) ||
                impl_->object_overlay_main_edge_keys.contains(key);
            const bool preview =
                impl_->feature_preview_owner_ids.contains(
                    edge.reference.owner_id);
            if (ordinary_sketch_highlight) {
                // A preview provider may remap the wire owner to its
                // container. Markers still belong to the native profile.
                if(sketch_edges==&impl_->mesh.edges)ordinary_sketch_point_owners.insert(edge.reference.owner_id);
                edge_pen=QPen(interaction::selected,interaction::curve_highlight_wire_width,
                    Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin);
            } else if (selected) {
                edge_pen.setColor(interaction::selected);
                if (!edge.construction && !external && !external_face) edge_pen.setWidthF(interaction::selected_wire_width);
            } else if (hovered) {
                edge_pen.setColor(interaction::hover);
                if (!edge.construction && !external && !external_face) edge_pen.setWidthF(interaction::curve_wire_width);
            } else if (preview && !(edge.construction && !external && !external_face &&
                (edge.color == interaction::sketch_construction.name().toStdString() ||
                 edge.color == interaction::auxiliary.name().toStdString()))) {
                // Editing-profile annotations retain their explicit green;
                // the feature's ordinary preview wires remain cyan.
                edge_pen.setColor(interaction::selected);
            }
            if (edge.construction && !edge.dash_dot) {
                // Qt's default dash pattern is dense enough that construction
                // geometry reads as a solid line at ordinary sketch zoom levels.
                edge_pen.setStyle(Qt::CustomDashLine);
                edge_pen.setDashPattern({10.0, 7.0});
            }
            if (edge.dash_dot) {
                edge_pen.setStyle(Qt::CustomDashLine);
                edge_pen.setDashPattern({9.0, 4.0, 2.0, 4.0});
            }
            painter.setPen(edge_pen);
            if (edge.infinite && edge.points.size() >= 2) {
                painter.drawLine(zima::viewer::screen_infinite_line(
                    project(edge.points.front()), project(edge.points.back()),QSizeF(width(),height())));
                continue;
            }
            if (!edge.points.empty()) {
                // Stroke the complete sampled curve as one path. Calling
                // drawLine for every chord restarts a custom dash pattern
                // on every chord, which makes construction circles/arcs/
                // ellipses look almost solid while a one-chord segment
                // has the intended spacing.
                const auto overhang=edge.construction?kernel::axis_curve_overhang(edge):std::nullopt;
                QPainterPath path(project(overhang?(*overhang)[0]:edge.points.front()));
                if(overhang)path.lineTo(project(edge.points.front()));
                for (std::size_t index = 1;
                     index < edge.points.size(); ++index) {
                    path.lineTo(project(edge.points[index]));
                }
                if(overhang)path.lineTo(project((*overhang)[1]));
                if(sketch_strokes&&!text&&impl_->active_sketch_geometry(edge.reference))
                    for(int i=1;i<path.elementCount();++i)
                        sketch_strokes->emplace_back(path.elementAt(i-1),path.elementAt(i));
                painter.drawPath(path);
            }
        }
        if (property("paintedTransientSketchEdgeCount").toULongLong() !=
            painted_transient_sketch_edges)
            setProperty("paintedTransientSketchEdgeCount",
                painted_transient_sketch_edges);
    };

    if(impl_->rigid_motion||impl_->deformation) {
        // Manual operation exposes its prepared controls. Ordinary construction
        // annotations and reference entry resume together on leaving this mode.
        QOpenGLPaintDevice device(QSize(framebuffer_width,framebuffer_height));device.setDevicePixelRatio(pixel_ratio);
        QPainter painter(&device);painter.setRenderHint(QPainter::Antialiasing);
        if(impl_->rigid_motion&&impl_->component_origin_handle&&!impl_->deformation) {
            painter.save();
            paint_sketch_wires(painter,overlay_projection(),nullptr);
            painter.restore();
        }
        if (impl_->deformation && !impl_->rigid_motion && impl_->editing_origin_visible && impl_->show_origins) {
            painter.save();
            paint_passive_origins(painter, overlay_projection(), 2.0);
            painter.restore();
        }
        paint_motion_control(painter);paint_output_frame(painter);return;
    }

    const bool axes_selectable = std::find(
            impl_->allowed_kinds.begin(), impl_->allowed_kinds.end(),
            CandidateKind::Axis) != impl_->allowed_kinds.end() ||
        std::find(impl_->allowed_kinds.begin(), impl_->allowed_kinds.end(),
            CandidateKind::SketchAxis) != impl_->allowed_kinds.end();
    const bool axes_visible = !impl_->transient_context_mesh.axes.empty() ||
        impl_->show_axes || impl_->show_origins ||
        impl_->editing_origin_visible || axes_selectable ||
        (highlighted && std::any_of(impl_->presentation_curve_edges.begin(), impl_->presentation_curve_edges.end(), [&](const auto& item) {
            return item.second && candidate_recolors_wire_edge(*highlighted, impl_->mesh.edges[item.first]);
        })) ||
        (!impl_->constraint_reference_edges.empty() && std::any_of(impl_->mesh.axes.begin(),impl_->mesh.axes.end(),[&](const auto& axis){
            return impl_->constraint_reference_edges.contains(EdgeKey{axis.reference.owner_id,axis.reference.semantic_key,axis.reference.instance_path});
        }));
    const auto has_visible_sketch_wire = [&](const auto& edges) {
        return std::any_of(edges.begin(), edges.end(), [&](const auto& edge) {
            return is_sketch_wire_edge(edge) && impl_->sketch_wire_visible(edge);
        });
    };
    const bool sketch_geometry_visible =
        std::ranges::any_of(impl_->presentation_sketch_edges,[&](auto index){return impl_->sketch_wire_visible(impl_->mesh.edges[index]);}) ||
        has_visible_sketch_wire(impl_->transient_context_mesh.edges);
    const bool curve3d_geometry_visible = impl_->has_curve3d_edges;
    const bool external_points_visible = impl_->show_sketches &&
        !impl_->presentation_external_points.empty();
    const bool points_selectable = std::find(
            impl_->allowed_kinds.begin(), impl_->allowed_kinds.end(),
            CandidateKind::Vertex) != impl_->allowed_kinds.end() ||
        std::find(impl_->allowed_kinds.begin(), impl_->allowed_kinds.end(),
            CandidateKind::SketchPoint) != impl_->allowed_kinds.end();
    const bool point_containers_selectable = std::find(
            impl_->allowed_kinds.begin(), impl_->allowed_kinds.end(),
        CandidateKind::Container) != impl_->allowed_kinds.end() &&
        impl_->has_point_containers;
    // A Point container's own marker is `always_visible` (it IS the visible
    // entity, see geometry_kernel.hpp) and must keep rendering even while a
    // different construction dialog (Axis/Plane...) narrows the active
    // selection filter to kinds that no longer include Vertex/Container --
    // otherwise an already-created Point disappears from the view the
    // moment another construction command starts picking references.
    const bool always_visible_point_present = impl_->has_always_visible_points;
    const bool points_visible = !impl_->transient_context_mesh.points.empty() ||
        ((impl_->show_points || points_selectable || point_containers_selectable ||
          always_visible_point_present) &&
         (!impl_->mesh.points.empty()||!impl_->document_origin_context.points.empty())) ||
        external_points_visible || impl_->show_origins ||
        impl_->editing_origin_visible;
    const bool planes_selectable = std::find(
        impl_->allowed_kinds.begin(), impl_->allowed_kinds.end(),
        CandidateKind::Plane) != impl_->allowed_kinds.end();
    const bool planes_visible = (!impl_->transient_context_mesh.edges.empty() ||
        impl_->show_planes || impl_->show_origins ||
        planes_selectable || impl_->editing_origin_visible) && std::any_of(
        plane_edges.begin(),plane_edges.end(), [](const auto* edge) {
            return edge->reference.semantic_key == "border" || edge->reference.semantic_key == "plane:end" ||
                edge->reference.semantic_key.starts_with("origin:plane:");
        });
    const bool dimensions_visible = !impl_->mesh.dimensions.empty() ||
        !impl_->transient_dimensions.empty();
    const bool overlay_edges_visible=!impl_->presentation_section_edges.empty()||!impl_->presentation_render_markers.empty()||
        std::ranges::any_of(impl_->transient_context_mesh.edges,[](const auto& edge){return edge.reference.semantic_key.starts_with("render:marker:");});
    if (!impl_->mesh.images.empty() || !impl_->transient_context_mesh.images.empty() ||
        impl_->command_snap_points_visible || overlay_edges_visible || axes_visible || points_visible || planes_visible ||
        sketch_geometry_visible || curve3d_geometry_visible ||
        dimensions_visible ||
        !impl_->transient_edges.empty() || !impl_->transient_screen_icons.empty() || !impl_->transient_points.empty() || !impl_->transient_model_points.empty() ||
        !impl_->transient_labels.empty() ||
        !impl_->read_only_profile_context.edges.empty() || !impl_->read_only_profile_context.points.empty() ||
        !impl_->interactive_labels.empty() ||
        impl_->sketch_cursor.has_value() ||
        impl_->component_origin_handle || impl_->placement_origin || impl_->motion_control || !impl_->extent_manipulators.empty() ||
        !impl_->operation_direction_indicators.empty() ||
        // Every candidate kind has an overlay below.  Restricting entry to
        // point/edge/axis candidates accidentally made Face, Container and
        // Occurrence hover completely invisible whenever datum overlays were
        // hidden.  The picker had found the Box face, but the user received
        // no green feedback and it looked unselectable.
        highlighted.has_value() || impl_->show_dimension_frame || impl_->sketch_box_start.has_value()) {
        const QMatrix4x4 mvp = impl_->projection(width(), height()) * view;
        const auto project = [&](const zima::kernel::Vec3& point) {
            QVector4D clip = mvp * QVector4D(
                point.x, point.y, point.z, 1.0F);
            if (std::abs(clip.w()) > 1.0e-9F) clip /= clip.w();
            return QPointF((clip.x() + 1.0F) * width() / 2.0F,
                           (1.0F - clip.y()) * height() / 2.0F);
        };
        const double reference_scale = impl_->view_scale /
            std::max(impl_->reference_view_scale, 1.0e-6F);
        QOpenGLPaintDevice overlay_device(QSize(framebuffer_width,framebuffer_height));
        overlay_device.setDevicePixelRatio(pixel_ratio);
        QPainter painter(&overlay_device);
        std::vector<DimensionTextLabel> dimension_texts;
        painter.setRenderHint(QPainter::Antialiasing);
        if(impl_->show_dimension_frame) {
            painter.setPen(QPen(QColor("#808080"),1,Qt::DashLine));
            const auto key=impl_->confirmed_candidate?kernel::ObjectEnvelopeKey{impl_->confirmed_candidate->owner_id,impl_->confirmed_candidate->instance_path}:kernel::ObjectEnvelopeKey{};
            const auto corners=(impl_->object_bounds.contains(key)&&impl_->object_bounds.at(key).valid?impl_->object_bounds.at(key):impl_->dimension_bounds).corners();
            for(unsigned i=0;i<8;++i)for(unsigned bit:{1U,2U,4U})if(!(i&bit))painter.drawLine(project(corners[i]),project(corners[i|bit]));
        }
        paint_transient_screen_icons(painter);
        paint_normal_text(painter,impl_->mesh.edges,impl_->presentation_text_edges,impl_->transient_edges,project,impl_->show_sketches,impl_->show_symbols);
        for(const auto* images:{&impl_->mesh.images,&impl_->transient_context_mesh.images})
        for(const auto& image:*images) {
            if(!image.surface_vertices.empty())continue;
            QPolygonF target;for(const auto& p:image.corners)target<<project(p);
            painter.save();painter.setOpacity(image.opacity);
            paint_embedded_image(painter,image.data_base64,image.format,target);
            painter.restore();
            const auto matches=[&](const auto& c){return c && c->kind==CandidateKind::TemplateImage && c->owner_id==image.reference.owner_id && c->semantic_key==image.reference.semantic_key;};
            if(matches(impl_->confirmed_candidate)||matches(hovered_candidate())) {
                painter.setPen(QPen(matches(impl_->confirmed_candidate)?interaction::selected:interaction::hover,2));painter.setBrush(Qt::NoBrush);painter.drawPolygon(target);
            }
        }
        const auto reference_segment_polygon = [](const QPointF& first,
                const QPointF& second, double width) {
            const QLineF line(first, second);
            if (line.length() <= 1.0e-6) return QPolygonF{};
            const QPointF normal{-line.dy() / line.length() * width * 0.5,
                                 line.dx() / line.length() * width * 0.5};
            return QPolygonF{first + normal, second + normal,
                             second - normal, first - normal};
        };
        const auto draw_reference_segment = [&](const QPointF& first,
                const QPointF& second, const QColor& color, double width) {
            const auto polygon=reference_segment_polygon(first,second,width);
            if(polygon.isEmpty())return;
            painter.save();
            painter.setPen(Qt::NoPen);
            painter.setBrush(color);
            painter.drawPolygon(polygon);
            painter.restore();
        };
        const auto screen_infinite_line = [&](const QPointF& first,
                const QPointF& second) {
            return zima::viewer::screen_infinite_line(first, second,
                QSizeF(width(), height()));
        };
        for (const auto& indicator : impl_->operation_direction_indicators) {
            const QColor purple("#D05CFF");
            painter.setPen(QPen(purple, 2.0, Qt::SolidLine, Qt::RoundCap));
            painter.setBrush(purple);
            const QPointF center = project(indicator.origin);
            std::vector<QPointF> path;
            if (!indicator.angular) {
                const QPointF projected_direction = project({
                    indicator.origin.x + indicator.direction.x,
                    indicator.origin.y + indicator.direction.y,
                    indicator.origin.z + indicator.direction.z}) - center;
                const double magnitude = std::hypot(
                    projected_direction.x(), projected_direction.y());
                if (magnitude > 1.0e-6) {
                    path = {center, center + projected_direction / magnitude * 62.0};
                }
            } else {
                const auto normalize = [](zima::kernel::Vec3 value) {
                    const double length = std::sqrt(value.x * value.x +
                        value.y * value.y + value.z * value.z);
                    return length > 1.0e-12
                        ? zima::kernel::Vec3{value.x / length, value.y / length,
                            value.z / length}
                        : zima::kernel::Vec3{};
                };
                const auto axis = normalize(indicator.direction);
                const auto radial_unit = normalize(indicator.radial);
                const double radial_length = std::sqrt(
                    indicator.radial.x * indicator.radial.x +
                    indicator.radial.y * indicator.radial.y +
                    indicator.radial.z * indicator.radial.z);
                const auto tangent_unit = normalize({
                    axis.y * radial_unit.z - axis.z * radial_unit.y,
                    axis.z * radial_unit.x - axis.x * radial_unit.z,
                    axis.x * radial_unit.y - axis.y * radial_unit.x});
                const double shown_angle = std::clamp(
                    std::abs(indicator.angle_degrees), 0.001, 360.0);
                constexpr int samples = 40;
                for (int sample = 0; sample <= samples; ++sample) {
                    const double radians = shown_angle *
                        static_cast<double>(sample) / samples *
                        std::numbers::pi / 180.0 *
                        (indicator.angle_degrees < 0.0 ? -1.0 : 1.0);
                    const zima::kernel::Vec3 point{
                        indicator.origin.x + radial_length *
                            (radial_unit.x * std::cos(radians) +
                             tangent_unit.x * std::sin(radians)),
                        indicator.origin.y + radial_length *
                            (radial_unit.y * std::cos(radians) +
                             tangent_unit.y * std::sin(radians)),
                        indicator.origin.z + radial_length *
                            (radial_unit.z * std::cos(radians) +
                             tangent_unit.z * std::sin(radians))};
                    path.push_back(project(point));
                }
            }
            for (std::size_t index = 1; index < path.size(); ++index)
                painter.drawLine(path[index - 1], path[index]);
            if (path.size() >= 2) {
                QPointF along = path.back() - path[path.size() - 2];
                const double magnitude = std::hypot(along.x(), along.y());
                if (magnitude > 1.0e-6) {
                    along /= magnitude;
                    const QPointF normal{-along.y(), along.x()};
                    const QPointF tip = path.back();
                    const QPointF base = tip - along * 11.0;
                    painter.drawPolygon(QPolygonF{
                        tip, base + normal * 4.0, base - normal * 4.0});
                }
            }
            painter.setBrush(Qt::NoBrush);
        }
        for (const auto& handle : impl_->extent_manipulators) {
            if(handle.replaced_by_placement_origin&&impl_->placement_origin&&impl_->placement_origin())continue;
            const double direction_length = std::sqrt(
                handle.direction.x * handle.direction.x +
                handle.direction.y * handle.direction.y +
                handle.direction.z * handle.direction.z);
            if (direction_length > 1.0e-12) {
                const zima::kernel::Vec3 direction{
                    handle.direction.x / direction_length,
                    handle.direction.y / direction_length,
                    handle.direction.z / direction_length};
                const zima::kernel::Vec3 endpoint{
                    handle.origin.x + direction.x * handle.length,
                    handle.origin.y + direction.y * handle.length,
                    handle.origin.z + direction.z * handle.length};
                const QPointF start = project(handle.origin);
                const QPointF finish = project(endpoint);
                const QColor purple("#D05CFF");
                const bool start_hot = impl_->hovered_extent_key ==
                        handle.start_key || impl_->dragged_extent_key ==
                        handle.start_key;
                const bool end_hot = impl_->hovered_extent_key ==
                        handle.end_key || impl_->dragged_extent_key ==
                        handle.end_key;
                if (!handle.point_only) {
                    painter.setPen(QPen(purple, 2.0));
                    painter.drawLine(start, finish);
                    QPointF along = finish - start;
                    const double screen_length = std::hypot(along.x(), along.y());
                    if (screen_length > 1.0e-6) {
                        along /= screen_length;
                        const QPointF normal{-along.y(), along.x()};
                        const QPointF tip = finish - along * 9.0;
                        const QPointF base = tip - along * 10.0;
                        painter.setBrush(purple);
                        painter.drawPolygon(QPolygonF{tip,
                            base + normal * 1.763269807,
                            base - normal * 1.763269807});
                    }
                }
                // Purple operation manipulators keep their semantic colour
                // even under the pointer. They are painted by QPainter above
                // the depth-tested model, so they remain visible through the
                // preview body just like the Plane offset handle.
                static_cast<void>(start_hot);
                static_cast<void>(end_hot);
                const QColor start_color = purple;
                painter.setPen(QPen(start_color, 1.0));
                painter.setBrush(start_color);
                draw_circular_marker(painter,start,start_color,6.0);
                if (!handle.point_only) {
                    painter.setPen(QPen(purple, 1.0));
                    painter.setBrush(purple);
                    draw_circular_marker(painter,finish,purple,6.0);
                }
                painter.setBrush(Qt::NoBrush);
            }
        }
        qulonglong painted_profile_centroid_labels{};
        // Reference axes are background context for authored Sketch wires and previews.
        const auto draw_axes = [&] {
            if (!impl_->active_sketch_owner_id.empty()) painter.save();
            // Coincident document and Body axes must not cover the offered axis.
            for (const bool highlight_pass : {false, true}) {
                for(const auto* axes:{&impl_->mesh.axes,
                                      &impl_->transient_context_mesh.axes,&impl_->document_origin_context.axes})
                for(std::size_t i=0,n=local_only&&axes==&impl_->mesh.axes?
                        impl_->subsets.local_axes.size():axes->size();i<n;++i) {
                const auto& axis=(*axes)[local_only&&axes==&impl_->mesh.axes?impl_->subsets.local_axes[i]:i];
                const bool transient_context=axes==&impl_->transient_context_mesh.axes;
                if (!transient_context&&!origin_reference_visible(axis.reference)) continue;
                    const bool origin = axis.reference.semantic_key.starts_with(
                        "origin:axis:");
                    const bool inspected = !impl_->constraint_reference_edges.empty() && impl_->constraint_reference_edges.contains(EdgeKey{axis.reference.owner_id,axis.reference.semantic_key,axis.reference.instance_path});
                    if (!transient_context&&!inspected && ((origin && !impl_->show_origins && !axes_selectable &&
                            !impl_->editing_origin_visible) ||
                        (!origin && !impl_->show_axes && !axes_selectable))) continue;
                    const bool feature_axis = axis.reference.semantic_key == "axis" &&
                        (std::ranges::any_of(impl_->mesh.points,[&](const auto& point) {
                            return point.display_owner_id == axis.reference.owner_id &&
                                point.reference.owner_id == axis.reference.owner_id &&
                                point.reference.semantic_key == "point";
                        }) || std::ranges::any_of(impl_->transient_context_mesh.points,[&](const auto& point) {
                            return point.display_owner_id == axis.reference.owner_id &&
                                point.reference.owner_id == axis.reference.owner_id &&
                                point.reference.semantic_key == "point";
                        }));
                    const bool whole_feature_axis = highlighted && !origin &&
                        highlighted->kind == CandidateKind::Container &&
                        highlighted->semantic_key.empty() &&
                        highlighted->owner_id == axis.reference.owner_id;
                    const bool exact_highlight = highlighted &&
                        (whole_feature_axis ||
                         (feature_axis && highlighted->kind == CandidateKind::Container &&
                          highlighted->owner_id == axis.reference.owner_id &&
                          (highlighted->semantic_key.empty() || highlighted->semantic_key == "axis" ||
                           highlighted->semantic_key == "point")) ||
                         ((highlighted->kind == CandidateKind::Axis ||
                           highlighted->kind == CandidateKind::SketchAxis) &&
                          highlighted->owner_id == axis.reference.owner_id &&
                          highlighted->semantic_key == axis.reference.semantic_key) ||
                         (highlighted->kind == CandidateKind::Container &&
                          highlighted->semantic_key == "axis" &&
                          highlighted->owner_id + ":entity" ==
                              axis.reference.owner_id) ||
                         // A ray landing exactly on the Axis container's own
                         // defining-point marker (see construction_viewer_mesh)
                         // resolves to a Vertex pick of that point -- or, under
                         // the default selection contract (Container-only, see
                         // MeshView::Impl::allowed_kinds), to the paired
                         // Container candidate with semantic_key=="point" that
                         // ordered_viewer_candidates derives from that same
                         // Vertex pick -- rather than to the Axis line itself.
                         // Both resolve with higher priority than Axis/Container
                         // "axis" in ordered_viewer_candidates. Without these
                         // two branches, confirming/hovering that point would
                         // highlight only the dot, leaving the line its plain
                         // presentation color even though the whole container
                         // is what got selected.
                         (highlighted->kind == CandidateKind::Vertex &&
                          highlighted->semantic_key == "point" &&
                          axis.reference.owner_id.ends_with(":entity") &&
                          highlighted->owner_id == axis.reference.owner_id.substr(
                              0, axis.reference.owner_id.size() -
                                  std::string_view(":entity").size()) + ":origin") ||
                         (highlighted->kind == CandidateKind::Container &&
                          highlighted->semantic_key == "point" &&
                          axis.reference.owner_id.ends_with(":entity") &&
                          highlighted->owner_id == axis.reference.owner_id.substr(
                              0, axis.reference.owner_id.size() -
                                  std::string_view(":entity").size())) ||
                         // Selecting/hovering the whole Origin also highlights
                         // its own X/Y/Z axis lines and labels, matching
                         // Python's unified selected/hovered-object check.
                         (origin && highlighted->kind == CandidateKind::Container &&
                          highlighted->semantic_key == "origin" &&
                          highlighted->owner_id == axis.reference.owner_id)) &&
                        highlighted->instance_path == axis.reference.instance_path;
                    if (exact_highlight != highlight_pass) continue;
                    // Match ONLY the precise per-entity key -- see the identical
                    // comment on the plane block above.
                    const bool referenced = !exact_highlight &&
                        impl_->constraint_reference_edges.contains(EdgeKey{
                            axis.reference.owner_id, axis.reference.semantic_key,
                            axis.reference.instance_path});
                    const bool creation_preview = !origin &&
                        impl_->feature_preview_owner_ids.contains(
                            axis.reference.owner_id);
                    const QColor color = exact_highlight
                        ? (impl_->confirmed_candidate ? interaction::selected
                                                      : interaction::hover)
                        : (referenced || creation_preview) ? interaction::selected
                        : axis.reference.semantic_key == "origin:axis:x"
                            ? QColor(232, 76, 61)
                        : axis.reference.semantic_key == "origin:axis:y"
                            ? QColor(46, 204, 112)
                        : axis.reference.semantic_key == "origin:axis:z"
                            ? QColor(51, 153, 219)
                            : QColor(150, 150, 150);
                    const bool sketch_axis = axis.reference.semantic_key ==
                            "sketch_axis:x" ||
                        axis.reference.semantic_key == "sketch_axis:y";
                    const QColor presentation_color = !origin &&
                            !exact_highlight && !referenced && !creation_preview
                        ? interaction::axis : color;
                    const double axis_width=((exact_highlight && impl_->confirmed_candidate) || referenced) ? interaction::selected_wire_width : origin ? 2.0 : 1.5;
                    painter.setPen(QPen(presentation_color, axis_width,
                        Qt::SolidLine));
                    const double display_length=kernel::axis_display_length(axis);
                    const double first = origin ? 0.0 : -display_length * 0.5;
                    const double second = origin
                        ? axis.display_length * reference_scale
                        : display_length * 0.5;
                    const QPointF start = project({axis.point.x + axis.direction.x * first,
                                                    axis.point.y + axis.direction.y * first,
                                                    axis.point.z + axis.direction.z * first});
                    const QPointF end = project({axis.point.x + axis.direction.x * second,
                                                  axis.point.y + axis.direction.y * second,
                                                  axis.point.z + axis.direction.z * second});
                    if (origin) {
                        draw_reference_segment(start, end, presentation_color, 2.0);
                    } else {
                        // A plain painter.drawLine() call silently produces no
                        // visible output in this overlay pass (leftover GL state
                        // from the solid-body shader/VAO breaks QPainter's native
                        // line primitive), whereas the filled-polygon helper
                        // already used for the Origin's own axes renders
                        // correctly.  Draw the construction axis as a dash-dot
                        // pattern of small filled quads through the same helper
                        // so it is actually visible, matching the persisted
                        // origin axes rendering technique.
                        const QLineF full_line = sketch_axis
                            ? screen_infinite_line(start, end) : QLineF(start, end);
                        const double total_length = full_line.length();
                        if (total_length > 1.0e-6) {
                            const QPointF pattern_start = full_line.p1();
                            const QPointF unit = (full_line.p2() - full_line.p1()) /
                                total_length;
                            // Keep the Python Sketcher-like dash-dot rhythm legible
                            // at normal DPI. The former 10/5/2/5 pixel pattern was
                            // visually compressed and almost looked continuous.
                            constexpr double dash = 20.0;
                            constexpr double gap = 10.0;
                            constexpr double dot = 3.0;
                            constexpr double pattern = dash + gap + dot + gap;
                            double offset = 0.0;
                            while (offset < total_length) {
                                const double dash_end = std::min(offset + dash, total_length);
                                draw_reference_segment(pattern_start + unit * offset,
                                    pattern_start + unit * dash_end,
                                    presentation_color, axis_width);
                                const double dot_start = std::min(offset + dash + gap, total_length);
                                const double dot_end = std::min(dot_start + dot, total_length);
                                if (dot_end > dot_start) {
                                    draw_reference_segment(pattern_start + unit * dot_start,
                                        pattern_start + unit * dot_end,
                                        presentation_color, axis_width);
                                }
                                offset += pattern;
                            }
                        }
                        // The axis line and its point references are separate
                        // selectable entities.  Do not invent a centre marker
                        // merely because the line is hovered: an actual point
                        // marker is offered by the point picker in its own
                        // proximity and remains visible once referenced.
                    }
                    std::string axis_source_storage;
                    if (kernel::construction_source_key(axis.reference.semantic_key,axis_source_storage).starts_with("centerline:from:centroid:")&&
                        impl_->profile_centroid_text_axes.contains({
                            axis.reference.owner_id,axis.reference.semantic_key,
                            axis.reference.instance_path})) {
                        // Profile axes extend 1 mm beyond each actual endpoint.
                        painter.setPen(QPen(presentation_color));
                        for(const double contact:{first + kernel::axis_display_overhang,
                                second - kernel::axis_display_overhang}) {
                            const auto anchor = project({axis.point.x + axis.direction.x * contact,
                                axis.point.y + axis.direction.y * contact,
                                axis.point.z + axis.direction.z * contact});
                            painter.drawText(anchor + QPointF(8.0, -6.0), QStringLiteral("T"));
                            ++painted_profile_centroid_labels;
                        }
                    }
                    if (origin) {
                        const QLineF line(start, end);
                        if (line.length() > 1.0) {
                            const QPointF unit = (line.p2() - line.p1()) / line.length();
                            const QPointF normal{-unit.y(), unit.x()};
                            painter.setPen(Qt::NoPen);
                            painter.setBrush(color);
                            painter.drawPolygon(QPolygonF{
                                end, end - unit * 20.0 + normal * 3.526,
                                end - unit * 20.0 - normal * 3.526});
                        }
                        auto axis_font = painter.font();
                        axis_font.setBold(true);
                        axis_font.setPointSizeF(std::max(9.0, axis_font.pointSizeF()));
                        painter.setFont(axis_font);
                        painter.setPen(QPen(color, 1.5));
                        painter.drawText(end + QPointF(5.0, -4.0),
                            axis.label.empty()
                                ? QString::fromStdString(axis.reference.semantic_key.substr(
                                      std::string("origin:axis:").size())).toUpper()
                                : QString::fromStdString(axis.label).toUpper());
                    }
                }
            }
            if (!impl_->active_sketch_owner_id.empty()) painter.restore();
        };
        if (!impl_->active_sketch_owner_id.empty() && axes_visible) draw_axes();
        // Read-only reference markers belong below authored Sketch geometry.
        const auto proximity_point_visible=[&](const kernel::ViewerPoint& point,
                const bool transient_fallback=false) {
            const auto exact=[&](const auto& candidate) {
                return candidate&&candidate->owner_id==point.reference.owner_id&&
                    candidate->semantic_key==point.reference.semantic_key&&
                    candidate->instance_path==point.reference.instance_path;
            };
            // Persisted Sketch geometry has a real common picker candidate;
            // only that exact candidate may reveal its helper point.  During
            // a live drag the replacement Sketch lives in the visual-only
            // transient packet, so retain the local 9 px offer there until
            // the next committed interaction mesh is published.
            return (transient_fallback&&QLineF(project(point.position),
                        QPointF(impl_->last_pointer)).length()<=
                    9.*devicePixelRatioF())||
                exact(highlighted)||exact(impl_->confirmed_candidate)||
                impl_->constraint_reference_edges.contains(EdgeKey{
                    point.reference.owner_id,point.reference.semantic_key,point.reference.instance_path});
        };
        if(points_visible&&impl_->show_sketches)for(const auto index:impl_->presentation_external_points) {
            const auto& point=impl_->mesh.points[index];
            if(point.reference.semantic_key=="external_point:sketch_origin"||
               !impl_->helper_point_visible(point)||
               !origin_reference_visible(point.reference))continue;
            if(!point.always_visible&&!proximity_point_visible(point))continue;
            const QColor color = point.reference.semantic_key.ends_with(
                ":broken") ? QColor(179, 74, 60) : QColor(145, 105, 72);
            const QPointF center = project(point.position);
            draw_external_reference_cross(painter,center,color);
        }
        // Reuse the projected sketch paths, including the gaps in dashed
        // centre lines. Only witness strokes are interrupted at geometry.
        std::vector<QLineF> sketch_strokes;
        const bool mask_witnesses=dimensions_visible&&impl_->show_dimensions&&
            (!impl_->mesh.dimensions.empty()||!impl_->transient_dimensions.empty())&&
            !impl_->active_sketch_owner_id.empty();
        if (sketch_geometry_visible) {
            paint_sketch_wires(painter,project,mask_witnesses?&sketch_strokes:nullptr);
        } else {
            if (property("paintedTransientSketchEdgeCount").toULongLong() != 0)
                setProperty("paintedTransientSketchEdgeCount", qulonglong{});
        }
        // Projection curves are authored wires, not thin solid edges. Paint
        // their existing samples in logical pixels, just like native Sketches.
        // Selection uses the same cached source/result preview as Properties.
        FemSymbolLayout fem_layout(view);
        const auto paint_symbol=[&](const kernel::ViewerEdge& edge){
            if(!fem_symbol(edge)||edge.points.empty())return false;
            fem_layout.record(edge);
            QPainterPath path(fem_layout.point(*edge.annotation,edge.points.front(),project));
            for(std::size_t i=1;i<edge.points.size();++i)
                path.lineTo(fem_layout.point(*edge.annotation,edge.points[i],project));
            painter.drawPath(path);
            return true;
        };
        const auto paint_result_wire=[&](const auto& edge,const QColor& color) {
            if(edge.reference.semantic_key.starts_with("render:marker:"))return;
            if((!is_projection_wire_edge(edge)&&!is_fem_wire_edge(edge))||edge.points.empty())return;
            const bool wire=edge.reference.semantic_key.starts_with("fem:region:wire:");
            QColor ink=color;
            if(color!=interaction::selected){
                const bool light=theme.foreground.lightness()<128;
                if(wire){
                    ink=edge.color.empty()?theme.foreground:QColor(QString::fromStdString(edge.color));
                    if(light&&!edge.color.empty()&&edge.reference.semantic_key!="fem:region:wire:solved")ink=ink.darker(155);
                }else if(light&&edge.reference.owner_id.starts_with("wire:condition:"))ink=QColor("#925900");
            }
            const bool original=edge.reference.semantic_key=="fem:region:wire:original";
            const bool solved=edge.reference.semantic_key=="fem:region:wire:solved";
            if(original)ink.setAlpha(110);
            painter.setPen(QPen(ink,solved?3.0:interaction::curve_wire_width,
                original?Qt::DashLine:Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            if(paint_symbol(edge))return;
            QPainterPath path(project(edge.points.front()));
            for(std::size_t i=1;i<edge.points.size();++i)path.lineTo(project(edge.points[i]));
            painter.drawPath(path);
        };
        for(const auto index:impl_->presentation_result_wires) {
            const auto& edge=impl_->mesh.edges[index];
            if(edge.points.empty())continue;
            const bool selected=highlighted&&candidate_recolors_wire_edge(*highlighted,edge);
            paint_result_wire(edge,selected?interaction::selected:
                is_fem_wire_edge(edge)?QColor(245,205,80):theme.foreground);
        }
        // A load history can hide member signs while keeping its legend and measurements.
        bool wire_results=false;
        for(const auto& edge:impl_->transient_context_mesh.edges)if(is_fem_wire_edge(edge)){
            wire_results|=edge.reference.semantic_key=="fem:region:wire:solved";
            paint_result_wire(edge,QColor(245,205,80));
        }
        // Render Properties publish their visual-only draft in this channel.
        // It must remain visible without hover and above material occlusion,
        // just like the other editing previews, without adding pick geometry.
        const auto paint_render_marker=[&](const auto& source,const auto& edge,const QColor& color) {
            const auto polygon=render_marker_polygon(source,edge,view,impl_->projection(width(),height()),width(),height());
            painter.setPen(QPen(color,interaction::curve_wire_width,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            painter.drawPolyline(polygon);
        };
        const auto& marker_candidate=ordinary_preview_candidate?ordinary_preview_candidate:highlighted;
        for(const auto index:impl_->presentation_render_markers) {
            const auto& edge=impl_->mesh.edges[index];
            const auto color=marker_candidate&&candidate_recolors_wire_edge(*marker_candidate,edge)
                ? (impl_->confirmed_candidate||impl_->inspected_container?interaction::selected:interaction::hover)
                : QColor(QString::fromStdString(edge.color));
            paint_render_marker(impl_->mesh,edge,color);
        }
        for(const auto& edge:impl_->transient_context_mesh.edges)
            if(edge.reference.semantic_key.starts_with("render:marker:"))
                paint_render_marker(impl_->transient_context_mesh,edge,interaction::selected);
        if(source_wire_visible)for(const auto& edge:impl_->selected_source_wire)
            paint_result_wire(edge,interaction::selected);
        if (curve3d_geometry_visible || axes_visible) {
            // 3D Curves share Sketch's screen-space stroke contract. Their
            // persisted segment paths remain the single picking geometry;
            // QPainter only presents those same samples at a stable logical
            // width on every OpenGL driver.
            for (const auto& [edge_index,centerline] : impl_->presentation_curve_edges) {
                const auto& edge=impl_->mesh.edges[edge_index];
                std::string source_storage;
                const auto datum_key=kernel::construction_source_key(edge.reference.semantic_key,source_storage);
                const bool candidate_match = (highlighted && candidate_recolors_wire_edge(*highlighted, edge)) ||
                    (ordinary_preview_candidate && candidate_recolors_wire_edge(*ordinary_preview_candidate,edge));
                if(centerline ? !(impl_->show_axes || axes_selectable || candidate_match) :
                    (!curve3d_geometry_visible || !is_curve3d_edge(edge.reference.semantic_key)))continue;
                const auto key = edge_key(edge.reference);
                const bool referenced =
                    impl_->constraint_reference_edges.contains(key) ||
                    impl_->assembly_reference_edges.contains(key) ||
                    impl_->selected_container_content_ids.contains(
                        edge.reference.owner_id);
                const bool preview =
                    impl_->feature_preview_owner_ids.contains(
                        edge.reference.owner_id);
                const QColor color = candidate_match
                    ? impl_->confirmed_candidate
                        ? interaction::selected
                        : interaction::hover
                    : (referenced || preview)
                        ? interaction::selected
                        : centerline ? interaction::axis : theme.foreground;
                QPen curve_pen(color, centerline ? 1.5 : interaction::curve_wire_width,
                    Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin);
                if (centerline) {
                    // Match the ordinary axes: 20 px dash, 10 px gaps, 3 px dot.
                    // QPen dash lengths are expressed in multiples of pen width.
                    curve_pen.setDashPattern({20.0 / 1.5, 10.0 / 1.5,
                        3.0 / 1.5, 10.0 / 1.5});
                }
                painter.setPen(curve_pen);
                if (edge.points.empty()) continue;
                const auto overhang=centerline?kernel::axis_curve_overhang(edge):std::nullopt;
                QPainterPath path(project(overhang?(*overhang)[0]:edge.points.front()));
                if(overhang)path.lineTo(project(edge.points.front()));
                for (std::size_t index = 1;
                     index < edge.points.size(); ++index) {
                    path.lineTo(project(edge.points[index]));
                }
                if(overhang)path.lineTo(project((*overhang)[1]));
                painter.drawPath(path);
                const auto text_owner=edge.display_owner_id.empty()
                    ? edge.reference.owner_id : edge.display_owner_id;
                if (datum_key.starts_with("centerline:from:centroid:")&&
                    impl_->profile_text_owners.contains(
                        {text_owner,edge.reference.instance_path})) {
                    painter.setPen(QPen(color));
                    painter.drawText(project(edge.points.front()) + QPointF(8.0, -6.0), QStringLiteral("T"));
                    ++painted_profile_centroid_labels;
                    if(edge.points.back()!=edge.points.front()) {
                        painter.drawText(project(edge.points.back()) + QPointF(8.0, -6.0), QStringLiteral("T"));
                        ++painted_profile_centroid_labels;
                    }
                }
            }
        }
        std::map<std::pair<int,int>,int> render_label_rows;
        for(const auto* markers:{&impl_->mesh.constraint_markers,&impl_->transient_context_mesh.constraint_markers})
        if (!markers->empty()) {
            auto marker_font = painter.font();
            marker_font.setBold(true);
            painter.setFont(marker_font);
            painter.setPen(QPen(QColor("#7CFF6B"), 2.0));
            std::map<std::pair<int, int>, int> occupied_slots;
            for (std::size_t marker_index = 0;
                 marker_index < markers->size(); ++marker_index) {
                const auto& marker = (*markers)[marker_index];
                if(marker.reference.semantic_key=="fem:wire-sign"){
                    wire_results=true;
                    continue;
                }
                const bool object_label=marker.reference.semantic_key=="fem:label"||marker.reference.semantic_key=="render:label";
                const bool selected = markers==&impl_->mesh.constraint_markers && highlighted &&
                    ((highlighted->kind == CandidateKind::SketchConstraint && highlighted->geometry_index == marker_index)||
                     (object_label&&highlighted->kind==CandidateKind::Container&&highlighted->owner_id==marker.reference.owner_id&&
                      highlighted->instance_path==marker.reference.instance_path));
                const bool render_preview=markers==&impl_->transient_context_mesh.constraint_markers&&marker.reference.semantic_key=="render:label";
                painter.setPen(QPen(render_preview?interaction::selected:selected
                    ? (impl_->confirmed_candidate ? interaction::selected
                                                  : interaction::hover)
                    : object_label&&theme.foreground.lightness()<128&&marker.reference.owner_id.starts_with("wire:condition:")?QColor("#925900")
                    : object_label?QColor(245,205,80):QColor("#7CFF6B"), 2.0));
                const QPointF anchor = fem_layout.label(marker,project);
                const auto key = std::pair{
                    static_cast<int>(std::lround(anchor.x())),
                    static_cast<int>(std::lround(anchor.y()))};
                const auto offset=marker.reference.semantic_key=="render:label"
                    ? QPointF(7.,-7.-render_label_rows[key]++*painter.fontMetrics().lineSpacing())
                    : QPointF(7.+occupied_slots[key]++*16.,-7.);
                painter.drawText(anchor + offset,
                    QString::fromStdString(sketch_hv_label(marker.label,marker.reference.owner_id,marker.reference.instance_path)));
            }
        }
        if(wire_results&&!impl_->result_caption.isEmpty()){
            painter.save();painter.setFont(font());painter.setPen(theme.foreground);
            painter.drawText(QRectF(18,height()-76,width()-36,64),Qt::AlignLeft|Qt::AlignBottom|Qt::TextWordWrap,impl_->result_caption);
            painter.restore();
        }
        if (planes_visible) {
            painter.setPen(QPen(interaction::axis, 1.5));
            // As with axes, paint the inspected/selected datum last so a
            // coincident passive plane cannot erase its wire feedback.
            for (const bool highlight_pass : {false, true})
            for (const auto* plane_edge : plane_edges) {
                const auto& edge = *plane_edge;
                const bool transient_context=std::ranges::any_of(
                    impl_->transient_context_mesh.edges,
                    [&](const auto& candidate){return &candidate==plane_edge;});
                const bool origin = edge.reference.semantic_key.starts_with(
                    "origin:plane:");
                if (edge.reference.semantic_key != "border" && edge.reference.semantic_key != "plane:end" && !origin) continue;
                const bool creation_preview = !origin &&
                    impl_->feature_preview_owner_ids.contains(
                        edge.reference.owner_id);
                if (!transient_context&&((origin && !impl_->show_origins && !planes_selectable &&
                        !impl_->editing_origin_visible) ||
                    (!origin && !impl_->show_planes && !planes_selectable &&
                        !creation_preview))) continue;
                const bool exact_highlight = highlighted &&
                    ((highlighted->kind == CandidateKind::Container &&
                      !edge.display_owner_id.empty() &&
                      highlighted->owner_id == edge.display_owner_id &&
                      highlighted->semantic_key.empty()) ||
                     (highlighted->kind == CandidateKind::Plane &&
                      highlighted->owner_id == edge.reference.owner_id &&
                      (highlighted->semantic_key == edge.reference.semantic_key ||
                       (highlighted->semantic_key == "plane" &&
                        edge.reference.semantic_key == "border"))) ||
                     (highlighted->kind == CandidateKind::Container &&
                      highlighted->semantic_key == "plane" &&
                      edge.reference.semantic_key == "border" &&
                      (highlighted->owner_id == edge.reference.owner_id ||
                       highlighted->owner_id + ":entity" == edge.reference.owner_id)) ||
                     // A ray landing exactly on the Plane container's own
                     // defining-point marker (see construction_viewer_mesh)
                     // resolves to a Vertex pick of that point -- or, under
                     // the default selection contract (Container-only, see
                     // MeshView::Impl::allowed_kinds), to the paired
                     // Container candidate with semantic_key=="point" that
                     // ordered_viewer_candidates derives from that same
                     // Vertex pick -- rather than to the border edges
                     // themselves. Both resolve with higher priority than
                     // Face/Container "plane" in ordered_viewer_candidates.
                     // Without these two branches, confirming/hovering that
                     // point would highlight only the dot, leaving the
                     // border its plain presentation color even though the
                     // whole container is what got selected.
                     (highlighted->kind == CandidateKind::Vertex &&
                      highlighted->semantic_key == "point" &&
                      edge.reference.owner_id.ends_with(":entity") &&
                      highlighted->owner_id == edge.reference.owner_id.substr(
                          0, edge.reference.owner_id.size() -
                              std::string_view(":entity").size()) + ":origin") ||
                     (highlighted->kind == CandidateKind::Container &&
                      highlighted->semantic_key == "point" &&
                      edge.reference.owner_id.ends_with(":entity") &&
                      highlighted->owner_id == edge.reference.owner_id.substr(
                          0, edge.reference.owner_id.size() -
                              std::string_view(":entity").size())) ||
                     // Selecting/hovering the whole Origin (e.g. clicking it
                     // in the tree) highlights every one of its own
                     // FRONT/TOP/... plane labels too, matching Python's
                     // unified _selected_object_id highlight check.
                     (origin && highlighted->kind == CandidateKind::Container &&
                      highlighted->semantic_key == "origin" &&
                      highlighted->owner_id == edge.reference.owner_id)) &&
                    highlighted->instance_path == edge.reference.instance_path;
                // Clicking a populated reference row in a placement dialog
                // (Umístění kontejneru) highlights the referenced plane
                // here too. Match ONLY the precise per-entity key (owner_id
                // + semantic_key + instance_path) -- e.g. exactly
                // "origin:plane:xz", never every sibling plane of the same
                // Origin/body owner_id, which is why owner_id alone is
                // never used for this check.
                const bool referenced = !exact_highlight &&
                    impl_->constraint_reference_edges.contains(edge_key(edge.reference));
                if ((exact_highlight || referenced || creation_preview) != highlight_pass) continue;
                const QColor plane_color = exact_highlight
                    ? (impl_->confirmed_candidate ? interaction::selected
                                                  : interaction::hover)
                    : (referenced || creation_preview) ? interaction::selected
                    : interaction::axis;
                zima::kernel::Vec3 center;
                const std::size_t corner_count = edge.points.size() > 1
                    ? edge.points.size() - 1 : edge.points.size();
                for (std::size_t index = 0; index < corner_count; ++index) {
                    const auto& point = edge.points[index];
                    center.x += point.x; center.y += point.y; center.z += point.z;
                }
                if (corner_count != 0) {
                    center.x /= corner_count; center.y /= corner_count;
                    center.z /= corner_count;
                }
                const double plane_scale = is_screen_constant_plane(
                    edge.reference.semantic_key) ? reference_scale : 1.0;
                const auto plane_point = [&](const auto& point) {
                    return zima::kernel::Vec3{
                        center.x + (point.x - center.x) * plane_scale,
                        center.y + (point.y - center.y) * plane_scale,
                        center.z + (point.z - center.z) * plane_scale};
                };
                for (std::size_t index = 1; index < edge.points.size(); ++index) {
                    draw_reference_segment(project(plane_point(edge.points[index - 1])),
                        project(plane_point(edge.points[index])),
                        plane_color,
                        ((exact_highlight && impl_->confirmed_candidate) || referenced) ? interaction::selected_wire_width : origin ? 1.5 : 1.4);
                }
                if (origin && !edge.points.empty()) {
                    painter.setPen(QPen(plane_color, 1.5));
                    const auto key = QString::fromStdString(
                        edge.reference.semantic_key.substr(
                            std::string("origin:plane:").size())).toUpper();
                    painter.drawText(project(plane_point(edge.points.front())) +
                        QPointF(6.0, -5.0), key);
                }
            }
        }
        for(const auto index:impl_->presentation_section_edges) {
            const auto& edge=impl_->mesh.edges[index];
            const bool selected=highlighted&&highlighted->kind==CandidateKind::Container&&highlighted->owner_id==edge.reference.owner_id&&highlighted->instance_path==edge.reference.instance_path;
            painter.setPen(QPen(selected?(impl_->confirmed_candidate?interaction::selected:interaction::hover):
                edge.color.empty()?interaction::axis:QColor(QString::fromStdString(edge.color)),selected?1.8:edge.color=="#AD6E2E"?1.0:2.0));
            for(std::size_t i=1;i<edge.points.size();++i)painter.drawLine(project(edge.points[i-1]),project(edge.points[i]));
        }
        if (!impl_->transient_edges.empty()) {
            // Pending wire uses the shared selection colour. Only symbolic through-all
            // terminal outlines are dashed; geometry and picking are unchanged.
            painter.setPen(QPen(interaction::selected, 2.0, Qt::SolidLine,
                                Qt::RoundCap, Qt::RoundJoin));
            for (const auto& edge : impl_->transient_edges) {
                const bool inference_reference =
                    edge.reference.semantic_key == "inference:reference";
                const auto authored_color=QColor(QString::fromStdString(edge.color));
                painter.setPen(QPen(inference_reference
                        ? interaction::hover : !edge.color.empty()?(authored_color==QColor(Qt::white)?theme.foreground:authored_color):interaction::selected,
                    2.0, edge.preview_terminal_dashed?Qt::DashLine:Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                if(paint_symbol(edge))continue;
                if (edge.preview_terminal_dashed && !edge.points.empty()) {
                    // Continue the dash pattern across the sampled terminal.
                    // Per-chord drawLine restarts it and fills every gap on
                    // finely sampled circles/arcs, making them appear solid.
                    QPainterPath path(project(edge.points.front()));
                    for (std::size_t index = 1; index < edge.points.size(); ++index)
                        path.lineTo(project(edge.points[index]));
                    painter.drawPath(path);
                } else {
                    for (std::size_t index = 1; index < edge.points.size(); ++index) {
                        painter.drawLine(project(edge.points[index - 1]), project(edge.points[index]));
                    }
                }
            }
        }
        // A selected member also draws a transient wire. Keep the signs above
        // that wire so it cannot strike through a plus or minus.
        if(wire_results){
            for(const auto* markers:{&impl_->mesh.constraint_markers,&impl_->transient_context_mesh.constraint_markers})
                for(const auto& marker:*markers){
                    if(marker.reference.semantic_key!="fem:wire-sign")continue;
                    const auto center=project(marker.position);
                    // Screen-space badges stay upright on inclined members and
                    // remain legible over the wire in either palette.
                    painter.save();
                    painter.setPen(QPen(theme.foreground,1.3));
                    painter.setBrush(theme.bottom);
                    painter.drawEllipse(center,8.,8.);
                    painter.setPen(QPen(theme.foreground,1.8,Qt::SolidLine,Qt::RoundCap));
                    if(marker.label=="0"){
                        painter.setBrush(Qt::NoBrush);
                        painter.drawEllipse(center,2.6,3.8);
                    }else{
                        painter.drawLine(center-QPointF(4,0),center+QPointF(4,0));
                        if(marker.label=="+")painter.drawLine(center-QPointF(0,4),center+QPointF(0,4));
                    }
                    painter.restore();
                }
        }
        for (const auto& point : impl_->transient_points) {
            draw_circular_marker(painter, project(point), interaction::hover);
        }
        for(const auto& point:impl_->transient_model_points) {
            const auto& ref=point.reference;
            const bool loft_anchor=ref.semantic_key.starts_with("loft:input:from:")||ref.semantic_key.starts_with("sweep2d:profile-point:");
            const bool inspected=impl_->constraint_reference_edges.contains(EdgeKey{ref.owner_id,ref.semantic_key,ref.instance_path});
            const auto color=ref.semantic_key=="spline:input"?QColor("#ed922d"):(loft_anchor||ref.semantic_key.starts_with("sweep2d:path-node:"))?interaction::hover:inspected?interaction::selected:
                !ref.semantic_key.starts_with("point:")&&!ref.semantic_key.starts_with("projection:preview:")?interaction::axis:theme.foreground;
            const auto screen=project(point.position);
            draw_circular_marker(painter,screen,color);
            if(loft_anchor&&!point.label.empty()) {
                painter.setPen(QPen(color,1.0));
                painter.drawText(screen+QPointF(8.0,-6.0),QString::fromStdString(point.label));
            }
        }
        // Fixed profile guides survive cursor previews, constraint solving and
        // point drags without becoming editable or introducing snap candidates.
        painter.setPen(QPen(interaction::hover,1.0));
        for(const auto& edge:impl_->read_only_profile_context.edges)
            for(std::size_t i=1;i<edge.points.size();++i)
                painter.drawLine(project(edge.points[i-1]),project(edge.points[i]));
        for(const auto& point:impl_->read_only_profile_context.points) {
            const auto screen=project(point.position);
            draw_circular_marker(painter,screen,interaction::hover);
            painter.setPen(QPen(interaction::hover,1.0));
            painter.drawText(screen+QPointF(8.0,-6.0),QString::fromStdString(point.label));
        }
        if (impl_->sketch_cursor) {
            const QColor cursor_color = impl_->sketch_cursor_snapped
                ? interaction::hover : theme.foreground;
            const QPointF cursor = project(*impl_->sketch_cursor);
            draw_circular_marker(painter, cursor, cursor_color);
            if (!impl_->sketch_cursor_label.empty()) {
                painter.setPen(QPen(cursor_color, 1.5));
                painter.drawText(cursor + QPointF(8.0, -8.0),
                    QString::fromStdString(sketch_hv_label(impl_->sketch_cursor_label,impl_->active_sketch_owner_id,impl_->editing_curve_path)));
            }
        }
        if (!impl_->transient_labels.empty()) {
            painter.setPen(QPen(interaction::hover, 1.5));
            for (const auto& [point, label] : impl_->transient_labels) {
                painter.drawText(project(point) + QPointF(8.0, -8.0),
                    QString::fromStdString(sketch_hv_label(label,impl_->active_sketch_owner_id,impl_->editing_curve_path)));
            }
        }
        if(!impl_->interactive_labels.empty()) {
            const QColor purple("#D05CFF");
            for(const auto& label:impl_->interactive_labels) {
                const auto anchor=project(label.position);
                draw_circular_marker(painter,anchor,interaction::hover);
                painter.setPen(QPen(!label.choice?interaction::hover:
                    label.key==impl_->hovered_interactive_label_key
                        ?interaction::hover:purple,1.5));
                painter.drawText(anchor+QPointF(8.0,-8.0),
                    QString::fromStdString(label.text));
            }
        }
        if (dimensions_visible && impl_->show_dimensions) {
            painter.setFont(font());
            std::vector<std::pair<double,double>> gaps;
            const auto draw_witness=[&](const QPolygonF& stroke) {
                const auto a=stroke.front(),b=stroke.back();
                const double length=QLineF(a,b).length();
                if(length<1.e-6)return;
                const auto u=(b-a)/length;
                const QPointF n(-u.y(),u.x());
                // Intersect each projected wire with a narrow strip along
                // the witness. Merge the covered intervals before painting.
                constexpr double gap=2.5;
                const auto bounds=QRectF(a,b).normalized().adjusted(-gap,-gap,gap,gap);
                gaps.clear();
                for(const auto& edge:sketch_strokes) {
                    const auto p=edge.p1(),q=edge.p2();
                    if(std::max(p.x(),q.x())<bounds.left()||std::min(p.x(),q.x())>bounds.right()||
                       std::max(p.y(),q.y())<bounds.top()||std::min(p.y(),q.y())>bounds.bottom())continue;
                    const double h=QPointF::dotProduct(p-a,n),k=QPointF::dotProduct(q-a,n);
                    if(std::min(h,k)>gap||std::max(h,k)<-gap)continue;
                    double x=QPointF::dotProduct(p-a,u),y=QPointF::dotProduct(q-a,u);
                    if(std::abs(k-h)>1.e-9) {
                        const double slope=(y-x)/(k-h);
                        x+=(std::clamp(h,-gap,gap)-h)*slope;
                        y+=(std::clamp(k,-gap,gap)-k)*slope;
                    }
                    if(x>y)std::swap(x,y);
                    if(y+gap>0&&x-gap<length)gaps.emplace_back(x-gap,y+gap);
                }
                std::ranges::sort(gaps);
                double start=0.;
                for(const auto& [lo,hi]:gaps) {
                    if(lo>start)painter.drawLine(a+start*u,a+lo*u);
                    start=std::max(start,hi);
                }
                if(start<length)painter.drawLine(a+start*u,b);
            };
            const std::size_t persisted_dimension_count =
                impl_->mesh.dimensions.size();
            const std::size_t displayed_dimension_count =
                persisted_dimension_count + impl_->transient_dimensions.size();
            for (std::size_t index = 0;
                 index < displayed_dimension_count; ++index) {
                const auto& dimension = index < persisted_dimension_count
                    ? impl_->mesh.dimensions[index]
                    : impl_->transient_dimensions[
                        index - persisted_dimension_count];
                if(impl_->dimension_visibility_filter&&!impl_->dimension_visibility_filter(dimension))continue;
                const bool selected = highlighted &&
                    highlighted->kind == CandidateKind::Dimension &&
                    highlighted->geometry_index == index;
                const bool locked=dimension_lock_query_?dimension_lock_query_(dimension.reference).value_or(dimension.locked):dimension.locked;
                const QColor idle_color = !dimension.driving
                    ? interaction::axis  // measured; same as Sketch axes
                    : locked
                        ? QColor(0, 0, 0)  // locked dimension value
                        : QColor(245, 205, 80);  // editable driver
                const QColor color = selected
                    ? (impl_->confirmed_candidate ? interaction::selected
                                                  : interaction::hover)
                    : idle_color;
                // Selection is represented by colour only. Drawing the same
                // dimension thicker made Tree selection look like several
                // dimension graphics stacked on top of one another.
                painter.setPen(QPen(color, 1.5));
                painter.setBrush(color);
                const auto text=dimension_label_text(dimension);
                const auto layout=dimension_text_presentation(dimension,project,font(),text,.5*logicalDpiX()/25.4,1.5,10,3,false,1.5*logicalDpiX()/25.4,impl_->active_sketch_owner_id.empty());
                if(!layout.valid)continue;
                if (dimension.rotation_handle) {
                    const QColor purple("#D05CFF");
                    painter.setPen(QPen(purple, 2.0));
                    for (const auto& curve : layout.curves) painter.drawPolyline(curve);
                    draw_circular_marker(painter, layout.handles[0], purple, 6.0);
                    painter.setPen(purple);
                    painter.drawText(layout.text_baseline,text);
                    painter.setBrush(Qt::NoBrush);
                    continue;
                }
                for(std::size_t i=0;i<layout.curves.size();++i) {
                    if(i<layout.witness_count&&!sketch_strokes.empty())draw_witness(layout.curves[i]);
                    else painter.drawPolyline(layout.curves[i]);
                }
                for(const auto& [tip,direction]:layout.arrows)painter.drawPolygon(annotation_arrow(tip,direction,10));
                dimension_texts.push_back({text,layout.text_baseline,layout.text_angle,painter.font(),color,kernel::dimension_is_basic(dimension)});
                if(impl_->dimension_relations.contains({dimension.reference.owner_id,dimension.reference.semantic_key}))
                    impl_->relation_marks->labels.push_back(dimension_texts.back());
                painter.setBrush(Qt::NoBrush);
            }
        }
        if (impl_->active_sketch_owner_id.empty() && axes_visible) draw_axes();
        if(property("paintedProfileCentroidLabelCount").toULongLong()!=
                painted_profile_centroid_labels)
            setProperty("paintedProfileCentroidLabelCount",
                painted_profile_centroid_labels);
        paint_phase("datum axes and planes");
        // Both marker layers must use the same visible origins. Resolve them
        // once per frame, preserving their order and separate overlay colors.
        std::vector<std::size_t> visible_origin_points;
        if(impl_->show_origins||points_selectable||impl_->editing_origin_visible) {
            for(const auto index:local_only?impl_->subsets.local_origins:impl_->presentation_origin_points)
                if(origin_reference_visible(impl_->mesh.points[index].reference))
                    visible_origin_points.push_back(index);
        }
        const auto draw_origin_points = [&] {
            for(const auto index:visible_origin_points) {
                const auto& point=impl_->mesh.points[index];
                const QPointF center = project(point.position);
                // Match ONLY the precise per-entity key -- see the identical
                // comment on the plane block above.
                const bool referenced = impl_->constraint_reference_edges.contains(EdgeKey{
                    point.reference.owner_id, point.reference.semantic_key,
                    point.reference.instance_path});
                const QColor marker_color = referenced
                    ? interaction::selected : impl_->origin_point_color(point);
                painter.setPen(QPen(marker_color, 1.0));
                painter.setBrush(marker_color);
                draw_circular_marker(painter, center, marker_color);
                if (!point.label.empty()) {
                    painter.setPen(QPen(marker_color, 1.0));
                    painter.drawText(center + QPointF(8.5, -6.5),
                                     QString::fromStdString(point.label));
                }
            }
        };
        // Draw authored points above the datum overlays, including when a
        // Point is placed at the document or Body Origin.
        if (impl_->active_sketch_owner_id.empty()) draw_origin_points();
        std::vector<QPointF> ordinary_sketch_markers;
        std::map<std::string,QPointF> pole_centers;
        qulonglong painted_active_sketch_points{};
        const auto cannot_reveal_points=[&](const auto& candidate) {
            return !candidate||(candidate->kind==CandidateKind::Face&&
                !property("verifyFullEdgeClassification").toBool());
        };
        const bool no_point_highlight=!ordinary_preview_candidate&&cannot_reveal_points(impl_->confirmed_candidate)&&
            cannot_reveal_points(highlighted)&&impl_->constraint_reference_edges.empty();
        if (points_visible) {
            const bool ordinary=no_point_highlight&&impl_->feature_preview_owner_ids.empty()&&
                impl_->selected_container_origin_id.empty();
            for(const auto* points:{&impl_->mesh.points,
                                    &impl_->transient_context_mesh.points,&impl_->document_origin_context.points})
            for(std::size_t i=0,n=ordinary&&points==&impl_->mesh.points?
                    impl_->subsets.ordinary_points.size():points->size();i<n;++i) {
                const auto& point=(*points)[ordinary&&points==&impl_->mesh.points?impl_->subsets.ordinary_points[i]:i];
                const bool transient_context=points==&impl_->transient_context_mesh.points;
                // A hidden marker can only be revealed by the states checked
                // below. With none present, topology points need no helper or
                // reference-key work. Defining Feature labels remain visible.
                if(no_point_highlight&&!transient_context&&!point.always_visible&&
                    !impl_->feature_preview_owner_ids.contains(point.reference.owner_id)&&
                    !point.reference.semantic_key.starts_with("sketch_midpoint:")&&
                    point.reference.owner_id!=impl_->selected_container_origin_id&&
                    !((point.reference.semantic_key=="point"||point.reference.semantic_key=="container:origin-marker")&&
                        point.display_owner_id==point.reference.owner_id))continue;
                // Reject globally hidden marker categories before helper/reference lookup.
                // In an inactive Sketch this point is deliberately visible
                // only together with the whole-container hover/selection
                // overlay below.  Construction/profile points retain their
                // normal visibility rules.
                if (point.reference.semantic_key ==
                        "sketch:origin-marker" ||
                    (point.reference.semantic_key ==
                        "container:origin-marker" && !point.always_visible && point.label.empty())) continue;
                const bool external = point.reference.semantic_key.starts_with(
                        "external_point:") &&
                    point.reference.semantic_key !=
                        "external_point:sketch_origin";
                const bool origin = point.reference.semantic_key == "origin:point";
                const bool point_container_candidate =
                    point_containers_selectable &&
                    point.reference.semantic_key == "point";
                if (origin) continue;
                if ((origin && !impl_->show_origins && !points_selectable) ||
                    (!origin && !external && !point.always_visible &&
                     !impl_->show_points && (point.label.empty() || point.display_owner_id!=point.reference.owner_id) &&
                     !points_selectable && !point_container_candidate) ||
                    (external && !impl_->show_sketches)) continue;
                // Computed midpoints are offered locally by the point picker.
                // A whole-profile preview or an endpoint contact must not
                // expose a distant midpoint as a second highlighted point.
                if(point.reference.semantic_key.starts_with("sketch_midpoint:")&&
                    !proximity_point_visible(point,transient_context))continue;
                // Axis endpoints are command helpers rather than permanent
                // markers.  The common picker may nevertheless offer the
                // exact persisted point while the pointer is nearby.  Let
                // that one highlighted point through the paint filter; do
                // not reveal the other endpoints of the same axis.
                const bool helper_point_entry_requested=
                    impl_->sketch_axis_entry_requested()||
                    std::ranges::any_of(impl_->allowed_kinds,[](const auto kind) {
                        return kind==CandidateKind::Vertex||
                            kind==CandidateKind::SketchPoint;
                    });
                if(!transient_context&&!impl_->helper_point_visible(point)&&
                    !(helper_point_entry_requested&&
                        proximity_point_visible(point)))continue;
                if (!transient_context&&!origin_reference_visible(point.reference)) continue;
                if (external) {
                    continue; // Reference markers were painted below native Sketch wires.
                } else {
                    const bool replaced_by_active_point_manipulator =
                        std::any_of(impl_->extent_manipulators.begin(),
                            impl_->extent_manipulators.end(), [&](const auto& handle) {
                                return handle.point_only &&
                                    std::abs(point.position.x - handle.origin.x) <= 1.0e-9 &&
                                    std::abs(point.position.y - handle.origin.y) <= 1.0e-9 &&
                                    std::abs(point.position.z - handle.origin.z) <= 1.0e-9;
                            });
                    const bool plane_offset_preview =
                        point.reference.semantic_key ==
                            "preview:plane-offset-point";
                    const bool creation_preview = transient_context ||
                        impl_->feature_preview_owner_ids.contains(
                            point.reference.owner_id);
                    const bool ordinary_sketch_point=sketch_candidate&&
                        point.reference.semantic_key.starts_with("point:")&&
                        ((ordinary_sketch_point_owners.contains(point.reference.owner_id)&&
                          sketch_candidate->instance_path==point.reference.instance_path)||
                         (sketch_candidate->kind==CandidateKind::Occurrence&&
                          !point.reference.instance_path.empty()&&
                          point.reference.instance_path.starts_with(sketch_candidate->instance_path)&&
                          (!point.reference.semantic_key.starts_with("point:from:")||
                           impl_->curve3d_point_owners.contains({point.display_owner_id,point.reference.instance_path}))));
                    const bool selected = (ordinary_sketch_point&&impl_->confirmed_candidate) || point.reference.owner_id ==
                            impl_->selected_container_origin_id ||
                        // Tree synchronization can replace a Point hit with
                        // its whole owner. The authored marker remains the
                        // selection even when the owner has no preview wire.
                        (!point.display_owner_id.empty() && impl_->confirmed_candidate &&
                         (!authored_preview || (point.always_visible && point.reference.semantic_key=="point" &&
                          point.display_owner_id==point.reference.owner_id &&
                          (impl_->confirmed_candidate->semantic_key.empty()||impl_->confirmed_candidate->semantic_key=="point"))) &&
                         impl_->confirmed_candidate->semantic_key!="component:body" &&
                         impl_->confirmed_candidate->semantic_key!="component:document-result" &&
                         impl_->confirmed_candidate->kind == CandidateKind::Container &&
                         impl_->confirmed_candidate->owner_id == point.display_owner_id &&
                         impl_->confirmed_candidate->instance_path == point.reference.instance_path) ||
                        (impl_->confirmed_candidate &&
                         (impl_->confirmed_candidate->kind == CandidateKind::Vertex ||
                          impl_->confirmed_candidate->kind ==
                              CandidateKind::SketchPoint ||
                          impl_->confirmed_candidate->kind ==
                              CandidateKind::SketchExternalReference) &&
                         impl_->confirmed_candidate->owner_id ==
                            point.reference.owner_id &&
                         impl_->confirmed_candidate->semantic_key ==
                            point.reference.semantic_key &&
                         impl_->confirmed_candidate->instance_path ==
                            point.reference.instance_path);
                    const bool hovered = (ordinary_sketch_point&&!impl_->confirmed_candidate) || (!impl_->confirmed_candidate && highlighted &&
                        ((!authored_preview && !point.display_owner_id.empty() &&
                          highlighted->kind == CandidateKind::Container &&
                          highlighted->owner_id == point.display_owner_id) ||
                         (highlighted->kind == CandidateKind::Container &&
                          (highlighted->semantic_key == "point" ||
                           highlighted->semantic_key == "axis" ||
                           highlighted->semantic_key == "plane") &&
                          point.reference.owner_id ==
                            highlighted->owner_id + ":origin") ||
                         ((highlighted->kind == CandidateKind::Vertex ||
                           highlighted->kind == CandidateKind::SketchPoint ||
                           highlighted->kind ==
                               CandidateKind::SketchExternalReference) &&
                          highlighted->semantic_key == point.reference.semantic_key &&
                          highlighted->owner_id == point.reference.owner_id)) &&
                        point.reference.instance_path == highlighted->instance_path);
                    // Match ONLY the precise per-entity key -- see the
                    // identical comment on the plane block above.
                    const bool referenced = !selected && !hovered && !impl_->constraint_reference_edges.empty() &&
                        impl_->constraint_reference_edges.contains(EdgeKey{
                            point.reference.owner_id, point.reference.semantic_key,
                            point.reference.instance_path});
                    // An Axis/Plane container's own marker
                    // (always_visible=false) stays fully invisible in the
                    // ordinary state -- the Axis line / Plane border is
                    // enough on its own; the dot only appears once one of
                    // the states above gives it a meaningful color.
                    const bool hidden_marker = !point.always_visible && !selected &&
                        !hovered && !referenced && !creation_preview &&
                        !(point.reference.semantic_key.starts_with("sketch_midpoint:")&&
                            proximity_point_visible(point,transient_context));
                    const bool feature_label = (point.reference.semantic_key == "point" ||
                        point.reference.semantic_key == "container:origin-marker") &&
                        point.display_owner_id == point.reference.owner_id;
                    if (hidden_marker && !feature_label) continue;
                    // A live work-plane preview is one visual object: its
                    // rectangular border and its offset-origin point use the
                    // same cyan preview colour in Plane, Sketch, Extrusion
                    // and Revolution properties. The old purple exception
                    // made the point look unrelated to its plane.
                    // Sketcher points use the same interaction language as
                    // the rest of the Viewer: white while idle and azure
                    // while offered or confirmed (including a drag).
                    // Purple remains reserved for the separate feature and
                    // plane manipulators drawn elsewhere.
                    // State-owned datums keep the presentation of their
                    // authored point type through every persisted parent.
                    std::string parent_marker_key;
                    const auto state_marker_key = kernel::solid_state_source_key(
                        point.reference.semantic_key, parent_marker_key);
                    std::string construction_marker_key;
                    const auto marker_key = kernel::construction_source_key(
                        state_marker_key, construction_marker_key);
                    const QColor marker_color = plane_offset_preview
                        ? interaction::selected
                        : selected
                        ? interaction::selected
                        : hovered ? interaction::hover
                        : (referenced || creation_preview)
                            ? interaction::selected
                        : marker_key=="fem:region:joint" ? theme.foreground
                        : marker_key.starts_with("fem:region:")
                            ? QColor(245,205,80)
                        : (marker_key == "point" || marker_key.starts_with("point:from:")) &&
                            !point.display_owner_id.empty() &&
                            impl_->curve3d_point_owners.contains({point.display_owner_id,point.reference.instance_path})
                            ? theme.foreground
                        : (marker_key.starts_with("projection:point:")||marker_key.starts_with("projection:display-point:"))
                            ? theme.foreground
                        : marker_key ==
                                "external_point:sketch_origin"
                            ? QColor(0, 0, 0)
                        : marker_key.starts_with("point:")
                            ? marker_key.starts_with("point:from:")||impl_->passive_sketch_axis_point(point)
                                ? interaction::axis : theme.foreground
                        : marker_key.starts_with(
                                "corner_radius_handle:")
                            ? QColor(255, 255, 255)
                        : marker_key == "point" || marker_key == "container:origin-marker" ||
                            marker_key == "axis:start" || marker_key == "axis:end" ||
                            (marker_key.starts_with("sweep:path-point:") || marker_key.starts_with("profile:path-point:") || marker_key.starts_with("axis:point:") || marker_key.starts_with("helical:axis-point:"))
                            ? interaction::axis
                            : QColor(0, 0, 0);
                    painter.setPen(QPen(marker_color, 1.0));
                    painter.setBrush(marker_color);
                    const QPointF center = project(point.position);
                    // While Plane Properties owns this exact position, its
                    // purple drag handle replaces (rather than overlays) the
                    // normal cyan plane marker. The persisted point remains
                    // in viewer data and returns immediately when the dialog
                    // closes, preserving ordinary View-only editing.
                    if (!hidden_marker && !replaced_by_active_point_manipulator) {
                        if (impl_->active_sketch_geometry(point.reference) &&
                            point.reference.semantic_key.starts_with("point:") &&
                            !point.reference.semantic_key.starts_with("point:from:"))
                            ++painted_active_sketch_points;
                        const bool active=impl_->active_sketch_geometry(point.reference);
                        const bool pole=active&&impl_->control_points.contains(point.reference.semantic_key);
                        const bool fit=active&&impl_->fit_points.contains(point.reference.semantic_key);
                        if(pole)pole_centers[point.reference.semantic_key]=center;
                        if(ordinary_sketch_point)ordinary_sketch_markers.push_back(center);
                        else if((pole||fit)&&!impl_->tangent_contacts.contains(point.reference.semantic_key)&&
                                !selected&&!hovered&&!referenced&&!creation_preview) {
                            draw_circular_marker(painter,center,QColor("#ed922d"));
                        } else draw_circular_marker(painter, center, marker_color);
                    }
                    if (!point.label.empty()) {
                        painter.setPen(QPen(replaced_by_active_point_manipulator
                                ? QColor("#D05CFF")
                                : marker_color,
                            1.0));
                        painter.drawText(center + QPointF(8.0, -6.0),
                                         QString::fromStdString(point.label));
                    }
                }
            }
        }
        if(!pole_centers.empty()) {
            painter.save();
            painter.setPen(QPen(QColor("#71afdb"),1.,Qt::DashLine));
            const auto selected=sketch_selection();
            for(const auto& control:impl_->control_polygons) {
                const auto& polygon=control.points;
                if(control.curve!=impl_->editing_polygon&&!std::ranges::any_of(selected,[&](const auto& item) {
                    return impl_->active_sketch_geometry(item)&&(item.semantic_key==control.curve||
                        std::ranges::find(polygon,item.semantic_key)!=polygon.end());
                }))continue;
                for(std::size_t i=1;i<polygon.size();++i) {
                    const auto a=pole_centers.find(polygon[i-1]),b=pole_centers.find(polygon[i]);
                    if(a==pole_centers.end()||b==pole_centers.end())continue;
                    QLineF segment(a->second,b->second);
                    const auto len=segment.length();
                    if(len>13.)painter.drawLine(segment.pointAt(6./len),segment.pointAt(1.-6./len));
                }
            }
            painter.restore();
        }
        if(impl_->tangent) {
            const auto grips=tangent_grip_positions();
            painter.save();
            painter.setPen(QPen(QColor("#71afdb"),1.5,Qt::DashLine));
            if(grips[0]&&grips[1])painter.drawLine(*grips[0],*grips[1]);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor("#b779e9"));
            for(const auto& p:grips)if(p)
                painter.drawPolygon(QPolygonF{*p+QPointF(-6,0),*p+QPointF(0,-6),*p+QPointF(6,0),*p+QPointF(0,6)});
            painter.restore();
        }
        if (property("paintedActiveSketchPointCount").toULongLong() !=
            painted_active_sketch_points)
            setProperty("paintedActiveSketchPointCount",
                painted_active_sketch_points);
        if (!impl_->active_sketch_owner_id.empty()) draw_origin_points();
        // Face reference inspection uses the shared face overlays below.
        // Edge, point and datum-plane inspection keep their existing paths.
        // Relation participants come directly from the persisted Sketch marker.
        auto relation_keys=impl_->sketch_relation_highlights;
        QColor relation_color=interaction::hover;
        if (highlighted && highlighted->kind==CandidateKind::SketchConstraint &&
            highlighted->geometry_index<impl_->mesh.constraint_markers.size()) {
            relation_keys.clear();
            const auto& marker=impl_->mesh.constraint_markers[highlighted->geometry_index];
            for (const auto& semantic : marker.participant_semantic_keys)
                relation_keys.insert(EdgeKey{marker.reference.owner_id,semantic,marker.reference.instance_path});
            if (impl_->confirmed_candidate) relation_color=interaction::selected;
        }
        if (highlighted && highlighted->kind==CandidateKind::Dimension) {
            const auto index=highlighted->geometry_index;
            const auto* dimension=index<impl_->mesh.dimensions.size()
                ? &impl_->mesh.dimensions[index]
                : index-impl_->mesh.dimensions.size()<impl_->transient_dimensions.size()
                    ? &impl_->transient_dimensions[index-impl_->mesh.dimensions.size()]
                    : nullptr;
            if (dimension) {
                relation_keys.clear();
                for (const auto& semantic : dimension->participant_semantic_keys)
                    relation_keys.insert({dimension->reference.owner_id,semantic,
                        dimension->reference.instance_path});
                if (impl_->confirmed_candidate) relation_color=interaction::selected;
            }
        }
        painter.save();
        painter.setPen(QPen(relation_color,2.4));painter.setBrush(relation_color);
        if(!relation_keys.empty()) {
        for (const auto& edge : impl_->mesh.edges) if (relation_keys.contains(edge_key(edge.reference)))
            for (std::size_t i=1;i<edge.points.size();++i)
                draw_reference_segment(project(edge.points[i-1]),project(edge.points[i]),relation_color,2.4);
        for (const auto& axis : impl_->mesh.axes) if (relation_keys.contains(EdgeKey{axis.reference.owner_id,axis.reference.semantic_key,axis.reference.instance_path})) {
            const double half=axis.display_length*0.5;
            draw_reference_segment(project({axis.point.x-axis.direction.x*half,axis.point.y-axis.direction.y*half,axis.point.z-axis.direction.z*half}),
                project({axis.point.x+axis.direction.x*half,axis.point.y+axis.direction.y*half,axis.point.z+axis.direction.z*half}),relation_color,2.4);
        }
        for (const auto& point : impl_->mesh.points) if (relation_keys.contains(EdgeKey{
                point.reference.owner_id,point.reference.semantic_key,point.reference.instance_path}))
            painter.drawEllipse(project(point.position),4.5,4.5);
        }
        painter.restore();
        // Confirmed wires and dimension inspection use one screen-space
        // presentation, including portions inside the solid. Picking still
        // consumes the unchanged common candidate stream.
        painter.save();painter.setPen(QPen(interaction::selected,1.5,
            Qt::SolidLine,Qt::FlatCap));painter.setBrush(Qt::NoBrush);
        std::size_t selected_wire_segments=0;
        std::vector<QLineF> selected_wire_lines;
        const auto draw_selected_wire = [&](const zima::kernel::ViewerEdge& edge) {
            for (std::size_t i = 1; i < edge.points.size(); ++i) {
                const QLineF line(project(edge.points[i-1]),project(edge.points[i]));
                if(line.length()>1e-6){selected_wire_lines.push_back(line);++selected_wire_segments;}
            }
        };
        paint_phase("base annotation layer");
        const auto* treatment_wire = exact_edge_treatment_wire(impl_->confirmed_candidate);
        // Display-mesh selection is already recolored by draw_lines(). Do not
        // project and repaint it as a second, thicker screen-space wire.
        // Edge-treatment boundaries have a separate semantic wire, so retain
        // that presentation just as for hover and original-reference inspection.
        if (treatment_wire&&!source_wire_visible&&impl_->geometry_editing_presentation) {
            for (const auto index : *treatment_wire)
                if (index < impl_->mesh.edges.size())
                    draw_selected_wire(impl_->mesh.edges[index]);
        }
        if(!selected_wire_lines.empty())painter.drawLines(selected_wire_lines.data(),
            static_cast<int>(selected_wire_lines.size()));
        painter.restore();
        paint_phase("confirmed display wire");
        if(profile_paint)std::fprintf(stderr,"View selected wire segments=%zu paint_state_pairs=1\n",selected_wire_segments);
        for (const auto& edge : confirmed_component_wire())
            for (std::size_t i=1;i<edge.points.size();++i)
                draw_reference_segment(project(edge.points[i-1]),project(edge.points[i]),
                    interaction::selected,1.5);
        const auto draw_dashed_sketch_selection = [&](const kernel::ViewerEdge& edge,const QColor& color) {
            painter.save();
            QPen pen(color,1.5,Qt::CustomDashLine,Qt::FlatCap);
            pen.setDashPattern(edge.dash_dot
                ? QList<qreal>{9.0,4.0,2.0,4.0}
                : QList<qreal>{10.0,7.0});
            painter.setPen(pen);painter.setBrush(Qt::NoBrush);
            if(edge.infinite&&edge.points.size()>=2) {
                painter.drawLine(screen_infinite_line(
                    project(edge.points.front()),project(edge.points.back())));
            } else if(!edge.points.empty()) {
                const auto overhang=edge.construction
                    ?kernel::axis_curve_overhang(edge):std::nullopt;
                QPainterPath path(project(overhang?(*overhang)[0]:edge.points.front()));
                if(overhang)path.lineTo(project(edge.points.front()));
                for(std::size_t index=1;index<edge.points.size();++index)
                    path.lineTo(project(edge.points[index]));
                if(overhang)path.lineTo(project((*overhang)[1]));
                painter.drawPath(path);
            }
            painter.restore();
        };
        if (highlighted) {
            const QColor color = impl_->confirmed_candidate
                ? interaction::selected : interaction::hover;
            const double wire_width = sketch_geometry_visible && impl_->confirmed_candidate
                ? interaction::selected_wire_width : 1.5;
            std::set<std::string> selected_sketch_owners;
            if(highlighted->kind==CandidateKind::Container)for(const auto& edge:impl_->mesh.edges) {
                const auto& key=edge.reference.semantic_key;
                if(edge.reference.instance_path==highlighted->instance_path&&
                    (edge.reference.owner_id==highlighted->owner_id||edge.display_owner_id==highlighted->owner_id)&&
                    (key.starts_with("segment:")||key.starts_with("circle:")||key.starts_with("arc:")||key.starts_with("ellipse:")||key.starts_with("elliptical_arc:")||key.starts_with("bspline:")||key.starts_with("text:")))
                    selected_sketch_owners.insert(edge.reference.owner_id);
            }
            const bool sketch_container = !selected_sketch_owners.empty() || (
                highlighted->kind == CandidateKind::Container &&
                highlighted->semantic_key == "sketch");
            if(sketch_container)selected_sketch_owners.insert(highlighted->owner_id);
            // Datum planes are selected through their two hidden picking
            // triangles, but hover/confirmation must present the semantic
            // plane as its rectangular border. Never expose the triangulated
            // picking surface (including its diagonal) as the highlighted
            // geometry. This applies equally to Origin planes and standalone
            // Plane construction containers.
            const bool datum_plane = highlighted->kind == CandidateKind::Plane &&
                (highlighted->semantic_key.starts_with("origin:plane:") ||
                 highlighted->semantic_key == "plane");
            if (datum_plane) {
                const auto edge = std::find_if(impl_->mesh.edges.begin(),
                    impl_->mesh.edges.end(), [&](const auto& candidate) {
                        return candidate.reference.owner_id == highlighted->owner_id &&
                            (candidate.reference.semantic_key == highlighted->semantic_key ||
                             (highlighted->semantic_key == "plane" &&
                              candidate.reference.semantic_key == "border")) &&
                            candidate.reference.instance_path == highlighted->instance_path;
                    });
                if (edge != impl_->mesh.edges.end() && edge->points.size() > 1) {
                    const std::size_t corner_count = edge->points.size() - 1;
                    zima::kernel::Vec3 center;
                    for (std::size_t index = 0; index < corner_count; ++index) {
                        center.x += edge->points[index].x;
                        center.y += edge->points[index].y;
                        center.z += edge->points[index].z;
                    }
                    center.x /= corner_count; center.y /= corner_count;
                    center.z /= corner_count;
                    const double plane_scale = is_screen_constant_plane(
                        edge->reference.semantic_key) ? reference_scale : 1.0;
                    const auto display_point = [&](const auto& point) {
                        return zima::kernel::Vec3{
                            center.x + (point.x - center.x) * plane_scale,
                            center.y + (point.y - center.y) * plane_scale,
                            center.z + (point.z - center.z) * plane_scale};
                    };
                    for (std::size_t index = 1; index < edge->points.size(); ++index) {
                        draw_reference_segment(project(display_point(edge->points[index - 1])),
                            project(display_point(edge->points[index])), color, wire_width);
                    }
                }
            }
            if (sketch_container) {
                // The whole Sketch is the exact ordinary-mode candidate.
                // Highlight its persisted ZIMA curves together, while
                // active Sketcher still highlights individual entities via
                // SketchSegment/SketchCurve candidates.
                painter.setPen(QPen(color, wire_width, Qt::SolidLine, Qt::RoundCap));
                painter.setBrush(color);
                if(!authored_preview)for (const auto& edge : impl_->mesh.edges) {
                    if (!selected_sketch_owners.contains(edge.reference.owner_id) ||
                        edge.reference.instance_path !=
                            highlighted->instance_path || edge.construction) continue;
                    const auto& key = edge.reference.semantic_key;
                    if (!key.starts_with("segment:") &&
                        !key.starts_with("circle:") &&
                        !key.starts_with("arc:") &&
                        !key.starts_with("corner_radius:") &&
                        !key.starts_with("ellipse:") &&
                        !key.starts_with("elliptical_arc:") &&
                        !key.starts_with("bspline:") &&
                        !key.starts_with("text:")) continue;
                    for (std::size_t index = 1; index < edge.points.size(); ++index) {
                        painter.drawLine(project(edge.points[index - 1]),
                                         project(edge.points[index]));
                    }
                }
                for (const auto& point : impl_->mesh.points) {
                    if (selected_sketch_owners.contains(point.reference.owner_id) &&
                        point.reference.instance_path ==
                            highlighted->instance_path &&
                        (point.reference.semantic_key.starts_with("point:") ||
                         point.reference.semantic_key ==
                            "sketch:origin-marker")) {
                        if (!origin_reference_visible(point.reference)) continue;
                        draw_circular_marker(
                            painter, project(point.position), color);
                    }
                }
            }
            if (highlighted->kind == CandidateKind::Container) {
                for (const auto& point : impl_->mesh.points) {
                    if (point.reference.semantic_key !=
                            "container:origin-marker" ||
                        point.reference.owner_id != highlighted->owner_id ||
                        point.reference.instance_path !=
                            highlighted->instance_path) continue;
                    if (!origin_reference_visible(point.reference)) continue;
                    painter.setPen(QPen(color, 1.0));
                    painter.setBrush(color);
                    draw_circular_marker(painter, project(point.position), color);
                }
            }
            auto face_overlays=inspected_faces;
            if(candidate_uses_face_boundary_overlay(*highlighted) &&
                std::none_of(face_overlays.begin(),face_overlays.end(),[&](const auto& face){
                    return face.owner_id==highlighted->owner_id && face.semantic_key==highlighted->semantic_key && face.instance_path==highlighted->instance_path;}))
                face_overlays.push_back(*highlighted);
            for(const auto& face_overlay:face_overlays) {
                const auto highlighted=std::optional<ViewerCandidate>(face_overlay);
                const bool inspected=std::any_of(inspected_faces.begin(),inspected_faces.end(),[&](const auto& face){
                    return face.owner_id==face_overlay.owner_id && face.semantic_key==face_overlay.semantic_key && face.instance_path==face_overlay.instance_path;});
                painter.setPen(QPen(inspected?interaction::selected:color,1.0));
                painter.setBrush(Qt::NoBrush);
                const bool original = highlighted->geometry ==
                    CandidateGeometry::OriginalReference;
                const auto& vertices = original
                    ? impl_->mesh.original_references.vertices : impl_->mesh.vertices;
                const auto& triangles = original
                    ? impl_->mesh.original_references.triangles : impl_->mesh.triangles;
                const auto& triangle_references = original
                    ? impl_->mesh.original_references.triangle_references
                    : impl_->mesh.triangle_references;
                using RoundedPoint = std::array<long long, 3>;
                using BoundaryKey = std::tuple<std::string, RoundedPoint, RoundedPoint>;
                const auto cache_key=std::tuple{highlighted->geometry,highlighted->kind,
                    EdgeKey{highlighted->owner_id,highlighted->semantic_key,highlighted->instance_path}};
                auto cached=impl_->face_boundaries.find(cache_key);
                if(cached==impl_->face_boundaries.end()) {
                // Adjacency is model data; only silhouette visibility changes
                // with the camera. Bound retained hover packets to 32 faces.
                if(impl_->face_boundaries.size()>=32)impl_->face_boundaries.clear();
                std::map<BoundaryKey, Impl::FaceBoundarySegment> boundary;
                const auto rounded = [](const zima::kernel::Vec3& point) {
                    constexpr double scale = 1.0e7;
                    return RoundedPoint{
                        std::llround(point.x * scale),
                        std::llround(point.y * scale),
                        std::llround(point.z * scale)};
                };
                const auto& face_triangles=original?impl_->original_face_triangles:impl_->display_face_triangles;
                const auto selected=face_triangles.lookup(std::get<2>(cache_key));
                const auto* triangle_slots=highlighted->kind==CandidateKind::Face&&selected.size()?&selected:nullptr;
                const auto count=highlighted->kind==CandidateKind::Face?(triangle_slots?triangle_slots->size():0):triangle_references.size();
                for (std::size_t slot=0;slot<count;++slot) {
                    const auto triangle=triangle_slots?(*triangle_slots)[slot]:slot;
                    const auto& reference = triangle_references[triangle];
                    // Datum and work planes have their own screen-constant
                    // rectangular highlight above. Feeding their persisted
                    // model-space picking triangles into this generic
                    // Container/Face boundary pass draws a second tiny
                    // unscaled rectangle (the "ghost Origin" in 01.png).
                    // Picking triangles remain intact; only this duplicate
                    // presentation path is suppressed.
                    if (reference.semantic_key == "plane" ||
                        reference.semantic_key.starts_with("origin:plane:")) {
                        continue;
                    }
                    const bool matches = highlighted->kind == CandidateKind::Occurrence
                        ? reference.instance_path.starts_with(highlighted->instance_path)
                        : highlighted->kind == CandidateKind::Container
                            ? reference.owner_id == highlighted->owner_id ||
                                ((highlighted->semantic_key == "plane" ||
                                  highlighted->semantic_key == "axis") &&
                                 reference.owner_id ==
                                    highlighted->owner_id + ":entity")
                            : reference.owner_id == highlighted->owner_id &&
                              reference.semantic_key == highlighted->semantic_key;
                    if (!matches || (highlighted->kind != CandidateKind::Occurrence &&
                        reference.instance_path != highlighted->instance_path) ||
                        triangle * 3 + 2 >= triangles.size()) continue;
                    const auto first = triangles[triangle * 3];
                    const auto second = triangles[triangle * 3 + 1];
                    const auto third = triangles[triangle * 3 + 2];
                    if (first >= vertices.size() || second >= vertices.size() ||
                        third >= vertices.size()) continue;
                    const std::array indices{first, second, third};
                    const auto& pa = vertices[first];
                    const auto& pb = vertices[second];
                    const auto& pc = vertices[third];
                    QVector3D triangle_normal = QVector3D::crossProduct(
                        QVector3D(pb.x - pa.x, pb.y - pa.y, pb.z - pa.z),
                        QVector3D(pc.x - pa.x, pc.y - pa.y, pc.z - pa.z));
                    if (triangle_normal.lengthSquared() > 1.0e-12F) {
                        triangle_normal.normalize();
                    }
                    for (std::size_t side = 0; side < 3; ++side) {
                        const auto& a = vertices[indices[side]];
                        const auto& b = vertices[indices[(side + 1) % 3]];
                        auto key_a = rounded(a);
                        auto key_b = rounded(b);
                        if (key_b < key_a) std::swap(key_a, key_b);
                        // Count tessellation edges inside one semantic face,
                        // not across the whole Container. A real Box edge is
                        // shared by two different faces and must remain in
                        // the container/body outline; only a triangle
                        // diagonal repeated inside the same face disappears.
                        auto& segment = boundary[{
                            reference.semantic_key, key_a, key_b}];
                        if (segment.uses == 0) {
                            segment.first = a;
                            segment.second = b;
                        }
                        if (segment.uses < segment.normals.size()) {
                            segment.normals[segment.uses] = triangle_normal;
                        }
                        ++segment.uses;
                    }
                }
                std::vector<Impl::FaceBoundarySegment> segments;segments.reserve(boundary.size());
                for(const auto& [key,segment]:boundary)segments.push_back(segment);
                cached=impl_->face_boundaries.emplace(cache_key,std::move(segments)).first;
                }
                // Highlight the semantic face boundary and its current-view
                // silhouette, never the complete OCCT triangulation. A
                // closed curved face such as a Sphere has no boundary at
                // all, so without the silhouette the picker did find the
                // Container but produced no visible green feedback.
                const QVector3D view_direction = impl_->orientation.inverted()
                    .rotatedVector(QVector3D(0.0F, 0.0F, 1.0F));
                for (const auto& segment : cached->second) {
                    QVector3D second_normal = segment.normals[1];
                    if (QVector3D::dotProduct(
                            segment.normals[0], second_normal) < 0.0F) {
                        second_normal = -second_normal;
                    }
                    const bool silhouette = segment.uses == 2 &&
                        (QVector3D::dotProduct(segment.normals[0], view_direction) >= 0.0F) !=
                        (QVector3D::dotProduct(second_normal, view_direction) >= 0.0F);
                    if (segment.uses == 1 || silhouette) {
                        painter.drawLine(project(segment.first),
                                         project(segment.second));
                    }
                }
            }
            const auto& selectable_edges =
                highlighted->geometry == CandidateGeometry::OriginalReference
                    ? impl_->mesh.original_references.edges : impl_->mesh.edges;
            const auto& selectable_points =
                highlighted->geometry == CandidateGeometry::OriginalReference
                    ? impl_->mesh.original_references.points : impl_->mesh.points;
            const auto& selectable_axes =
                highlighted->geometry == CandidateGeometry::OriginalReference
                    ? impl_->mesh.original_references.axes : impl_->mesh.axes;
            const bool selectable_wire = (highlighted->kind == CandidateKind::Edge ||
                 highlighted->kind == CandidateKind::SketchSegment ||
                 highlighted->kind == CandidateKind::SketchCurve ||
                 highlighted->kind == CandidateKind::SketchText ||
                 highlighted->kind == CandidateKind::Symbol ||
                 (highlighted->kind == CandidateKind::SketchExternalReference &&
                  (highlighted->semantic_key.starts_with("external_edge:") ||
                   highlighted->semantic_key.starts_with("external_axis:") ||
                   highlighted->semantic_key.starts_with("external_face:"))) ||
                 highlighted->kind == CandidateKind::SketchTrimPiece) &&
                highlighted->geometry_index < selectable_edges.size() &&
                (!impl_->passive_sketch_axis(selectable_edges[highlighted->geometry_index])||
                    impl_->sketch_axis_visible(selectable_edges[highlighted->geometry_index]));
            const bool late_dashed_sketch_wire = selectable_wire && sketch_geometry_visible &&
                is_sketch_wire_edge(selectable_edges[highlighted->geometry_index]) &&
                (selectable_edges[highlighted->geometry_index].construction ||
                 selectable_edges[highlighted->geometry_index].dash_dot) &&
                !selectable_edges[highlighted->geometry_index].filled_text;
            if (highlighted->semantic_key.starts_with(kernel::placement_route_prefix)) {
                const auto pieces=kernel::placement_route_pieces(selectable_edges,highlighted->owner_id,
                    highlighted->semantic_key,highlighted->instance_path);
                for (const auto& piece:pieces)
                    for (std::size_t index=1;index<piece.edge->points.size();++index)
                        draw_reference_segment(project(piece.edge->points[index-1]),
                            project(piece.edge->points[index]), color, wire_width);
            } else if (late_dashed_sketch_wire) {
                // Origin axes and their arrowheads are painted after the main
                // styled Sketch pass. Repaint only the selected/hovered dashed
                // wire in the final layer, retaining its exact dash rhythm.
                const auto& edge=selectable_edges[highlighted->geometry_index];
                draw_dashed_sketch_selection(edge,color);
            } else if (selectable_wire) {
                painter.setPen(QPen(color, wire_width, Qt::SolidLine, Qt::RoundCap));
                if (highlighted->kind == CandidateKind::SketchText || highlighted->kind == CandidateKind::Symbol ||
                    (highlighted->kind == CandidateKind::SketchExternalReference &&
                     highlighted->semantic_key.starts_with("external_face:"))) {
                    for (const auto& edge : selectable_edges) {
                        if (edge.reference.owner_id != highlighted->owner_id ||
                            edge.reference.semantic_key != highlighted->semantic_key ||
                            edge.reference.instance_path != highlighted->instance_path) continue;
                        for (std::size_t index = 1; index < edge.points.size(); ++index) {
                            painter.drawLine(project(edge.points[index - 1]),
                                             project(edge.points[index]));
                        }
                    }
                } else {
                    const auto& edge = selectable_edges[highlighted->geometry_index];
                    for (std::size_t index = 1; index < edge.points.size(); ++index) {
                        painter.drawLine(project(edge.points[index - 1]),
                                         project(edge.points[index]));
                    }
                }
                if(highlighted->kind==CandidateKind::SketchText) {
                    painter.setPen(QPen(color,2.0));painter.setBrush(color);
                    for(const auto& point:selectable_points)
                        if(point.reference.owner_id==highlighted->owner_id&&point.reference.instance_path==highlighted->instance_path&&
                           point.sketch_text_key==highlighted->semantic_key)
                            painter.drawEllipse(project(point.position),5.0,5.0);
                }
            } else if ((highlighted->kind == CandidateKind::Vertex ||
                        highlighted->kind == CandidateKind::SketchPoint ||
                        (highlighted->kind == CandidateKind::SketchExternalReference &&
                         highlighted->semantic_key.starts_with("external_point:"))) &&
                       highlighted->geometry_index < selectable_points.size() &&
                       impl_->helper_point_visible(selectable_points[highlighted->geometry_index],true)) {
                const auto center=project(
                    selectable_points[highlighted->geometry_index].position);
                if(highlighted->kind==CandidateKind::SketchExternalReference)
                    draw_external_reference_cross(painter,center,color,5.75,2.3);
                else draw_circular_marker(painter,center,color,5.0);
            }
            // A constraint marker is an independently selectable record.
            // Selecting it colours only its glyph (drawn above); participant
            // geometry must not look selected or join the deletion target.
            // A Dimension is an independent selectable annotation. Its own
            // witness/main/leader lines and text are recoloured in the
            // dimension pass above; recolouring participant geometry here
            // made one LMB confirmation appear to select both the dimension
            // and its measured segment/points, and made RMB ownership
            // ambiguous.
            // Whole-Origin hover/selection is already handled by the main
            // plane/axis overlay loops above. Redrawing the same geometry a
            // second time here produced two differently antialiased copies
            // that appeared to pulse between sizes while zooming/picking.
        }
        // Point markers are the final reference layer.  Python recolours the
        // marker itself on hover/selection; drawing a later highlight on top
        // made the black Origin centre disappear at the axis intersection.
        if (impl_->show_origins || points_selectable ||
            impl_->editing_origin_visible) {
            for(const auto index:visible_origin_points) {
                const auto& point=impl_->mesh.points[index];
                QColor marker_color=impl_->origin_point_color(point);
                bool exact_highlight = highlighted &&
                    highlighted->owner_id == point.reference.owner_id &&
                    highlighted->instance_path == point.reference.instance_path &&
                    ((highlighted->kind == CandidateKind::Vertex &&
                      highlighted->semantic_key == point.reference.semantic_key) ||
                     (highlighted->kind == CandidateKind::Container &&
                      highlighted->semantic_key == "origin"));
                if (!exact_highlight && highlighted &&
                    highlighted->kind == CandidateKind::Container &&
                    highlighted->semantic_key == "point") {
                    const auto& highlighted_points = highlighted->geometry ==
                            CandidateGeometry::OriginalReference
                        ? impl_->mesh.original_references.points
                        : impl_->mesh.points;
                    if (highlighted->geometry_index < highlighted_points.size()) {
                        exact_highlight = QLineF(project(point.position), project(
                            highlighted_points[highlighted->geometry_index].position))
                                .length() <= 1.0;
                    }
                }
                if (exact_highlight) {
                    marker_color = impl_->confirmed_candidate
                        ? interaction::selected : interaction::hover;
                }
                const QPointF center = project(point.position);
                draw_circular_marker(painter, center, marker_color);
                if (!point.label.empty()) {
                    painter.setPen(QPen(marker_color, 1.0));
                    painter.drawText(center + QPointF(8.5, -6.5),
                        QString::fromStdString(point.label));
                }
            }
        }
        // Whole-Sketch point feedback must also remain visible where a real
        // native point coincides with a Body or document Origin marker.
        for(const auto& center:ordinary_sketch_markers)
            draw_circular_marker(painter,center,interaction::selected);
        if(impl_->command_snap_points_visible)for(const auto& point:impl_->command_snap_points) {
            const auto hovered=hovered_candidate();
            const bool hover=hovered && hovered->owner_id==point.reference.owner_id &&
                hovered->semantic_key==point.reference.semantic_key && hovered->instance_path==point.reference.instance_path;
            const auto color=impl_->command_snap_point_colors.find(
                {point.reference.owner_id,point.reference.semantic_key,point.reference.instance_path});
            // Explicit command states (including white) retain contrast under
            // a live theme change. Ordinary snap-point styling is unchanged.
            if(color!=impl_->command_snap_point_colors.end())
                draw_circular_marker(painter,project(point.position),theme.foreground,7.0);
            draw_circular_marker(painter,project(point.position),hover?interaction::hover:
                color!=impl_->command_snap_point_colors.end()?color->second:
                point.construction?interaction::selected:theme.foreground,6.0);
        }
        paint_motion_control(painter);
        if(const auto point=placement_origin_handle_position())
            draw_circular_marker(painter,*point,QColor("#D05CFF"),6.0);
        if (impl_->component_origin_handle) {
            const auto& key = *impl_->component_origin_handle;
            for (const auto& point : impl_->mesh.points) {
                if (point.reference.owner_id != key.owner_id ||
                    point.reference.semantic_key != key.semantic_key ||
                    point.reference.instance_path != key.instance_path) continue;
                if (!origin_reference_visible(point.reference)) continue;
                painter.setPen(QPen(QColor("#D05CFF"),1.5));
                for(const auto& [a,b]:impl_->component_origin_guides)painter.drawLine(project(a),project(b));
                draw_circular_marker(painter,project(point.position),QColor("#D05CFF"),6.0);
                if(!impl_->component_origin_value_label.empty()) {
                    painter.setPen(theme.foreground);
                    painter.drawText(project(point.position)+QPointF(10,-10),QString::fromStdString(impl_->component_origin_value_label));
                }
                break;
            }
        }
        painter.setPen(QPen(interaction::selected, interaction::selected_wire_width,
                            Qt::SolidLine, Qt::RoundCap));
        painter.setBrush(interaction::selected);
        for (const auto& selected : impl_->sketch_box_selected_candidates) {
            if ((selected.kind == CandidateKind::SketchSegment ||
                 selected.kind == CandidateKind::SketchCurve ||
                 selected.kind == CandidateKind::SketchText ||
                 (selected.kind == CandidateKind::SketchExternalReference &&
                  !selected.semantic_key.starts_with("external_point:"))) &&
                selected.geometry_index < impl_->mesh.edges.size()) {
                if(selected.kind==CandidateKind::SketchText) {
                    for(const auto& point:impl_->mesh.points)
                        if(point.reference.owner_id==selected.owner_id&&point.reference.instance_path==selected.instance_path&&point.sketch_text_key==selected.semantic_key)
                            painter.drawEllipse(project(point.position),5.0,5.0);
                }
                const auto& edge = impl_->mesh.edges[selected.geometry_index];
                // Role changes restore even a single curve through the box-selection path.
                // Keep one continuous dash pattern along the complete selected curve.
                if (sketch_geometry_visible && is_sketch_wire_edge(edge) &&
                    (edge.construction || edge.dash_dot) && !edge.filled_text) {
                    draw_dashed_sketch_selection(edge,interaction::selected);
                    continue;
                }
                for (std::size_t index = 1; index < edge.points.size(); ++index) {
                    draw_reference_segment(project(edge.points[index - 1]),
                        project(edge.points[index]), interaction::selected, 2.0);
                }
            } else if ((selected.kind == CandidateKind::SketchPoint ||
                        (selected.kind == CandidateKind::SketchExternalReference &&
                         selected.semantic_key.starts_with("external_point:"))) &&
                       selected.geometry_index < impl_->mesh.points.size()) {
                const auto center=project(
                    impl_->mesh.points[selected.geometry_index].position);
                if(selected.kind==CandidateKind::SketchExternalReference)
                    draw_external_reference_cross(painter,center,
                        interaction::selected,5.75,2.3);
                else draw_circular_marker(painter,center,
                    interaction::selected,5.0);
            }
        }
        if (impl_->sketch_box_start && impl_->sketch_box_end) {
            const QRectF box = QRectF(*impl_->sketch_box_start,
                                      *impl_->sketch_box_end).normalized();
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(67, 185, 255, 35));
            painter.drawPolygon(QPolygonF{box.topLeft(), box.topRight(),
                                          box.bottomRight(), box.bottomLeft()});
            const QColor border("#43B9FF");
            draw_reference_segment(box.topLeft(), box.topRight(), border, 1.0);
            draw_reference_segment(box.topRight(), box.bottomRight(), border, 1.0);
            draw_reference_segment(box.bottomRight(), box.bottomLeft(), border, 1.0);
            draw_reference_segment(box.bottomLeft(), box.topLeft(), border, 1.0);
        }
        // Editor-only repeat regions are the topmost wire, including over text
        // and constraint labels. They never become printable template geometry.
        for(const auto index:impl_->subsets.repeat_regions) {
            const auto& edge=impl_->mesh.edges[index];
            QColor color("#D580FF");
            if(impl_->confirmed_candidate&&candidate_recolors_wire_edge(*impl_->confirmed_candidate,edge))color=interaction::selected;
            else if(hovered_candidate()&&candidate_recolors_wire_edge(*hovered_candidate(),edge))color=interaction::hover;
            painter.setPen(QPen(color,2.0));painter.setBrush(Qt::NoBrush);
            for(std::size_t i=1;i<edge.points.size();++i)painter.drawLine(project(edge.points[i-1]),project(edge.points[i]));
        }
        paint_dimension_text_layer(painter,dimension_texts,.5*logicalDpiX()/25.4,
            [&](QPainter& text_painter,const QPainterPath& mask) {
                text_painter.setClipPath(mask,Qt::IntersectClip);
                // Match the exact OpenGL background bands, including high-DPI rounding.
                for(int band=0;band<background_bands;++band) {
                    const qreal factor=(band+.5)/background_bands;
                    const auto channel=[&](int bottom,int top){return (bottom+(top-bottom)*factor)/255.;};
                    const QColor color=QColor::fromRgbF(channel(theme.bottom.red(),theme.top.red()),channel(theme.bottom.green(),theme.top.green()),channel(theme.bottom.blue(),theme.top.blue()));
                    const int first=framebuffer_height*band/background_bands,last=framebuffer_height*(band+1)/background_bands;
                    text_painter.fillRect(QRectF(0,(framebuffer_height-last)/pixel_ratio,width(),(last-first)/pixel_ratio),color);
                }
                text_painter.setClipping(false);
            });
        for(int i=0;i<3;++i)if(auto point=symbol_handle_position(i))draw_circular_marker(painter,*point,QColor("#D05CFF"));
        // Wire results use per-member ink and the same MPa scale without
        // allocating triangle data. A field with no variation has one colour.
        const bool wire_scale=wire_results&&!impl_->scalar_label.isEmpty()&&impl_->scalar_values.empty();
        const bool flat_scale=wire_scale&&impl_->scalar_maximum==impl_->scalar_minimum;
        const bool has_scale=!impl_->scalar_values.empty()||wire_scale;
        if(has_scale&&!impl_->result_patches.empty()) {
            const auto first=result_mesh_range().first_vertex;
            const auto span=impl_->scalar_maximum-impl_->scalar_minimum;
            painter.save();
            const auto vertex=[&](std::uint32_t n) {
                return project(kernel::dimension_add(impl_->mesh.vertices[first+n],
                    kernel::dimension_scale(impl_->result_displacements[n],impl_->result_factor-1.)));
            };
            // The strongest joint value stays visible where projected faces overlap.
            for(const auto& patch:impl_->result_patches) {
                QPointF triangle[3];
                for(unsigned i=0;i<3;++i)triangle[i]=vertex(patch.nodes[i]);
                const auto color=scalar_field_color(span>0?std::clamp((patch.value-impl_->scalar_minimum)/span,0.,1.):0.);
                painter.setBrush(color);painter.setPen(QPen(color,.7));
                painter.drawPolygon(triangle,3);
            }
            painter.setPen(QPen(QColor(13,25,40,220),1.25,Qt::SolidLine,Qt::RoundCap));
            for(const auto& [a,b]:impl_->result_patch_border)painter.drawLine(vertex(a),vertex(b));
            painter.restore();
        }
        if(has_scale||(wire_results&&!impl_->result_markers.empty())) {
            QRectF panel;
            std::vector<QRectF> result_labels;
            if(has_scale){
                painter.save();painter.setFont(font());
                const int panel_width=std::max(200,painter.fontMetrics().horizontalAdvance(impl_->scalar_label)+24);
                panel=QRectF(width()-panel_width-18,52,panel_width,238);
                painter.fillRect(panel,QColor(25,29,34,235));painter.setPen(Qt::white);
                painter.drawText(panel.adjusted(12,8,-12,-8),Qt::AlignTop|Qt::AlignLeft,impl_->scalar_label);
                const QRectF bar(panel.left()+14,panel.top()+40,20,180);
                QLinearGradient gradient(bar.bottomLeft(),bar.topLeft());
                for(unsigned i=0;i<=4;++i)gradient.setColorAt(i/4.,scalar_field_color(flat_scale?0.:i/4.));
                painter.fillRect(bar,gradient);painter.setBrush(Qt::NoBrush);painter.drawRect(bar);
                for(unsigned i=0;i<=4;++i) {
                    if(flat_scale&&i>0)break;
                    const double t=i/4.;const double y=bar.bottom()-t*bar.height();
                    painter.drawLine(QPointF(bar.right(),y),QPointF(bar.right()+5,y));
                    painter.drawText(QPointF(bar.right()+10,y+4),locale().toString(
                        impl_->scalar_minimum+t*(impl_->scalar_maximum-impl_->scalar_minimum),'g',5));
                }
                painter.restore();
                result_labels.push_back(panel.adjusted(-4,-4,4,4));
            }
            for(const auto& marker:impl_->result_markers) {
                const auto p=kernel::dimension_add(marker.position,kernel::dimension_scale(marker.displacement,impl_->result_factor-1));
                const auto anchor=project(p);
                painter.save();painter.setPen(QPen(theme.foreground,1));
                painter.setBrush(theme.bottom);painter.drawEllipse(anchor,4,4);
                auto label=anchor+QPointF(16,-16);
                const auto text_bounds=painter.fontMetrics().boundingRect(marker.label);
                label.setX(std::clamp(label.x(),8.,std::max(8.,width()-text_bounds.width()-8.)));
                auto box=QRectF(text_bounds).translated(label).adjusted(-3,-3,3,3);
                if(box.intersects(panel))label.setX(std::max(8.,panel.left()-text_bounds.width()-12));
                label.setY(std::clamp(label.y(),double(text_bounds.height()+8),double(std::max(text_bounds.height()+8,height()-60))));
                box=QRectF(text_bounds).translated(label).adjusted(-3,-3,3,3);
                for(unsigned attempt=0;attempt<8&&std::ranges::any_of(result_labels,[&](const auto& used){return box.intersects(used);});++attempt) {
                    label.ry()+=text_bounds.height()+8;box=QRectF(text_bounds).translated(label).adjusted(-3,-3,3,3);
                }
                result_labels.push_back(box);
                painter.drawLine(anchor,label);auto background=theme.bottom;background.setAlpha(220);
                painter.fillRect(box,background);painter.drawText(label,marker.label);painter.restore();
            }
        }
        if(!impl_->scalar_values.empty()&&!impl_->result_caption.isEmpty()) {
            painter.save();painter.setPen(theme.foreground);
            painter.drawText(QRectF(18,height()-52,width()-36,40),Qt::AlignLeft|Qt::AlignBottom,impl_->result_caption);
            painter.restore();
        }
        // Editing handles remain above coincident geometry and point markers.
        paint_output_frame(painter);
        if(impl_->dimension_layout_commit&&impl_->confirmed_candidate&&dimension_layout_editable(*impl_->confirmed_candidate)&&impl_->show_dimensions) {
            for(int i=0;i<3;++i)if(auto point=dimension_handle_position(*impl_->confirmed_candidate,i))draw_circular_marker(painter,*point,QColor("#D05CFF"));
        }
        paint_phase("interaction overlays");
    }
    paint_phase("painter finish");
}

void MeshView::update_candidates(const QPointF& position, bool complete) {
    if (width() <= 0 || height() <= 0) return;
    // Keep an explicitly cycled candidate while the pointer traverses the same
    // ordered hits. A fresh hover may stop after its first visible offer.
    const bool first_only=!(complete||(impl_->candidates_complete&&impl_->active_candidate>0));
    bool completed=true;
    auto next = selection_candidates_at_impl(position,first_only,&completed);
    const bool same_order = next.size() == impl_->candidates.size() &&
        std::equal(next.begin(), next.end(), impl_->candidates.begin(),
            [](const ViewerCandidate& left, const ViewerCandidate& right) {
                return left.kind == right.kind && left.owner_id == right.owner_id &&
                    left.semantic_key == right.semantic_key &&
                    left.instance_path == right.instance_path;
            });
    impl_->candidates = std::move(next);
    impl_->candidates_complete=completed;
    impl_->candidates_position = position;
    impl_->has_candidates_position = true;
    if (!same_order || impl_->active_candidate >= impl_->candidates.size()) {
        impl_->active_candidate = 0;
    }
    update();
}

std::optional<std::pair<zima::kernel::Vec3, zima::kernel::Vec3>>
MeshView::ray_at(const QPointF& position) const {
    if (width() <= 0 || height() <= 0) return std::nullopt;
    const float x = static_cast<float>(2.0 * position.x() / width() - 1.0);
    const float y = static_cast<float>(1.0 - 2.0 * position.y() / height());
    bool invertible = false;
    const QMatrix4x4 inverse =
        (impl_->projection(width(), height()) * impl_->view()).inverted(&invertible);
    if (!invertible) return std::nullopt;
    QVector4D near_point = inverse * QVector4D(x, y, -1.0F, 1.0F);
    QVector4D far_point = inverse * QVector4D(x, y, 1.0F, 1.0F);
    near_point /= near_point.w();
    far_point /= far_point.w();
    const QVector3D direction = (far_point.toVector3D() - near_point.toVector3D()).normalized();
    return std::pair{
        zima::kernel::Vec3{near_point.x(), near_point.y(), near_point.z()},
        zima::kernel::Vec3{direction.x(), direction.y(), direction.z()}};
}

void MeshView::mousePressEvent(QMouseEvent* event) {
    if(event->button()!=Qt::LeftButton)finish_motion_control(true);
    if(event->button()==Qt::LeftButton&&impl_->motion_node_begin) {
        const auto nodes=motion_node_positions();std::size_t closest=nodes.size();double distance=9.;
        for(std::size_t i=0;i<nodes.size();++i)if(nodes[i])if(const double length=QLineF(*nodes[i],event->position()).length();length<distance){closest=i;distance=length;}
        if(closest<nodes.size())if(const auto ray=ray_at(event->position());ray&&impl_->motion_node_begin(closest,ray->first,ray->second)) {
            impl_->motion_control_dragging=true;impl_->motion_control_moved=false;impl_->motion_control_press=event->position();event->accept();update();return;
        }
    }
    if(event->button()==Qt::LeftButton)for(bool center:{true,false})if(const auto point=motion_control_handle_position(center);
        point&&QLineF(*point,event->position()).length()<=9.) {
        const auto ray=ray_at(event->position());
        const auto& begin=center?impl_->motion_center_begin:impl_->motion_control_begin;
        if(ray&&begin&&begin(ray->first,ray->second)) {
            impl_->motion_control_dragging=true;impl_->motion_control_moved=false;impl_->motion_control_press=event->position();
            event->accept();update();return;
        }
    }
    const bool profile_reference_pick=qEnvironmentVariableIsSet("ZIMA_PROFILE_REFERENCE_PICK") &&
        event->button()==Qt::LeftButton;
    QElapsedTimer pick_timer;
    if(profile_reference_pick)pick_timer.start();
    const auto pick_phase=[&](const char* name) {
        if(!profile_reference_pick)return;
        const auto ns=pick_timer.nsecsElapsed();pick_timer.restart();
        if(ns>1000000)std::fprintf(stderr,"Viewer reference press %s: %.3f ms\n",name,ns/1.e6);
    };
    if(event->button()==Qt::LeftButton&&!impl_->result_displacements.empty()&&impl_->result_probe) {
        if(const auto hit=result_hit_at(event->position()))impl_->result_probe(*hit);
        event->accept();return;
    }
    if(event->button()==Qt::LeftButton&&impl_->symbol_handle_move&&impl_->symbol_handles) {
        int closest=-1;double distance=6.;for(int i=0;i<3;++i)if(auto p=symbol_handle_position(i)){const double d=QLineF(*p,event->position()).length();if(d<=distance){distance=d;closest=i;}}
        for(int i=closest;i>=0;) {
            const auto handles=impl_->symbol_handles();if(!handles)break;
            const auto a=symbol_handle_annotation();if(!a)break;
            if(i==0){impl_->symbol_handle_move(handles->id,0,handles->contact,a->shelf_length);impl_->symbol_contact_drag=true;impl_->symbol_contact_moved=false;impl_->symbol_contact_drag_start=event->position();}
            else {
                const auto camera=impl_->view().inverted();const auto r=camera.mapVector(QVector3D(1,0,0)).normalized(),u=camera.mapVector(QVector3D(0,1,0)).normalized();
                const kernel::Vec3 right{r.x(),r.y(),r.z()},up{u.x(),u.y(),u.z()};const bool left=kernel::dimension_dot(kernel::dimension_sub(a->contact,a->grip),right)<=0;
                const auto point=kernel::annotation_handles(*a,right,up,left,true,true)[i];
                impl_->symbol_drag=Impl::SymbolDrag{handles->id,*a,right,up,kernel::dimension_cross(right,up),point,left,i};
            }
            event->accept();return;
        }
    }
    if(event->button()==Qt::RightButton&&impl_->layout_drag&&(event->buttons()&Qt::LeftButton)) {
        auto& drag=*impl_->layout_drag;kernel::cycle_dimension_presentation(drag.initial,drag.source.kind);
        drag.current.arrows_reversed=drag.initial.arrows_reversed;
        drag.current.radius_center_line_hidden=drag.initial.radius_center_line_hidden;drag.moved=true;
        auto shown=kernel::layout_dimension(drag.source,drag.bounds,drag.current);const auto i=drag.candidate.geometry_index;
        if(i<impl_->mesh.dimensions.size())impl_->mesh.dimensions[i]=shown;else impl_->transient_dimensions[i-impl_->mesh.dimensions.size()]=shown;
        update();event->accept();return;
    }
    if(event->button()==Qt::LeftButton&&impl_->dimension_layout_commit&&impl_->confirmed_candidate&&dimension_layout_editable(*impl_->confirmed_candidate)) {
        const auto candidate=*impl_->confirmed_candidate;
        if(auto source=dimension_source(candidate);source && !source->rotation_handle)for(int handle=0;handle<3;++handle)if(auto point=dimension_handle_position(candidate,handle);point&&QLineF(*point,event->position()).length()<=5.5) {
            const auto i=candidate.geometry_index;const auto shown=i<impl_->mesh.dimensions.size()?impl_->mesh.dimensions[i]:impl_->transient_dimensions[i-impl_->mesh.dimensions.size()];
            const auto key=kernel::ObjectEnvelopeKey{source->reference.owner_id,source->reference.instance_path};
            const auto bounds=impl_->object_bounds.contains(key)&&impl_->object_bounds.at(key).valid?impl_->object_bounds.at(key):impl_->dimension_bounds;
            const auto initial=impl_->dimension_layout_resolver?impl_->dimension_layout_resolver(source->reference).value_or(kernel::DimensionLayout{}):kernel::DimensionLayout{};
            if(impl_->camera_animation){impl_->camera_animation->stop();impl_->camera_animation=nullptr;}
            impl_->layout_drag=Impl::LayoutDrag{candidate,*source,shown,bounds,initial,initial,event->position(),handle,false};
            event->accept();return;
        }
    }
    if(event->button()==Qt::RightButton && impl_->confirmed_candidate &&
       impl_->confirmed_candidate->kind==CandidateKind::Dimension) {
        for(int handle=0;handle<3;++handle)
            if(auto point=dimension_handle_position(*impl_->confirmed_candidate,handle);
               point && QLineF(*point,event->position()).length()<=5.5) {
                event->accept();return;
            }
    }
    // A visible grip of the already confirmed dimension remains operable even
    // when an endpoint number happens to overlap it.  Outside that explicit
    // editing state the number owns its text bounds and consumes the click.
    if(event->button()==Qt::LeftButton)
        if(const auto label=interactive_label_at(event->position())) {
            impl_->hovered_interactive_label_key=*label;
            event->accept();update();return;
        }
    // An explicitly offered midpoint can coincide with the pending origin.
    // Confirm that reference instead of turning its click into an origin drag.
    const auto midpoint_offer=offered_candidate();
    const bool midpoint_entry=impl_->offer_placement_midpoints && midpoint_offer &&
        midpoint_offer->semantic_key.starts_with(kernel::edge_midpoint_prefix);
    if(event->button()==Qt::LeftButton&&!midpoint_entry)if(const auto point=placement_origin_handle_position();
        point&&QLineF(*point,event->position()).length()<=9.*devicePixelRatioF()) {
        const auto ray=ray_at(event->position());
        impl_->placement_origin_dragging=ray&&impl_->placement_origin_begin&&impl_->placement_origin_begin(ray->first,ray->second);
        if(impl_->placement_origin_dragging) {
            impl_->placement_origin_press=event->position();event->accept();update();return;
        }
    }
    impl_->last_pointer = event->position().toPoint();
    if (event->button() == Qt::LeftButton) {
      for (const auto& handle : impl_->extent_manipulators) {
            if(handle.replaced_by_placement_origin&&impl_->placement_origin&&impl_->placement_origin())continue;
        const double norm = std::sqrt(handle.direction.x * handle.direction.x +
            handle.direction.y * handle.direction.y +
            handle.direction.z * handle.direction.z);
        if (norm > 1.0e-12) {
            const zima::kernel::Vec3 direction{handle.direction.x / norm,
                handle.direction.y / norm, handle.direction.z / norm};
            const auto project = [&](const zima::kernel::Vec3& point) {
                QVector4D clip = (impl_->projection(width(), height()) * impl_->view()) *
                    QVector4D(point.x, point.y, point.z, 1.0F);
                if (std::abs(clip.w()) > 1.0e-9F) clip /= clip.w();
                return QPointF((clip.x() + 1.0F) * width() / 2.0F,
                    (1.0F - clip.y()) * height() / 2.0F);
            };
            const zima::kernel::Vec3 endpoint{handle.origin.x + direction.x * handle.length,
                handle.origin.y + direction.y * handle.length,
                handle.origin.z + direction.z * handle.length};
            const QPointF pointer = event->position();
            const double start_distance = QLineF(pointer, project(handle.origin)).length();
            const double end_distance = handle.point_only
                ? std::numeric_limits<double>::infinity()
                : QLineF(pointer, project(endpoint)).length();
            constexpr double tolerance = 12.0;
            if (std::min(start_distance, end_distance) <=
                    tolerance * devicePixelRatioF()) {
                impl_->dragged_extent_manipulator = handle;
                impl_->dragged_extent_key = start_distance <= end_distance
                    ? handle.start_key : handle.end_key;
                impl_->hovered_extent_key = impl_->dragged_extent_key;
                if (impl_->extent_begin_callback)
                    impl_->extent_begin_callback(impl_->dragged_extent_key);
                event->accept();
                update();
                return;
            }
        }
      }
    }
    if (event->button() == Qt::RightButton &&
        event->buttons().testFlag(Qt::MiddleButton)) {
        event->accept();
        return;
    }
    if (event->button() == Qt::MiddleButton) {
        impl_->middle_dragged = false;
        impl_->middle_press_position = event->position().toPoint();
        impl_->middle_orbit_pivot.reset();
        if(impl_->cursor_orbit_enabled&&!impl_->fly_navigation_enabled) {
            // Freeze the visible depth for this gesture without changing selection.
            if(const auto ray=ray_at(event->position())) {
                const QVector3D origin(ray->first.x,ray->first.y,ray->first.z);
                const QVector3D direction(ray->second.x,ray->second.y,ray->second.z);
                const auto normal=impl_->orientation.inverted().rotatedVector(QVector3D(0,0,1));
                const float denominator=QVector3D::dotProduct(direction,normal);
                if(std::abs(denominator)>1e-8F) {
                    auto anchor=impl_->center+impl_->orbit_center_offset;
                    if(!impl_->mesh.triangles.empty()) {
                        if(!impl_->display_picking_index)impl_->display_picking_index.emplace(impl_->mesh);
                        impl_->prepare_surface_batches();
                        ReferencePickQuery query;
                        query.surface_alpha=[this](std::size_t i){return impl_->surface_alpha(i);};
                        const auto depth_at=[&](const auto& r) {
                            const auto t=visible_surface_depth(impl_->mesh,r.first,r.second,
                                &*impl_->display_picking_index,query);
                            if(!t)return false;
                            anchor=QVector3D(r.first.x+*t*r.second.x,r.first.y+*t*r.second.y,r.first.z+*t*r.second.z);
                            return true;
                        };
                        if(!depth_at(*ray)) {
                            // At silhouettes borrow only depth from the closest sampled
                            // material. Keep the pivot on the original cursor ray.
                            for(int radius=1;radius<=4;++radius) {
                                bool found=false;
                                for(const auto offset:{QPointF(1,0),QPointF(-1,0),QPointF(0,1),QPointF(0,-1),
                                    QPointF(.707,.707),QPointF(-.707,.707),QPointF(.707,-.707),QPointF(-.707,-.707)}) {
                                    const auto nearby=ray_at(event->position()+offset*radius);
                                    if(nearby&&depth_at(*nearby)){found=true;break;}
                                }
                                if(found)break;
                            }
                        }
                    }
                    const float distance=QVector3D::dotProduct(anchor-origin,normal)/denominator;
                    impl_->middle_orbit_pivot=origin+direction*distance;
                }
            }
        }
    }
    const bool additive_sketch_click = event->button() == Qt::LeftButton &&
        event->modifiers().testFlag(Qt::ControlModifier);
    const auto multi_selectable = [](CandidateKind kind) {
        return kind == CandidateKind::SketchSegment ||
            kind == CandidateKind::SketchCurve ||
            kind == CandidateKind::SketchPoint ||
            kind == CandidateKind::SketchText ||
            kind == CandidateKind::SketchExternalReference;
    };
    // A confirmed candidate normally suppresses hover. When Ctrl starts an
    // additive Sketch selection, transfer that candidate to the persistent
    // multi-selection overlay first so the common picker can offer the next
    // segment without requiring an empty click between them.
    if (additive_sketch_click && impl_->confirmed_candidate &&
        multi_selectable(impl_->confirmed_candidate->kind)) {
        if (std::find(impl_->sketch_box_selected_candidates.begin(),
                impl_->sketch_box_selected_candidates.end(),
                *impl_->confirmed_candidate) ==
            impl_->sketch_box_selected_candidates.end()) {
            impl_->sketch_box_selected_candidates.push_back(
                *impl_->confirmed_candidate);
        }
        impl_->confirmed_candidate.reset();
        impl_->candidates.clear();
    }
    // Hover, RMB cycling and LMB confirmation always consume the candidate
    // list produced for the click position. A preceding mouse move is not a
    // precondition for selecting or clearing a selection.
    pick_phase("prepare");
    if (event->button() == Qt::LeftButton) {
        const bool replacing_confirmed_selection =
            impl_->confirmed_candidate.has_value();
        // Confirm the exact hovered/RMB choice at an unchanged pointer position.
        // Re-picking can retire an ancillary candidate and reset the cycle
        // even though the offered object remains valid. Scene/contract changes
        // already invalidate this cached list; moving the pointer still picks
        // afresh, as does an ordinary first click without preceding hover.
        const bool confirming_offered_candidate = !replacing_confirmed_selection &&
            impl_->has_candidates_position && !impl_->candidates.empty() &&
            impl_->active_candidate < impl_->candidates.size() &&
            event->position() == impl_->candidates_position;
        if (!confirming_offered_candidate) update_candidates(event->position());
        if (replacing_confirmed_selection && !impl_->candidates.empty()) {
            // RMB cycling chooses the candidate for the immediately following
            // confirmation only. Once an object is confirmed, a new LMB
            // gesture starts again from the viewer's first offered candidate.
            // Otherwise a Dimension selected behind an axis-owned point kept
            // stealing every later attempt to drag that point.
            impl_->active_candidate = 0;
        }
        // Candidate construction already orders an editable Sketch point
        // ahead of overlapping annotations. Do not search for another point
        // here: RMB may have deliberately cycled to a different point or
        // annotation in this exact list, and LMB must confirm that candidate.
        if (qEnvironmentVariableIsSet("ZIMA_SKETCH_TRACE")) {
            QStringList offered;
            for (const auto& item : impl_->candidates) {
                offered.push_back(QString::fromStdString(item.semantic_key));
            }
            QStringList selected;
            for (const auto& item : impl_->sketch_box_selected_candidates) {
                selected.push_back(QString::fromStdString(item.semantic_key));
            }
            qInfo().noquote() << "SKETCH_TRACE|PRESS|ctrl="
                << additive_sketch_click << "|offered=" << offered.join(',')
                << "|viewer_selected=" << selected.join(',');
        }
        // Match Python Sketcher: with exactly two selected segments, the
        // coincident point under the pointer owns the corner-radius drag even
        // when the common picker ordered a Segment before that Point.
        const auto selected_segment_count = std::count_if(
            impl_->sketch_box_selected_candidates.begin(),
            impl_->sketch_box_selected_candidates.end(), [](const auto& candidate) {
                return candidate.kind == CandidateKind::SketchSegment;
            });
        if (selected_segment_count == 2) {
            const auto point = std::find_if(impl_->candidates.begin(),
                impl_->candidates.end(), [](const auto& candidate) {
                    return candidate.kind == CandidateKind::SketchPoint;
                });
            if (point != impl_->candidates.end()) {
                impl_->active_candidate = static_cast<std::size_t>(
                    std::distance(impl_->candidates.begin(), point));
            }
        }
    }
    pick_phase("candidates");
    // RMB cycles the exact same ordered list used by hover and LMB.  Refresh
    // it at the click position so cycling also works immediately after a
    // command changes its selection contract, without requiring a preceding
    // mouse-move event. If the pointer is still within picking tolerance of
    // where the list was last computed (a stationary hover just before the
    // click), reuse that list unchanged instead of recomputing it: a
    // redundant recompute can otherwise re-stabilize the same order and
    // silently reset the active index, making the first RMB press appear to
    // do nothing before cycling starts working from the second press.
    if (event->button() == Qt::RightButton && !impl_->confirmed_candidate) {
        const QPointF click_position = event->position();
        const QPointF delta = impl_->has_candidates_position
            ? click_position - impl_->candidates_position : QPointF{};
        const bool cursor_stationary = impl_->has_candidates_position &&
            !impl_->candidates.empty() &&
            std::hypot(delta.x(), delta.y()) <= 9.0 * devicePixelRatioF();
        if (!cursor_stationary || !impl_->candidates_complete) {
            update_candidates(click_position,true);
        }
    }
    // Reference entry owns RMB over an offered candidate. Only empty View
    // space cycles the pending dimension presentation; otherwise its preview
    // can consume every click and make overlapping points/lines unreachable.
    if(event->button()==Qt::RightButton && !impl_->confirmed_candidate &&
       impl_->candidates.empty() && impl_->dimension_placement_cycle_callback &&
       impl_->dimension_placement_cycle_callback()) {event->accept();return;}
    if (event->button() == Qt::LeftButton &&
        impl_->command_gesture_begin_callback) {
        const auto ray = ray_at(event->position());
        const std::optional<ViewerCandidate> candidate = impl_->candidates.empty()
            ? std::nullopt
            : std::optional{impl_->candidates[impl_->active_candidate]};
        if (ray && impl_->command_gesture_begin_callback(
                candidate, ray->first, ray->second)) {
            impl_->command_gesture_active = true;
            impl_->confirmed_candidate.reset();
            impl_->candidates.clear();
            update();
            event->accept();
            return;
        }
    }
    if (event->button() == Qt::LeftButton &&
        impl_->sketch_box_selection_enabled) {
        // A confirmed Sketch entity deliberately suppresses ordinary hover,
        // so the cached candidate list may still describe the previous
        // click. Box selection must decide from the exact press position.
        update_candidates(event->position());
    }
    if (event->button() == Qt::LeftButton &&
        impl_->sketch_box_selection_enabled && impl_->candidates.empty()) {
        impl_->sketch_box_start = event->position();
        impl_->sketch_box_end = event->position();
        impl_->confirmed_candidate.reset();
        event->accept();
        update();
        return;
    }
    if (event->button() == Qt::LeftButton && impl_->world_click_callback) {
        pick_phase("gestures");
        const auto ray = ray_at(event->position());
        if (ray && impl_->world_click_callback(ray->first, ray->second)) {
            impl_->candidates.clear();
            update();
            return;
        }
    }
    pick_phase("world click");
    if (event->button() == Qt::LeftButton && !impl_->candidates.empty()) {
        // Keep the exact candidate consumed by this press locally. The
        // confirmation callback may rebuild the scene and consequently clear
        // the viewer's transient confirmed/candidate state before a drag is
        // started; that must not make dragging depend on callback side effects.
        const ViewerCandidate pressed_candidate =
            impl_->candidates[impl_->active_candidate];
        if (pressed_candidate.kind != CandidateKind::Dimension)
            {impl_->container_inspection_wire.clear();impl_->inspected_container.reset();}
        impl_->confirmed_candidate = pressed_candidate;
        impl_->selected_container_origin_id =
            impl_->confirmed_candidate->kind == CandidateKind::Container &&
                (impl_->confirmed_candidate->semantic_key == "point" ||
                 impl_->confirmed_candidate->semantic_key == "axis" ||
                 impl_->confirmed_candidate->semantic_key == "plane")
            ? impl_->confirmed_candidate->owner_id + ":origin"
            : std::string{};
        // Start the gesture from the same pressed candidate before notifying
        // ordinary selection listeners. Those listeners are allowed to
        // rebuild the tree or scene, but that must not invalidate a gesture
        // that was already unambiguously requested by this press.
        const auto drag_ray = ray_at(event->position());
        // A dimension click also opens its value editor on double click.
        // Defer the modeling gesture until the pointer crosses the drag
        // threshold, so click jitter cannot change a value or rebuild the scene.
        const bool contour_drag =
            (pressed_candidate.kind == CandidateKind::SketchSegment && pressed_candidate.semantic_key.starts_with("segment:")) ||
            (pressed_candidate.kind == CandidateKind::SketchCurve &&
             (pressed_candidate.semantic_key.starts_with("circle:") ||
              pressed_candidate.semantic_key.starts_with("ellipse:")));
        const bool defer_dimension_drag = pressed_candidate.kind == CandidateKind::Dimension ||
            (contour_drag && !additive_sketch_click);
        impl_->pending_dimension_drag = defer_dimension_drag
            ? std::optional{pressed_candidate} : std::nullopt;
        impl_->dimension_drag_press_position = event->position();
        const bool drag_started = !defer_dimension_drag && !(contour_drag && additive_sketch_click) && impl_->drag_begin_callback && drag_ray
            ? impl_->drag_begin_callback(
                  pressed_candidate, drag_ray->first, drag_ray->second)
            : false;
        if (qEnvironmentVariableIsSet("ZIMA_SKETCH_TRACE")) {
            qInfo().noquote() << "SKETCH_TRACE|VIEW_DRAG_BEGIN|candidate="
                << QString::fromStdString(pressed_candidate.semantic_key)
                << "|accepted=" << drag_started;
        }
        pick_phase("drag begin");
        notify_confirmation(event->modifiers());
        pick_phase("confirmation");
        if (additive_sketch_click && multi_selectable(pressed_candidate.kind)) {
            const auto selected = std::find(
                impl_->sketch_box_selected_candidates.begin(),
                impl_->sketch_box_selected_candidates.end(), pressed_candidate);
            if (selected == impl_->sketch_box_selected_candidates.end()) {
                impl_->sketch_box_selected_candidates.push_back(pressed_candidate);
            } else {
                impl_->sketch_box_selected_candidates.erase(selected);
            }
            impl_->confirmed_candidate.reset();
            impl_->candidates.clear();
        } else if (!additive_sketch_click && multi_selectable(pressed_candidate.kind)) {
            impl_->sketch_box_selected_candidates.clear();
        }
        impl_->drag_active = drag_started;
        if (qEnvironmentVariableIsSet("ZIMA_SKETCH_TRACE")) {
            QStringList selected;
            for (const auto& item : impl_->sketch_box_selected_candidates) {
                selected.push_back(QString::fromStdString(item.semantic_key));
            }
            qInfo().noquote() << "SKETCH_TRACE|AFTER_CONFIRM|viewer_selected="
                << selected.join(',');
        }
        update();
    } else if (event->button() == Qt::LeftButton) {
        clear_selection();
        if (impl_->empty_confirmation_callback) {
            impl_->empty_confirmation_callback();
        }
        event->accept();
    } else if (event->button() == Qt::RightButton) {
        if (impl_->sketch_box_selection_enabled && !impl_->sketch_box_selected_candidates.empty() &&
            impl_->context_menu_callback) {
            // A box/Ctrl selection deliberately has no single confirmed item.
            // Keep the entire selection and use one selected native item to
            // route the ordinary Sketch context menu.
            const auto native=std::ranges::find_if(impl_->sketch_box_selected_candidates,[](const auto& item){
                return item.kind==CandidateKind::SketchSegment||item.kind==CandidateKind::SketchCurve||item.kind==CandidateKind::SketchPoint;
            });
            const auto selected=native!=impl_->sketch_box_selected_candidates.end()?*native:impl_->sketch_box_selected_candidates.front();
            impl_->context_menu_callback(selected,event->globalPosition().toPoint());
            event->accept();
        } else if (impl_->confirmed_candidate) {
            if(impl_->confirmed_candidate->kind==CandidateKind::Dimension) {
                const auto candidates=selection_candidates_at(event->position());
                const auto& selected=*impl_->confirmed_candidate;
                if(std::none_of(candidates.begin(),candidates.end(),[&](const auto& c){
                    return c.kind==selected.kind && c.owner_id==selected.owner_id &&
                           c.semantic_key==selected.semantic_key && c.instance_path==selected.instance_path;
                })){event->accept();return;}
            }
            if (impl_->context_menu_callback) {
                // The callback may rebuild the scene and clear selection while
                // the modal menu is open. Its argument must survive that change.
                const auto selected=*impl_->confirmed_candidate;
                impl_->context_menu_callback(
                    selected, event->globalPosition().toPoint());
            }
        } else if (!impl_->candidates.empty() &&
                   impl_->candidate_right_click_callback &&
                   impl_->candidate_right_click_callback(
                       impl_->candidates[impl_->active_candidate],
                       impl_->active_candidate, impl_->candidates.size())) {
            event->accept();
        } else if (impl_->candidates.size() > 1) {
            impl_->active_candidate =
                next_candidate_index(impl_->active_candidate, impl_->candidates.size());
            update();
            static_cast<void>(refresh_current_pointer_preview());
        } else if (impl_->candidates.size() == 1 &&
                   impl_->single_candidate_right_click_callback &&
                   impl_->single_candidate_right_click_callback(
                       impl_->candidates.front())) {
            event->accept();
        } else if (impl_->candidates.empty() &&
                   impl_->empty_right_click_callback &&
                   impl_->empty_right_click_callback()) {
            event->accept();
        }
    }
}

void MeshView::mouseDoubleClickEvent(QMouseEvent* event) {
    if(event->button()==Qt::LeftButton)for(const auto& point:motion_node_positions())if(point&&QLineF(*point,event->position()).length()<=9.) {
        finish_motion_control(true);event->accept();return;
    }
    if(event->button()==Qt::LeftButton)if(const auto point=motion_control_handle_position();
        point&&QLineF(*point,event->position()).length()<=9.*devicePixelRatioF()) {
        finish_motion_control(true);event->accept();return;
    }
    impl_->pending_dimension_drag.reset();
    impl_->layout_drag.reset();
    impl_->last_pointer = event->position().toPoint();
    if (event->button() == Qt::MiddleButton) {
        impl_->middle_double_clicked = true;
        if (impl_->double_middle_click_callback &&
            impl_->double_middle_click_callback()) {
            event->accept();
        }
        return;
    }
    if(event->button()!=Qt::LeftButton)return;
    if(impl_->interactive_label_double_click&&
       !impl_->interactive_labels.empty()) {
        if(const auto label=interactive_label_at(event->position())) {
            if(activate_interactive_label(*label,
                    event->globalPosition().toPoint())) {
                event->accept();
                return;
            }
        }
    }
    if(!impl_->double_confirmation_callback)return;
    // The press preceding QEvent::MouseButtonDblClick has already confirmed
    // the exact candidate selected by the user. Re-picking below may rebuild
    // or reorder an overlapping candidate list and reset active_candidate to
    // zero; opening that new first item edited a different container. Keep
    // the confirmed identity and use the refreshed list only as a fallback
    // when no press candidate exists.
    const auto pressed_candidate = impl_->confirmed_candidate;
    update_candidates(event->position());
    if (pressed_candidate) {
        impl_->double_confirmation_callback(*pressed_candidate);
        event->accept();
    } else if (!impl_->candidates.empty()) {
        impl_->double_confirmation_callback(
            impl_->candidates[impl_->active_candidate]);
        event->accept();
    }
}

void MeshView::mouseMoveEvent(QMouseEvent* event) {
    if(impl_->motion_control_dragging&&!(event->buttons()&Qt::LeftButton))finish_motion_control(true);
    if(impl_->motion_control_dragging&&(event->buttons()&Qt::LeftButton)) {
        if((event->position()-impl_->motion_control_press).manhattanLength()>=QApplication::startDragDistance())
            impl_->motion_control_moved=true;
        // The threshold starts a gesture; returning to its press point must
        // still update a running translation or a complete angular turn.
        if(impl_->motion_control_moved)
            if(const auto ray=ray_at(event->position());ray&&impl_->motion_control_move)
                {const auto move=impl_->motion_control_move;move(ray->first,ray->second);}
        event->accept();update();return;
    }
    if(impl_->placement_origin_dragging&&(event->buttons()&Qt::LeftButton)) {
        if((event->position()-impl_->placement_origin_press).manhattanLength()>=QApplication::startDragDistance())
            if(const auto ray=ray_at(event->position());ray&&impl_->placement_origin_move)
                impl_->placement_origin_move(ray->first,ray->second);
        event->accept();update();return;
    }
    if(impl_->symbol_contact_drag&&(event->buttons()&Qt::LeftButton)){
        if((event->position()-impl_->symbol_contact_drag_start).manhattanLength()>=QApplication::startDragDistance())impl_->symbol_contact_moved=true;
        if(impl_->symbol_contact_moved)update_candidates(event->position());update();event->accept();return;
    }
    if(impl_->symbol_drag&&(event->buttons()&Qt::LeftButton)) {
        const auto handle=*impl_->symbol_drag;const auto ray=ray_at(event->position());
        if(ray&&impl_->symbol_handle_move) {
            const auto n=handle.normal;const auto dot=[](kernel::Vec3 a,kernel::Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
            const auto denominator=dot(n,ray->second);
            if(std::abs(denominator)>1e-10) {
                const kernel::Vec3 offset{handle.anchor.x-ray->first.x,handle.anchor.y-ray->first.y,handle.anchor.z-ray->first.z};
                const auto t=dot(offset,n)/denominator;
                const auto moved=kernel::drag_annotation(handle.annotation,handle.right,handle.up,handle.left,true,handle.index,{ray->first.x+t*ray->second.x,ray->first.y+t*ray->second.y,ray->first.z+t*ray->second.z},true);
                impl_->symbol_handle_move(handle.id,handle.index,moved.grip,moved.shelf_length);
            }
        }
        event->accept();return;
    }
    if(impl_->layout_drag&&(event->buttons()&Qt::LeftButton)) {
        auto& drag=*impl_->layout_drag;const auto delta=event->position()-drag.start;
        if(!drag.moved&&delta.manhattanLength()<QApplication::startDragDistance()){event->accept();return;}
        const auto& d=drag.shown;
        const bool angular=d.kind==kernel::ViewerDimensionKind::Angular;
        const auto u=kernel::dimension_measurement_direction(d);
        const auto v=kernel::dimension_unit(kernel::dimension_cross(d.plane_normal,u));
        const auto mvp=impl_->projection(width(),height())*impl_->view();
        const auto project=[&](kernel::Vec3 p){auto q=mvp*QVector4D(p.x,p.y,p.z,1);if(std::abs(q.w())>1e-9)q/=q.w();return QPointF((q.x()+1)*width()/2.,(1-q.y())*height()/2.);};
        const auto o=project(d.witness_first),a=project(kernel::dimension_add(d.witness_first,u))-o,b=project(kernel::dimension_add(d.witness_first,v))-o;
        const auto movement=dimension_plane_drag(delta,a,b);
        if(!movement){event->accept();return;}
        const double along=movement->x(),outward=movement->y();
        std::optional<kernel::Vec3> text_grip;
        const bool polar=d.kind==kernel::ViewerDimensionKind::Radius||d.kind==kernel::ViewerDimensionKind::Diameter||
            (angular&&!impl_->active_sketch_owner_id.empty());
        if(drag.handle==0) {
            const auto label=d.label_position.value_or(kernel::dimension_scale(kernel::dimension_add(d.line_first,d.line_second),.5));
            const auto i=drag.candidate.geometry_index;
            // Use the original rendered grip, not the source label (automatic
            // outside placement can put these far apart in an oblique view).
            const auto text=dimension_label_text(d);
            const auto initial_grip=dimension_text_presentation(d,project,font(),text,.5*logicalDpiX()/25.4,1.5,10,3,false,1.5*logicalDpiX()/25.4,impl_->active_sketch_owner_id.empty()).handles[0];
            const auto correction=initial_grip-project(label);
            if(const auto offset=dimension_plane_drag(correction,a,b)) {
                text_grip=kernel::dimension_add(label,kernel::dimension_add(kernel::dimension_scale(u,offset->x()),kernel::dimension_scale(v,offset->y())));
            }
        }
        drag.current=kernel::dragged_dimension_layout(drag.shown,drag.bounds,drag.initial,drag.handle,along,outward,
            angular&&!impl_->active_sketch_owner_id.empty(),polar?text_grip:std::nullopt);
        if(!polar&&text_grip){
            const auto label=d.label_position.value_or(kernel::dimension_scale(kernel::dimension_add(d.line_first,d.line_second),.5));
            const auto correction=kernel::dimension_sub(*text_grip,label);
            drag.current.text_along+=kernel::dimension_dot(correction,u);drag.current.text_outward+=kernel::dimension_dot(correction,v);
        }
        auto display=kernel::layout_dimension(drag.source,drag.bounds,drag.current);const auto i=drag.candidate.geometry_index;
        if(i<impl_->mesh.dimensions.size())impl_->mesh.dimensions[i]=std::move(display);else impl_->transient_dimensions[i-impl_->mesh.dimensions.size()]=std::move(display);
        drag.moved=true;update();event->accept();return;
    }
    const QPoint current = event->position().toPoint();
    const QPoint movement = current - impl_->last_pointer;
    impl_->last_pointer = current;
    if(event->buttons()==Qt::NoButton) {
        const auto label=interactive_label_at(event->position());
        const std::string hovered=label.value_or(std::string{});
        if(hovered!=impl_->hovered_interactive_label_key) {
            impl_->hovered_interactive_label_key=hovered;
            update();
        }
        if(label) {
            impl_->candidates.clear();
            event->accept();
            return;
        }
    }
    if ((event->buttons() & Qt::LeftButton) && impl_->sketch_box_start) {
        impl_->sketch_box_end = event->position();
        event->accept();
        update();
        return;
    }
    if ((event->buttons() & Qt::LeftButton) &&
        impl_->dragged_extent_manipulator &&
        !impl_->dragged_extent_key.empty()) {
        const auto& handle = *impl_->dragged_extent_manipulator;
        const double norm = std::sqrt(handle.direction.x * handle.direction.x +
            handle.direction.y * handle.direction.y +
            handle.direction.z * handle.direction.z);
        if (norm > 1.0e-12 && impl_->extent_update_callback) {
            const zima::kernel::Vec3 direction{handle.direction.x / norm,
                handle.direction.y / norm, handle.direction.z / norm};
            const auto project = [&](const zima::kernel::Vec3& point) {
                QVector4D clip = (impl_->projection(width(), height()) * impl_->view()) *
                    QVector4D(point.x, point.y, point.z, 1.0F);
                if (std::abs(clip.w()) > 1.0e-9F) clip /= clip.w();
                return QPointF((clip.x() + 1.0F) * width() / 2.0F,
                    (1.0F - clip.y()) * height() / 2.0F);
            };
            const QPointF screen_origin = project(handle.origin);
            const QPointF screen_unit = project({handle.origin.x + direction.x,
                handle.origin.y + direction.y, handle.origin.z + direction.z});
            const QPointF axis = screen_unit - screen_origin;
            const double pixels_squared = axis.x() * axis.x() + axis.y() * axis.y();
            if (pixels_squared > 1.0e-9) {
                const QPointF offset = event->position() - screen_origin;
                const double coordinate =
                    (offset.x() * axis.x() + offset.y() * axis.y()) /
                    pixels_squared;
                impl_->extent_update_callback(
                    impl_->dragged_extent_key, coordinate);
            }
        }
        event->accept();
        return;
    }
    if ((event->buttons() & Qt::LeftButton) && impl_->command_gesture_active) {
        if (impl_->command_gesture_update_callback) {
            const auto ray = ray_at(event->position());
            if (ray) impl_->command_gesture_update_callback(ray->first, ray->second);
        }
        return;
    }
    if ((event->buttons() & Qt::LeftButton) && impl_->pending_dimension_drag) {
        if ((event->position() - impl_->dimension_drag_press_position).manhattanLength()
            < QApplication::startDragDistance()) {
            event->accept();
            return;
        }
        const auto candidate = *impl_->pending_dimension_drag;
        impl_->pending_dimension_drag.reset();
        const auto ray = ray_at(impl_->dimension_drag_press_position);
        impl_->drag_active = impl_->drag_begin_callback && ray &&
            impl_->drag_begin_callback(candidate, ray->first, ray->second);
    }
    if ((event->buttons() & Qt::LeftButton) && impl_->drag_active) {
        if (impl_->drag_update_callback) {
            const auto ray = ray_at(event->position());
            if (ray) impl_->drag_update_callback(ray->first, ray->second);
        }
        return;
    }
    if (event->buttons() & Qt::MiddleButton) {
        if ((current - impl_->middle_press_position).manhattanLength() > 2) {
            impl_->middle_dragged = true;
        }
        if (event->buttons().testFlag(Qt::RightButton)) {
            navigate_camera(QPointF(movement.x(),movement.y()),QQuaternion{},0,rect().center());
        } else {
            constexpr float degrees_per_pixel = 0.22F;
            const auto horizontal = QQuaternion::fromAxisAndAngle(
                0.0F, 1.0F, 0.0F, movement.x() * degrees_per_pixel);
            const auto vertical = QQuaternion::fromAxisAndAngle(
                1.0F, 0.0F, 0.0F, movement.y() * degrees_per_pixel);
            const auto pivot=impl_->middle_orbit_pivot.value_or(impl_->center);
            navigate_camera({},vertical*horizontal,0,rect().center(),kernel::Vec3{pivot.x(),pivot.y(),pivot.z()});
        }
        return;
    }
    const bool command_wants_next_candidate =
        static_cast<bool>(impl_->candidate_filter) && impl_->advance_selection_on_hover;
    if (event->buttons() == Qt::NoButton &&
        (!impl_->confirmed_candidate || command_wants_next_candidate)) {
        // A command-local selection filter means that the previous click was
        // an input step, not a terminal ordinary selection.  Never let a
        // confirmed candidate left by that press suppress hover for the next
        // required reference (for example the second line/axis of an angular
        // dimension). Ordinary selection has no filter and retains the usual
        // confirmed-selection behavior.
        if (command_wants_next_candidate && impl_->confirmed_candidate) {
            impl_->confirmed_candidate.reset();
            impl_->selected_container_origin_id.clear();
            impl_->candidates.clear();
            impl_->active_candidate = 0;
        }
        std::string hovered;
        for (const auto& handle : impl_->extent_manipulators) {
            if(handle.replaced_by_placement_origin&&impl_->placement_origin&&impl_->placement_origin())continue;
            const double norm = std::sqrt(handle.direction.x * handle.direction.x +
                handle.direction.y * handle.direction.y +
                handle.direction.z * handle.direction.z);
            if (norm > 1.0e-12) {
                const zima::kernel::Vec3 direction{handle.direction.x / norm,
                    handle.direction.y / norm, handle.direction.z / norm};
                const auto project = [&](const zima::kernel::Vec3& point) {
                    QVector4D clip = (impl_->projection(width(), height()) * impl_->view()) *
                        QVector4D(point.x, point.y, point.z, 1.0F);
                    if (std::abs(clip.w()) > 1.0e-9F) clip /= clip.w();
                    return QPointF((clip.x() + 1.0F) * width() / 2.0F,
                        (1.0F - clip.y()) * height() / 2.0F);
                };
                const zima::kernel::Vec3 endpoint{
                    handle.origin.x + direction.x * handle.length,
                    handle.origin.y + direction.y * handle.length,
                    handle.origin.z + direction.z * handle.length};
                const double start_distance =
                    QLineF(event->position(), project(handle.origin)).length();
                const double end_distance = handle.point_only
                    ? std::numeric_limits<double>::infinity()
                    : QLineF(event->position(), project(endpoint)).length();
                if (std::min(start_distance, end_distance) <=
                        12.0 * devicePixelRatioF()) {
                    hovered = start_distance <= end_distance
                        ? handle.start_key : handle.end_key;
                }
            }
        }
        if (hovered != impl_->hovered_extent_key) {
            impl_->hovered_extent_key = std::move(hovered);
            update();
        }
        update_candidates(event->position());
        const auto picked_revision=impl_->base_mesh_revision;
        const auto picked_overlay_revision=impl_->picker_overlay_revision;
        const bool has_pointer_callback=static_cast<bool>(impl_->world_pointer_callback);
        if (has_pointer_callback) {
            const auto ray = ray_at(event->position());
            if (ray) impl_->world_pointer_callback(ray->first, ray->second);
        }
        // A live command preview may rebuild the mesh from inside the pointer
        // callback. set_mesh() necessarily invalidates the candidate indices,
        // but without this second pass it also erased the just-computed hover
        // before the frame was painted. Re-evaluate against the final mesh at
        // the same pointer position so the next line/axis remains visibly
        // green while an interactive dimension follows the cursor.
        if (command_wants_next_candidate && has_pointer_callback &&
            (!impl_->active_sketch_owner_id.empty() || picked_revision!=impl_->base_mesh_revision ||
             picked_overlay_revision!=impl_->picker_overlay_revision || impl_->candidates.empty())) {
            update_candidates(event->position());
        }
    }
}

void MeshView::mouseReleaseEvent(QMouseEvent* event) {
    if(event->button()==Qt::LeftButton&&impl_->motion_control_dragging) {
        finish_motion_control(false);event->accept();return;
    }
    if(event->button()==Qt::LeftButton&&impl_->placement_origin_dragging) {
        impl_->placement_origin_dragging=false;if(impl_->placement_origin_finish)impl_->placement_origin_finish(false);
        event->accept();update();return;
    }
    if(event->button()==Qt::LeftButton&&impl_->symbol_contact_drag){
        impl_->symbol_contact_drag=false;
        if(impl_->symbol_contact_moved&&!impl_->candidates.empty()){impl_->confirmed_candidate=impl_->candidates[impl_->active_candidate];notify_confirmation();}
        event->accept();return;
    }
    if(event->button()==Qt::LeftButton&&impl_->symbol_drag){impl_->symbol_drag.reset();event->accept();return;}
    if (event->button() == Qt::LeftButton) impl_->pending_dimension_drag.reset();
    if(impl_->layout_drag&&event->button()==Qt::RightButton){event->accept();return;}
    if(event->button()==Qt::LeftButton&&impl_->layout_drag){auto drag=*impl_->layout_drag;impl_->layout_drag.reset();if(drag.moved&&impl_->dimension_layout_commit)impl_->dimension_layout_commit(drag.source.reference,drag.current);event->accept();return;}
    if (event->button() == Qt::LeftButton && impl_->sketch_box_start) {
        const QPointF start = *impl_->sketch_box_start;
        const QPointF end = event->position();
        const QRectF rectangle(start, end);
        const QRectF normalized = rectangle.normalized();
        const bool crossing = end.x() < start.x();
        const auto project = [&](const zima::kernel::Vec3& point) {
            QVector4D clip =
                (impl_->projection(width(), height()) * impl_->view()) *
                QVector4D(point.x, point.y, point.z, 1.0F);
            if (std::abs(clip.w()) > 1.0e-9F) clip /= clip.w();
            return QPointF((clip.x() + 1.0F) * width() / 2.0F,
                (1.0F - clip.y()) * height() / 2.0F);
        };
        const std::array borders{
            QLineF(normalized.topLeft(), normalized.topRight()),
            QLineF(normalized.topRight(), normalized.bottomRight()),
            QLineF(normalized.bottomRight(), normalized.bottomLeft()),
            QLineF(normalized.bottomLeft(), normalized.topLeft())};
        std::vector<ViewerCandidate> selected;
        if (normalized.width() >= 3.0 || normalized.height() >= 3.0) {
            for (std::size_t edge_index = 0;
                 edge_index < impl_->mesh.edges.size(); ++edge_index) {
                const auto& edge = impl_->mesh.edges[edge_index];
                if (!impl_->active_sketch_owner_id.empty() &&
                    (edge.reference.owner_id != impl_->active_sketch_owner_id ||
                     edge.reference.instance_path != impl_->editing_curve_path)) continue;
                if (edge.points.empty()) continue;
                CandidateKind kind;
                if (edge.reference.semantic_key.starts_with("segment:"))
                    kind = CandidateKind::SketchSegment;
                else if (edge.reference.semantic_key.starts_with("circle:") ||
                         edge.reference.semantic_key.starts_with("arc:") ||
                         edge.reference.semantic_key.starts_with("corner_radius:") ||
                         edge.reference.semantic_key.starts_with("ellipse:") ||
                         edge.reference.semantic_key.starts_with("elliptical_arc:") ||
                         edge.reference.semantic_key.starts_with("bspline:"))
                    kind = CandidateKind::SketchCurve;
                else if (edge.reference.semantic_key.starts_with("text:"))
                    kind = CandidateKind::SketchText;
                else if (edge.reference.semantic_key.starts_with("external_edge:") ||
                         edge.reference.semantic_key.starts_with("external_axis:") ||
                         edge.reference.semantic_key.starts_with("external_face:"))
                    kind = CandidateKind::SketchExternalReference;
                else
                    continue;
                std::vector<QPointF> screen;
                screen.reserve(edge.points.size());
                std::transform(edge.points.begin(), edge.points.end(),
                    std::back_inserter(screen), project);
                const bool contained = std::all_of(screen.begin(), screen.end(),
                    [&](const auto& point) { return normalized.contains(point); });
                bool crossed = crossing && std::any_of(screen.begin(), screen.end(),
                    [&](const auto& point) { return normalized.contains(point); });
                if (crossing && !crossed) {
                    for (std::size_t index = 1;
                         index < screen.size() && !crossed; ++index) {
                        const QLineF segment(screen[index - 1], screen[index]);
                        crossed = std::any_of(borders.begin(), borders.end(),
                            [&](const auto& border) {
                                return segment.intersects(border, nullptr) ==
                                    QLineF::BoundedIntersection;
                            });
                    }
                }
                if (contained || crossed) {
                    selected.push_back({kind, 0.0, edge_index,
                        edge.reference.owner_id,
                        edge.reference.semantic_key,
                        edge.reference.instance_path, CandidateGeometry::Display});
                }
            }
            for (std::size_t point_index = 0;
                 point_index < impl_->mesh.points.size(); ++point_index) {
                const auto& point = impl_->mesh.points[point_index];
                if (!impl_->active_sketch_owner_id.empty() &&
                    (point.reference.owner_id != impl_->active_sketch_owner_id ||
                     point.reference.instance_path != impl_->editing_curve_path)) continue;
                const bool external_point =
                    point.reference.semantic_key.starts_with("external_point:");
                if (!point.reference.semantic_key.starts_with("point:") &&
                    !external_point) continue;
                if (normalized.contains(project(point.position))) {
                    selected.push_back({external_point
                            ? CandidateKind::SketchExternalReference
                            : CandidateKind::SketchPoint,
                        0.0, point_index,
                        point.reference.owner_id, point.reference.semantic_key,
                        point.reference.instance_path, CandidateGeometry::Display});
                }
            }
        }
        impl_->sketch_box_start.reset();
        impl_->sketch_box_end.reset();
        std::erase_if(selected, [&](const auto& candidate) {
            return (impl_->active_sketch_owner_id.empty()||impl_->sketch_reference_entry)&&
                !matches_selection_filter(candidate, impl_->selection_filter);
        });
        if (impl_->sketch_box_selection_callback) {
            const bool additive =
                event->modifiers().testFlag(Qt::ControlModifier) ||
                event->modifiers().testFlag(Qt::ShiftModifier);
            if (!additive) {
                impl_->sketch_box_selected_candidates = selected;
            } else {
                for (const auto& candidate : selected) {
                    const auto existing = std::find(
                        impl_->sketch_box_selected_candidates.begin(),
                        impl_->sketch_box_selected_candidates.end(), candidate);
                    if (existing == impl_->sketch_box_selected_candidates.end()) {
                        impl_->sketch_box_selected_candidates.push_back(candidate);
                    } else {
                        impl_->sketch_box_selected_candidates.erase(existing);
                    }
                }
            }
            impl_->sketch_box_selection_callback(
                std::move(selected), additive);
        }
        event->accept();
        update();
        return;
    }
    if (event->button() == Qt::LeftButton &&
        !impl_->dragged_extent_key.empty()) {
        impl_->dragged_extent_key.clear();
        impl_->dragged_extent_manipulator.reset();
        if (impl_->extent_end_callback) impl_->extent_end_callback();
        event->accept();
        update();
        return;
    }
    if (event->button() == Qt::MiddleButton && impl_->middle_double_clicked) {
        impl_->middle_double_clicked = false;
        event->accept();
        return;
    }
    if (event->button() == Qt::MiddleButton && !impl_->middle_dragged) {
        impl_->last_pointer = event->position().toPoint();
        const bool handled = confirm_current_pointer();
        if (handled) {
            event->accept();
            return;
        }
    }
    if (event->button() == Qt::LeftButton && impl_->command_gesture_active) {
        if (impl_->command_gesture_update_callback) {
            const auto ray = ray_at(event->position());
            if (ray) impl_->command_gesture_update_callback(ray->first, ray->second);
        }
        impl_->command_gesture_active = false;
        if (impl_->command_gesture_end_callback) {
            impl_->command_gesture_end_callback();
        }
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && impl_->drag_active) {
        impl_->drag_active = false;
        if (impl_->drag_end_callback) impl_->drag_end_callback();
        event->accept();
        return;
    }
    QOpenGLWidget::mouseReleaseEvent(event);
}

void MeshView::wheelEvent(QWheelEvent* event) {
    finish_motion_control(true);
    const float steps = event->angleDelta().y() / 120.0F;
    navigate_camera({},QQuaternion{},std::log(1.15)*steps,event->position());
    event->accept();
}

void MeshView::keyPressEvent(QKeyEvent* event) {
    if(event->key()==Qt::Key_Escape&&impl_->motion_control_dragging) {
        finish_motion_control(true);event->accept();return;
    }
    if(event->key()==Qt::Key_Escape&&impl_->placement_origin_dragging) {
        impl_->placement_origin_dragging=false;if(impl_->placement_origin_finish)impl_->placement_origin_finish(true);
        event->accept();update();return;
    }
    if(event->key()==Qt::Key_Escape)impl_->pending_dimension_drag.reset();
    if(event->key()==Qt::Key_Escape){impl_->symbol_drag.reset();impl_->symbol_contact_drag=false;}
    if(event->key()==Qt::Key_Escape&&impl_->layout_drag){auto drag=*impl_->layout_drag;impl_->layout_drag.reset();const auto i=drag.candidate.geometry_index;if(i<impl_->mesh.dimensions.size())impl_->mesh.dimensions[i]=drag.shown;else if(i-impl_->mesh.dimensions.size()<impl_->transient_dimensions.size())impl_->transient_dimensions[i-impl_->mesh.dimensions.size()]=drag.shown;update();event->accept();return;}
    if (!impl_->fly_navigation_enabled) {
        QOpenGLWidget::keyPressEvent(event);
        return;
    }
    const auto inverse = impl_->orientation.inverted();
    const QVector3D forward = inverse.rotatedVector(
        QVector3D(0.0F, 0.0F, -1.0F));
    const QVector3D right = inverse.rotatedVector(
        QVector3D(1.0F, 0.0F, 0.0F));
    const QVector3D up = inverse.rotatedVector(
        QVector3D(0.0F, 1.0F, 0.0F));
    QVector3D direction;
    switch (event->key()) {
        case Qt::Key_W:
        case Qt::Key_Up: direction = forward; break;
        case Qt::Key_S:
        case Qt::Key_Down: direction = -forward; break;
        case Qt::Key_A:
        case Qt::Key_Left: direction = -right; break;
        case Qt::Key_D:
        case Qt::Key_Right: direction = right; break;
        case Qt::Key_Q: direction = -up; break;
        case Qt::Key_E: direction = up; break;
        default:
            QOpenGLWidget::keyPressEvent(event);
            return;
    }
    const float multiplier = event->modifiers().testFlag(Qt::ShiftModifier)
        ? 4.0F : 1.0F;
    impl_->fly_position += direction *
        std::max(impl_->radius * 0.04F, 0.05F) * multiplier;
    impl_->candidates.clear();
    update();
    event->accept();
}

}  // namespace zima::viewer
