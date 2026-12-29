#pragma once

#include <zima/kernel/geometry_kernel.hpp>

#include <cstddef>
#include <functional>
#include <memory>
#include <limits>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace zima::viewer {
// Visible treatment boundaries, including faces trimmed by later Booleans.
[[nodiscard]] std::vector<std::string> edge_treatment_boundary_owners(
    const kernel::ViewerEdge& edge);

// Rendering and picking share the complete persisted 3D route vocabulary.
[[nodiscard]] inline bool is_curve3d_edge(std::string_view key) {
    return key.starts_with("curve:segment:") || key.starts_with("curve:rounding:") ||
        key.starts_with("curve:profile:") || key.starts_with("curve:from:");
}


struct PickCandidate {
    std::size_t triangle{};
    double distance{};
    zima::kernel::FaceReference reference;

    bool operator==(const PickCandidate&) const = default;
};

// Disposable acceleration; indices never define reference identity. The indexed
// prefixes are immutable. Optional tails are tested without spatial culling and
// may change coordinates, but must retain their size, order and reference IDs.
// Rebuild when any indexed geometry or packet structure/identity changes.
class PickingIndex {
public:
    explicit PickingIndex(const kernel::ViewerMesh& mesh,
        std::size_t dynamic_edge_begin=std::numeric_limits<std::size_t>::max(),
        std::size_t dynamic_triangle_begin=std::numeric_limits<std::size_t>::max(),
        const PickingIndex* previous=nullptr);
    // Reuse is limited to identical broad-phase boxes at identical packet
    // indices (face-region indices for triangles). Region membership, triangle
    // boxes, current face identities and uncullable tails are always rebuilt;
    // exact intersection tests continue to read the current geometry.
    // A shortened dense prefix may retain the prior tree, excluding all old
    // suffix indices from queries (including nonfinite-ray fallback).
    [[nodiscard]] std::size_t spatial_tree_build_count() const;
    [[nodiscard]] std::vector<std::size_t> triangles(const kernel::Vec3& origin,
        const kernel::Vec3& direction) const;
    // Visit near regions first. The visitor can shorten the ray after an
    // opaque hit, so covered regions never enter the triangle intersection loop.
    void visit_triangles(const kernel::Vec3& origin, const kernel::Vec3& direction,
        double& maximum_distance, const std::function<void(std::size_t)>& visitor) const;
    [[nodiscard]] std::vector<std::size_t> edges(const kernel::Vec3& origin,
        const kernel::Vec3& direction, double tolerance) const;
    // Consecutive ranges of possible hits in the immutable point prefix.
    // Include any appended annotation points without culling.
    [[nodiscard]] std::vector<std::pair<std::size_t,std::size_t>> point_ranges(
        const kernel::Vec3& origin,const kernel::Vec3& direction,double tolerance,
        std::size_t count) const;
    [[nodiscard]] const std::vector<kernel::FaceReference>& faces() const;
    // The caller owns an unchanged indexed publication: all triangles, face
    // identities and existing edges must remain identical. Append wire-only
    // annotations without rescanning that prefix. New edges are uncullable;
    // exact intersection still reads their current coordinates and identity.
    // Use the ordinary constructor whenever the indexed publication changes.
    [[nodiscard]] PickingIndex with_appended_edges(std::size_t count) const;
private:
    struct Impl;
    std::shared_ptr<const Impl> impl_;
};

struct EdgePickCandidate {
    std::size_t edge{};
    double distance{};
    zima::kernel::EdgeReference reference;
};

struct VertexPickCandidate {
    std::size_t point{};
    double distance{};
    zima::kernel::VertexReference reference;
};

struct AxisPickCandidate {
    std::size_t axis{};
    double distance{};
    zima::kernel::AxisReference reference;
};
struct DimensionPickCandidate {
    std::size_t dimension{};
    double distance{};
    zima::kernel::EdgeReference reference;
};

enum class CandidateKind {
    Occurrence, Container, Plane, Face, Edge, Vertex, Axis, SketchAxis, SketchSegment,
    SketchPoint, Dimension, SketchConstraint, SketchCurve, SketchText, SketchExternalReference,
    SketchTrimPiece, TemplateRegion, TemplateImage, Symbol
};

enum class CandidateGeometry { Display, OriginalReference };

// User filtering is independent of, and only narrows, a command's contract.
enum class SelectionFilter { All, Faces, Points, Axes, Planes, Curves, Origins };

// Ordinary selection only. The existing material face supplies the trimmed
// footprint and depth, the authored cylinder and end planes supply the limits.
struct ThreadPickBand {
    std::string owner, path, support_owner, support_key;
    kernel::Vec3 origin,axis,end,normal;
    double radius{},start{};
};

// Transient command query, never a document/reference definition. Ordinary
// object selection leaves this absent and retains its whole-to-detail cycle.
struct ReferencePickQuery {
    bool faces{true}, edges{true}, points{true}, axes{true};
    bool material_edges{true}, occlude{true};
    // Include rear faces of displayed bodies in the reference cycle. Hidden
    // bodies are absent from the display packet; original skins are not hits.
    bool occluded_faces{};
    std::optional<kernel::Vec3> perspective_eye;
    // Renderer alpha: 0 is invisible, (0,1) transmits, 1 occludes.
    std::function<double(std::size_t)> surface_alpha;
    const kernel::ViewerMesh* occluders{};
    const PickingIndex* occluder_index{};
    // Placement axes and their markers are drawn over material. The hover
    // prefix includes display hits and original axes. Cycling queries both packets.
    bool placement_axes{};
    bool display_prefix{};
};

struct ViewerCandidate {
    CandidateKind kind{CandidateKind::Container};
    double distance{};
    std::size_t geometry_index{};
    std::string owner_id;
    std::string semantic_key;
    std::string instance_path;
    CandidateGeometry geometry{CandidateGeometry::Display};
    // True only when the whole-container offer was created by a point marker.
    // Visibility toggles may hide that offer without suppressing an unrelated
    // face- or edge-derived offer for the same feature.
    bool marker_derived{};

    bool operator==(const ViewerCandidate&) const = default;
};

// Shared whole-to-detail priority when independent picking layers are merged.
[[nodiscard]] int viewer_candidate_priority(const ViewerCandidate& candidate);

// Membership/ancestry metadata shared by picks of the same display/reference
// packets. Owns its identity storage; camera changes and rescaling helper
// coordinates do not invalidate it. Rebuild whenever either packet's identities
// change. This cache contains no hit results or authored reference geometry.
class PickingMetadata {
public:
    PickingMetadata(const kernel::ViewerMesh& mesh,const kernel::ViewerMesh& references,
        const PickingIndex* display_index=nullptr,const PickingIndex* reference_index=nullptr);
private:
    struct Impl;
    std::shared_ptr<const Impl> impl_;
    friend std::vector<ViewerCandidate> ordered_viewer_candidates(
        const kernel::ViewerMesh&,const kernel::ViewerMesh&,const kernel::Vec3&,const kernel::Vec3&,
        double,bool,bool,bool,const PickingIndex*,const PickingIndex*,
        const std::function<bool(const kernel::ViewerEdge&)>&,const PickingMetadata*,const PickingMetadata*,const ReferencePickQuery*,std::span<const ThreadPickBand>);
};

[[nodiscard]] bool matches_selection_filter(const ViewerCandidate& candidate,
    SelectionFilter filter);

// Stable identity for one topological edge, mirroring Python's
// (owner_id, edge_index) TopologyKey used throughout zima_cad/viewer.py for
// hover/selection/reference-highlight bookkeeping. C++ edges do not carry a
// numeric index, so owner_id + semantic_key + instance_path (already the
// full persisted reference identity) plays the same role.
struct EdgeKey {
    std::string owner_id;
    std::string semantic_key;
    std::string instance_path;

    bool operator==(const EdgeKey&) const = default;
    bool operator<(const EdgeKey& other) const {
        if (owner_id != other.owner_id) return owner_id < other.owner_id;
        if (semantic_key != other.semantic_key)
            return semantic_key < other.semantic_key;
        return instance_path < other.instance_path;
    }
};

[[nodiscard]] inline EdgeKey edge_key(const zima::kernel::EdgeReference& reference) {
    return EdgeKey{reference.owner_id, reference.semantic_key, reference.instance_path};
}

// True when the current hover/confirmation candidate should recolour this
// already-persisted display wire.  A Tree-only empty occurrence path denotes
// the whole local Part body; Assembly occurrences match only their exact
// stable instance path.  Keeping this decision on ViewerEdge metadata avoids
// deriving a second face-boundary overlay for whole-body highlighting.
[[nodiscard]] bool candidate_recolors_wire_edge(
    const ViewerCandidate& candidate,
    const zima::kernel::ViewerEdge& edge);

// Explicit container inspection presents the complete persisted source wire.
// Ordinary hover uses current result edges; single selection uses result faces.
// Imported STEP containers retain their inexpensive result-wire path.
[[nodiscard]] bool candidate_uses_original_container_wire_edge(
    const ViewerCandidate& candidate,
    const zima::kernel::ViewerEdge& edge);

// Only an exact Face candidate needs a derived screen-space boundary and
// silhouette. Whole solid Containers recolour their already-calculated GL
// wire instead, avoiding duplicate geometry and an O(triangle-count) paint.
[[nodiscard]] bool candidate_uses_face_boundary_overlay(
    const ViewerCandidate& candidate);

// Navigation is independent of selectable identities and reference filters.
[[nodiscard]] std::optional<double> visible_surface_depth(
    const kernel::ViewerMesh&, const kernel::Vec3& origin, const kernel::Vec3& direction,
    const PickingIndex*, const ReferencePickQuery&);

// Returns the already-calculated Body wire bounding every visible generated
// face of one Fillet/Chamfer feature. Treatment faces remain hit targets only;
// callers colour these exact persisted edges instead of a face overlay.
[[nodiscard]] std::vector<PickCandidate> ordered_ray_candidates(
    const zima::kernel::ViewerMesh& mesh,
    const zima::kernel::Vec3& ray_origin,
    const zima::kernel::Vec3& ray_direction,
    bool include_occurrence_surfaces = false, const PickingIndex* index = nullptr,
    std::string_view occurrence_prefix = {});

[[nodiscard]] std::vector<ViewerCandidate> inspected_face_candidates(
    const zima::kernel::ViewerMesh& mesh, const std::set<EdgeKey>& references,
    const std::vector<ViewerCandidate>& confirmed_faces = {});

[[nodiscard]] std::size_t next_candidate_index(
    std::size_t current, std::size_t candidate_count);

[[nodiscard]] std::vector<EdgePickCandidate> ordered_edge_candidates(
    const zima::kernel::ViewerMesh& mesh,
    const zima::kernel::Vec3& ray_origin,
    const zima::kernel::Vec3& ray_direction,
    double world_tolerance, const PickingIndex* index = nullptr,
    const std::function<bool(const kernel::ViewerEdge&)>& edge_visible = {},
    const std::function<bool(const kernel::Vec3&)>& point_visible = {});

[[nodiscard]] std::vector<VertexPickCandidate> ordered_vertex_candidates(
    const zima::kernel::ViewerMesh& mesh,
    const zima::kernel::Vec3& ray_origin,
    const zima::kernel::Vec3& ray_direction,
    double world_tolerance,
    const std::function<bool(const kernel::Vec3&)>& point_visible = {});
[[nodiscard]] std::vector<AxisPickCandidate> ordered_axis_candidates(
    const zima::kernel::ViewerMesh& mesh,
    const zima::kernel::Vec3& ray_origin,
    const zima::kernel::Vec3& ray_direction,
    double world_tolerance);
[[nodiscard]] std::vector<DimensionPickCandidate> ordered_dimension_candidates(
    const zima::kernel::ViewerMesh& mesh,
    const zima::kernel::Vec3& ray_origin,
    const zima::kernel::Vec3& ray_direction,
    double world_tolerance);

[[nodiscard]] std::vector<ViewerCandidate> ordered_viewer_candidates(
    const zima::kernel::ViewerMesh& mesh,
    const zima::kernel::Vec3& ray_origin,
    const zima::kernel::Vec3& ray_direction,
    double world_tolerance);
[[nodiscard]] std::vector<ViewerCandidate> ordered_viewer_candidates(
    const zima::kernel::ViewerMesh& mesh,
    const zima::kernel::ViewerMesh& persisted_references,
    const zima::kernel::Vec3& ray_origin,
    const zima::kernel::Vec3& ray_direction,
    double world_tolerance, bool offer_result_faces = false,
    bool offer_original_containers = false, bool offer_original_faces = false,
    const PickingIndex* display_index = nullptr, const PickingIndex* reference_index = nullptr,
    const std::function<bool(const zima::kernel::ViewerEdge&)>& edge_visible = {},
    const PickingMetadata* metadata = nullptr,
    const PickingMetadata* reference_visibility_context = nullptr,
    const ReferencePickQuery* reference_query = nullptr,
    std::span<const ThreadPickBand> thread_bands = {});

[[nodiscard]] std::vector<ViewerCandidate> filter_candidates(
    const std::vector<ViewerCandidate>& candidates,
    const std::vector<CandidateKind>& allowed_kinds);
[[nodiscard]] std::vector<ViewerCandidate> filter_candidates(
    const std::vector<ViewerCandidate>& candidates,
    const std::vector<CandidateKind>& allowed_kinds,
    const std::function<bool(const ViewerCandidate&)>& candidate_filter);

[[nodiscard]] std::optional<ViewerCandidate> container_candidate(
    const zima::kernel::ViewerMesh& mesh, const std::string& owner_id,
    const std::string& instance_path = {});
[[nodiscard]] std::optional<ViewerCandidate> occurrence_candidate(
    const zima::kernel::ViewerMesh& mesh, const std::string& instance_path);

}  // namespace zima::viewer
