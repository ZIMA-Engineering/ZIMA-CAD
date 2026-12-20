#include <zima/document/placement_drag.hpp>
#include <zima/document/mech_gear.hpp>
#include <zima/document/face_milled_gear_parameters.hpp>
#include <zima/document/cnc_herringbone_parameters.hpp>
#include <zima/document/sweep2d_profile_sources.hpp>
#include <zima/kernel/placement_route.hpp>
#include <zima/kernel/surface_wrap.hpp>
#include <zima/kernel/viewer_wrap_charts.hpp>
#include <zima/kernel/wrapped_chart_image.hpp>
#include <zima/kernel/surface_continuation.hpp>
#include <zima/kernel/wrapped_image.hpp>
#include <zima/document/trajectory_point_release.hpp>
#include <zima/document/placement_reference_assignment.hpp>
#include "../../../common/datum_display.hpp"
#include <zima/document/derived_copy_json.hpp>
#include <zima/document/pattern_path.hpp>
#include "draft_preview.hpp"
#include "native_io_profile.hpp"
#include <array>
#include <cstring>
#include <zima/document/placement_surface.hpp>
#include <zima/document/placement_exact_surface.hpp>
#include <zima/kernel/exact_surface.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <zima/document/feature_rotation_span.hpp>
#include <zima/document/feature_rotation_axis.hpp>
#include <zima/document/native_read_capture.hpp>
#include <zima/document/holes.hpp>
#include <zima/document/bend.hpp>
#include <zima/document/line_bend.hpp>
#include <zima/document/flat.hpp>
#include <zima/document/sheet_profile.hpp>
#include <zima/document/sheet_state.hpp>
#include <zima/document/sheet_transition.hpp>
#include <zima/document/boundary_surface.hpp>
#include <zima/document/surface_sewing.hpp>
#include <zima/document/surface_thicken.hpp>
#include <zima/document/sheet_form_definition.hpp>
#include <zima/document/surface_intersection.hpp>
#include <zima/document/surface_trim.hpp>
#include <zima/document/general_surface.hpp>
#include <zima/document/loft.hpp>
#include <zima/document/named_views.hpp>
#include <zima/document/profile_serialization.hpp>
#include <zima/document/feature_serialization.hpp>
#include <zima/document/feature_rotation_limit.hpp>
#include <zima/kernel/rotation_target.hpp>
#include <zima/kernel/feature_side_identity.hpp>
#include <zima/kernel/profile_centerlines.hpp>
#include <zima/kernel/sheet_material.hpp>
#include <zima/kernel/sheet_branch.hpp>
#include <zima/kernel/feature_rotation_direction.hpp>
#include <zima/kernel/boolean_face_ancestry.hpp>
#include <zima/document/cache_storage.hpp>
#include <zima/document/dimension_layout_json.hpp>
#include <zima/document/appearance.hpp>
#include <zima/document/document_copy_json.hpp>
#include <zima/document/part_document.hpp>
#include <zima/document/part_format_conversion.hpp>
#include <zima/document/edge_treatment_selection.hpp>
#include <zima/document/feature_up_to.hpp>
#include <zima/document/solid_state_calculation.hpp>
#include <zima/document/relation_program.hpp>
#include <zima/document/placement_json.hpp>
#include <zima/document/container_origin_display.hpp>
#include <zima/document/sketch_placement.hpp>
#include <zima/document/feature_sketches.hpp>
#include <zima/kernel/curve_constraints.hpp>
#include <zima/document/profile_status.hpp>
#include <zima/sketcher/vector_profile.hpp>
#include <zima/sketcher/svg_geometry.hpp>
#include <list>
#include <zima/document/profile_targets.hpp>
#include <zima/document/sweep_inputs.hpp>
#include <zima/document/precision.hpp>
#include <zima/document/helical_geometry.hpp>
#include <zima/document/versioned_file.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/sketcher/curve_geometry.hpp>
#include <zima/sketcher/point_presentation.hpp>

#include <nlohmann/json.hpp>
#include <openssl/evp.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <charconv>
#include <cctype>
#include <cmath>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iterator>
#include <limits>
#include <numbers>
#include <random>
#include <set>
#include <stdexcept>
#include <sstream>
#include <string_view>
#include <unordered_set>
#include <unordered_map>

namespace zima::document {
namespace {

thread_local const CacheStorageSharedStrings* active_cache_storage_strings{};
thread_local const CacheStorageSharedArrays* active_cache_storage_arrays{};

class CacheStorageStringScope {
public:
    explicit CacheStorageStringScope(const CacheStorageSharedStrings* strings,
            const CacheStorageSharedArrays* arrays)
        : previous_(active_cache_storage_strings), previous_arrays_(active_cache_storage_arrays) {
        active_cache_storage_strings=strings;
        active_cache_storage_arrays=arrays;
    }
    ~CacheStorageStringScope() {
        active_cache_storage_strings=previous_;
        active_cache_storage_arrays=previous_arrays_;
    }
    CacheStorageStringScope(const CacheStorageStringScope&)=delete;
    CacheStorageStringScope& operator=(const CacheStorageStringScope&)=delete;
private:
    const CacheStorageSharedStrings* previous_{};
    const CacheStorageSharedArrays* previous_arrays_{};
};

// A persisted calculation belongs to the exact authored document, not to the
// last bits of temporary coordinates reconstructed by a platform math library.
// Stream the definition so a large frozen STEP is not duplicated for hashing.
std::string calculation_definition_fingerprint(const nlohmann::json& root) {
    struct DigestBuffer : std::streambuf {
        EVP_MD_CTX* context{EVP_MD_CTX_new()};
        DigestBuffer() {
            if (!context) throw std::bad_alloc();
            if (EVP_DigestInit_ex(context, EVP_sha256(), nullptr) != 1) {
                EVP_MD_CTX_free(context);
                throw std::runtime_error("Cannot initialize document fingerprint");
            }
        }
        ~DigestBuffer() override { EVP_MD_CTX_free(context); }
        std::streamsize xsputn(const char* data, std::streamsize size) override {
            return EVP_DigestUpdate(context, data, static_cast<std::size_t>(size)) == 1 ? size : 0;
        }
        int_type overflow(int_type value) override {
            if (traits_type::eq_int_type(value, traits_type::eof())) return traits_type::not_eof(value);
            const char byte = traits_type::to_char_type(value);
            return xsputn(&byte, 1) == 1 ? value : traits_type::eof();
        }
    } buffer;
    std::ostream output(&buffer);
    output.exceptions(std::ios::badbit | std::ios::failbit);
    output << "zima-part-definition-v1{";
    for (const auto& [key, value] : root.items()) {
        // A copied FORM retains its source name after identity remapping.
        // Renaming a document does not change calculated geometry or owners.
        if (key == "name" || key == "calculated_boundaries" || key == "calculation_definition_fingerprint") continue;
        // Library insertion direction does not change this Part's authored
        // skin geometry. The inserted SheetFormRequest hashes it explicitly.
        if (key == "form_outward") continue;
        if (key == "form_corner_finish") continue;
        // Sketcher camera presentation cannot invalidate calculated geometry.
        if (key == "sketch_views") continue;
        // Flexibility prepares transient motion from the nominal result. Its
        // controls/limits do not change authored material or its calculation.
        if (key == "flexibility") continue;
        if (key == "sketch_truss") continue; // Loads and supports do not change material.
        output << nlohmann::json(key) << ':';
        if (key == "history") {
            // This array is an entity table, not the modeling order. The INI
            // reader collects it in history_order; Body/history order is
            // persisted separately and remains part of the exact proof.
            std::vector<const nlohmann::json*> entities;
            for (const auto& entity : value) entities.push_back(&entity);
            std::sort(entities.begin(), entities.end(), [](const auto* a, const auto* b) {
                return a->at("id").template get<std::string>() < b->at("id").template get<std::string>();
            });
            output << '[';
            bool first = true;
            for (const auto* entity : entities) {
                if (!first) output << ',';
                output << *entity;
                first = false;
            }
            output << ']';
        } else output << value;
        output << ',';
    }
    output << '}';
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int size{};
    if (EVP_DigestFinal_ex(buffer.context, digest, &size) != 1)
        throw std::runtime_error("Cannot finish document fingerprint");
    std::ostringstream result;
    result << std::hex << std::setfill('0');
    for (unsigned int i = 0; i < size; ++i) result << std::setw(2) << static_cast<unsigned>(digest[i]);
    return result.str();
}

constexpr std::string_view legacy_final_body_cache_format{"zima-final-body-result-v1"};
constexpr std::string_view final_body_cache_format{"zima-final-body-result-v2"};

bool known_final_body_cache_format(std::string_view value) {
    // The v1 reader is temporary conversion support for the current authored
    // library and user projects. Newly written caches are always v2.
    return value==legacy_final_body_cache_format||value==final_body_cache_format;
}

nlohmann::json sheet_source_vector(kernel::Vec3 value) {
    return nlohmann::json::array({value.x,value.y,value.z});
}

kernel::Vec3 load_sheet_source_vector(const nlohmann::json& value) {
    if(!value.is_array()||value.size()!=3)throw std::runtime_error(
        "Invalid Sheet from Body source vector");
    kernel::Vec3 result{value.at(0).get<double>(),
        value.at(1).get<double>(),value.at(2).get<double>()};
    if(!std::isfinite(result.x)||!std::isfinite(result.y)||
            !std::isfinite(result.z))
        throw std::runtime_error(
            "Invalid Sheet from Body source vector");
    return result;
}

std::string_view sheet_source_face_role_name(SheetFromBodyFaceRole role) {
    switch(role) {
        case SheetFromBodyFaceRole::Skin:return "skin";
        case SheetFromBodyFaceRole::OppositeSkin:return "opposite_skin";
        case SheetFromBodyFaceRole::Adjacent:return "adjacent";
        case SheetFromBodyFaceRole::BendInner:return "bend_inner";
        case SheetFromBodyFaceRole::BendOuter:return "bend_outer";
    }
    throw std::runtime_error("Invalid Sheet from Body face role");
}

SheetFromBodyFaceRole load_sheet_source_face_role(
        std::string_view role) {
    if(role=="skin")return SheetFromBodyFaceRole::Skin;
    if(role=="opposite_skin")return SheetFromBodyFaceRole::OppositeSkin;
    if(role=="adjacent")return SheetFromBodyFaceRole::Adjacent;
    if(role=="bend_inner")return SheetFromBodyFaceRole::BendInner;
    if(role=="bend_outer")return SheetFromBodyFaceRole::BendOuter;
    throw std::runtime_error("Invalid Sheet from Body face role");
}

std::string_view sheet_source_edge_role_name(SheetFromBodyEdgeRole role) {
    switch(role) {
        case SheetFromBodyEdgeRole::Boundary:return "boundary";
        case SheetFromBodyEdgeRole::Entry:return "entry";
        case SheetFromBodyEdgeRole::Exit:return "exit";
    }
    throw std::runtime_error("Invalid Sheet from Body edge role");
}

SheetFromBodyEdgeRole load_sheet_source_edge_role(
        std::string_view role) {
    if(role=="boundary")return SheetFromBodyEdgeRole::Boundary;
    if(role=="entry")return SheetFromBodyEdgeRole::Entry;
    if(role=="exit")return SheetFromBodyEdgeRole::Exit;
    throw std::runtime_error("Invalid Sheet from Body edge role");
}

nlohmann::json serialize_sheet_source_reference(
        const kernel::FaceReference& reference) {
    return {{"owner_id",reference.owner_id},
        {"semantic_key",reference.semantic_key},
        {"instance_path",reference.instance_path}};
}

nlohmann::json serialize_sheet_source_reference(
        const kernel::EdgeReference& reference) {
    return {{"owner_id",reference.owner_id},
        {"semantic_key",reference.semantic_key},
        {"instance_path",reference.instance_path}};
}

kernel::FaceReference load_sheet_source_face_reference(
        const nlohmann::json& value) {
    return {value.at("owner_id").get<std::string>(),
        value.at("semantic_key").get<std::string>(),
        value.at("instance_path").get<std::string>()};
}

kernel::EdgeReference load_sheet_source_edge_reference(
        const nlohmann::json& value) {
    return {value.at("owner_id").get<std::string>(),
        value.at("semantic_key").get<std::string>(),
        value.at("instance_path").get<std::string>()};
}

nlohmann::json serialize_sheet_source_face_binding(
        const SheetFromBodyFaceBinding& face) {
    const auto& surface=face.last_valid_surface;
    return {
        {"reference",serialize_sheet_source_reference(face.reference)},
        {"role",sheet_source_face_role_name(face.role)},
        {"side",face.side},
        {"surface",{{"kind",surface.kind==
                kernel::SurfaceGeometry::Kind::Plane?"plane":"cylinder"},
            {"origin",sheet_source_vector(surface.origin)},
            {"axis",sheet_source_vector(surface.axis)},
            {"radial",sheet_source_vector(surface.radial)},
            {"radius",surface.radius},
            {"axial_min",surface.axial_min},
            {"axial_max",surface.axial_max},
            {"reversed",surface.reversed}}}};
}

SheetFromBodyFaceBinding load_sheet_source_face_binding(
        const nlohmann::json& encoded) {
    SheetFromBodyFaceBinding face;
    face.reference=load_sheet_source_face_reference(encoded.at("reference"));
    face.role=load_sheet_source_face_role(
        encoded.at("role").get<std::string>());
    face.side=encoded.at("side").get<int>();
    const auto& surface=encoded.at("surface");
    const auto surface_kind=surface.at("kind").get<std::string>();
    if(surface_kind!="plane"&&surface_kind!="cylinder")
        throw std::runtime_error(
            "Invalid Sheet from Body source surface kind");
    face.last_valid_surface.kind=surface_kind=="plane"
        ?kernel::SurfaceGeometry::Kind::Plane
        :kernel::SurfaceGeometry::Kind::Cylinder;
    face.last_valid_surface.origin=load_sheet_source_vector(
        surface.at("origin"));
    face.last_valid_surface.axis=load_sheet_source_vector(
        surface.at("axis"));
    face.last_valid_surface.radial=load_sheet_source_vector(
        surface.at("radial"));
    face.last_valid_surface.radius=surface.at("radius").get<double>();
    face.last_valid_surface.axial_min=surface.at("axial_min").get<double>();
    face.last_valid_surface.axial_max=surface.at("axial_max").get<double>();
    face.last_valid_surface.reversed=surface.at("reversed").get<bool>();
    return face;
}

nlohmann::json serialize_sheet_source_binding(
        const SheetFromBodyChildBinding& binding) {
    nlohmann::json faces=nlohmann::json::array();
    for(const auto& face:binding.faces)
        faces.push_back(serialize_sheet_source_face_binding(face));
    nlohmann::json edges=nlohmann::json::array();
    for(const auto& edge:binding.edges)
        edges.push_back({
            {"reference",serialize_sheet_source_reference(edge.reference)},
            {"role",sheet_source_edge_role_name(edge.role)},
            {"direction",edge.direction},
            {"last_valid_endpoints",nlohmann::json::array({
                sheet_source_vector(edge.last_valid_endpoints[0]),
                sheet_source_vector(edge.last_valid_endpoints[1])})}});
    return {{"feature_id",binding.feature_id},
        {"region_id",binding.region_id},
        {"kind",binding.bend?"bend":"flat"},
        {"root",binding.root},
        {"detached",binding.detached},
        {"references_valid",binding.references_valid},
        {"parent_feature_id",binding.parent_feature_id},
        {"ordinary_attachment",binding.ordinary_attachment},
        {"faces",std::move(faces)},
        {"edges",std::move(edges)}};
}

SheetFromBodyChildBinding load_sheet_source_binding(
        const nlohmann::json& value) {
    SheetFromBodyChildBinding result;
    result.feature_id=value.at("feature_id").get<std::string>();
    result.region_id=value.at("region_id").get<std::string>();
    const auto kind=value.at("kind").get<std::string>();
    if(kind!="flat"&&kind!="bend")throw std::runtime_error(
        "Invalid Sheet from Body child kind");
    result.bend=kind=="bend";
    result.root=value.at("root").get<bool>();
    result.detached=value.at("detached").get<bool>();
    result.references_valid=value.at("references_valid").get<bool>();
    result.parent_feature_id=value.at("parent_feature_id").get<std::string>();
    result.ordinary_attachment=value.at("ordinary_attachment").get<std::vector<ConstructionReference>>();
    for(const auto& encoded:value.at("faces"))
        result.faces.push_back(load_sheet_source_face_binding(encoded));
    for(const auto& encoded:value.at("edges")) {
        SheetFromBodyEdgeBinding edge;
        edge.reference=load_sheet_source_edge_reference(
            encoded.at("reference"));
        edge.role=load_sheet_source_edge_role(
            encoded.at("role").get<std::string>());
        edge.direction=encoded.at("direction").get<int>();
        const auto& endpoints=encoded.at("last_valid_endpoints");
        if(!endpoints.is_array()||endpoints.size()!=2)
            throw std::runtime_error(
                "Invalid Sheet from Body source edge endpoints");
        edge.last_valid_endpoints={load_sheet_source_vector(endpoints.at(0)),
            load_sheet_source_vector(endpoints.at(1))};
        result.edges.push_back(std::move(edge));
    }
    return result;
}

bool supports_final_body_cache(
        const std::vector<zima::kernel::HistoryOperation>& operations,
        const zima::kernel::BodyResult& final) {
    if(operations.empty())return false;
    std::size_t operation_index{};
    while(operation_index<operations.size()) {
        const auto& scope=operations[operation_index].body;
        if(scope.id.empty())return false;
        std::size_t end=operation_index+1;
        while(end<operations.size()&&operations[end].body.id==scope.id)++end;
        if(scope.source_id.empty()) {
            const auto found=final.body_boundaries.find(scope.id);
            if(found==final.body_boundaries.end()||found->second.size()!=end-operation_index)
                return false;
        } else if(end!=operation_index+1||!final.body_outputs.contains(scope.id))return false;
        operation_index=end;
    }
    return true;
}

std::vector<zima::kernel::BodyResult> restore_final_body_cache(
        zima::kernel::BodyResult final,
        const std::vector<zima::kernel::HistoryOperation>& operations) {
    if(!supports_final_body_cache(operations,final))
        throw std::runtime_error("Final calculated Body cache does not match document history");
    std::vector<zima::kernel::BodyResult> restored;
    restored.reserve(operations.size());
    std::size_t operation_index{};
    while(operation_index<operations.size()) {
        const auto& scope=operations[operation_index].body;
        std::size_t end=operation_index+1;
        while(end<operations.size()&&operations[end].body.id==scope.id)++end;
        if(scope.source_id.empty()) {
            const auto& local=final.body_boundaries.at(scope.id);
            restored.insert(restored.end(),local.begin(),local.end());
        } else restored.push_back(final.body_outputs.at(scope.id).get());
        operation_index=end;
    }
    if(restored.size()!=operations.size())
        throw std::runtime_error("Final calculated Body cache has invalid boundary count");
    // The document-level evaluator deliberately compacts every non-final
    // boundary after assembling the Body branches.  A branch's final local
    // packet can therefore contain its full original-reference database even
    // when the corresponding document boundary does not.  Reapply that
    // deterministic compaction so the reconstructed cache is byte-for-byte
    // equivalent to the evaluator output without invoking OCCT.
    for(std::size_t index=0;index+1<restored.size();++index) {
        if(restored[index].history_reference_coverage.empty())
            restored[index].mesh.original_references={};
        restored[index].incremental_history.reset();
    }
    restored.back()=std::move(final);
    return restored;
}

ExtrusionParameters::EndTarget resolved_extrusion_end_target(const PartDocument&,
    const HistoryContainer&,const ExtrusionParameters::EndTarget&,bool external_snapshot,bool allow_point=false,
    bool* native_point=nullptr);

// The opening depth is the axis/target-plane intersection, not the axial
// projection of an arbitrary picked corner on an inclined face.
double opening_target_depth(const ExtrusionParameters::EndTarget& target,
        const zima::kernel::Vec3& origin, const zima::kernel::Vec3& axis) {
    const zima::kernel::Vec3 delta{target.fallback_origin.x-origin.x,
        target.fallback_origin.y-origin.y,target.fallback_origin.z-origin.z};
    if (target.kind == EndTargetKind::Plane) {
        const auto& n=target.fallback_normal;
        const double denominator=n.x*axis.x+n.y*axis.y+n.z*axis.z;
        if (std::abs(denominator)<1e-12) return std::numeric_limits<double>::quiet_NaN();
        return (n.x*delta.x+n.y*delta.y+n.z*delta.z)/denominator;
    }
    return delta.x*axis.x+delta.y*axis.y+delta.z*axis.z;
}

// Origin must never visually change size on screen as the camera zooms or
// re-fits to newly-resolved feature geometry (Solid/Axis/Plane results are
// the only things that are allowed to change apparent size with zoom). Sizing
// Origin from the scene's bounding-box diagonal ("reference_scene_size")
// made it grow/shrink every time the fit-to-view radius changed for an
// unrelated reason (new body, new construction reference resolving, etc.),
// which is exactly the long-running reported bug. Origin sizes are therefore
// fixed, absolute constants, completely independent of the document's/scene's
// size: one plane size for the document's own Origin and a distinct plane size
// for every container's own editing-mode Origin (used identically for every
// ConstructionKind -- Point, Axis, Plane, ...), never derived from body
// geometry. Each axis length is deliberately derived from half of its Origin
// plane size so the arrow tip terminates exactly on the plane rectangle edge.
constexpr double kDocumentOriginPlaneSize = 10.0;
constexpr double kContainerOriginPlaneSize = presentation::container_origin_plane_size;
void append_reference_geometry(
    zima::kernel::ViewerReferenceGeometry& target,
    const zima::kernel::ViewerReferenceGeometry& source) {
    const auto vertex_offset = static_cast<std::uint32_t>(target.vertices.size());
    target.vertices.insert(target.vertices.end(),
        source.vertices.begin(), source.vertices.end());
    target.triangles.reserve(target.triangles.size() + source.triangles.size());
    for (const auto index : source.triangles) {
        target.triangles.push_back(vertex_offset + index);
    }
    target.triangle_references.insert(target.triangle_references.end(),
        source.triangle_references.begin(), source.triangle_references.end());
    target.edges.insert(target.edges.end(), source.edges.begin(), source.edges.end());
    target.points.insert(target.points.end(), source.points.begin(), source.points.end());
    target.axes.insert(target.axes.end(), source.axes.begin(), source.axes.end());
}

void append_reference_geometry(
    zima::kernel::ViewerReferenceGeometry& target,
    zima::kernel::ViewerReferenceGeometry&& source) {
    const auto vertex_offset = static_cast<std::uint32_t>(target.vertices.size());
    target.vertices.insert(target.vertices.end(),
        std::make_move_iterator(source.vertices.begin()),
        std::make_move_iterator(source.vertices.end()));
    target.triangles.reserve(target.triangles.size() + source.triangles.size());
    for (const auto index : source.triangles) {
        target.triangles.push_back(vertex_offset + index);
    }
    target.triangle_references.insert(target.triangle_references.end(),
        std::make_move_iterator(source.triangle_references.begin()),
        std::make_move_iterator(source.triangle_references.end()));
    target.edges.insert(target.edges.end(),
        std::make_move_iterator(source.edges.begin()),
        std::make_move_iterator(source.edges.end()));
    target.points.insert(target.points.end(),
        std::make_move_iterator(source.points.begin()),
        std::make_move_iterator(source.points.end()));
    target.axes.insert(target.axes.end(),
        std::make_move_iterator(source.axes.begin()),
        std::make_move_iterator(source.axes.end()));
}

zima::kernel::ViewerReferenceGeometry reference_geometry_delta(
    const zima::kernel::ViewerReferenceGeometry& current,
    const zima::kernel::ViewerReferenceGeometry& previous) {
    if (current.vertices.size() < previous.vertices.size() ||
        current.triangles.size() < previous.triangles.size() ||
        current.triangle_references.size() < previous.triangle_references.size() ||
        current.edges.size() < previous.edges.size() ||
        current.points.size() < previous.points.size() ||
        current.axes.size() < previous.axes.size()) {
        throw std::runtime_error(
            "Calculated reference geometry is not append-only");
    }
    zima::kernel::ViewerReferenceGeometry delta;
    delta.vertices.assign(current.vertices.begin() +
            static_cast<std::ptrdiff_t>(previous.vertices.size()),
        current.vertices.end());
    delta.triangles.reserve(current.triangles.size() - previous.triangles.size());
    for (auto iterator = current.triangles.begin() +
             static_cast<std::ptrdiff_t>(previous.triangles.size());
         iterator != current.triangles.end(); ++iterator) {
        if (*iterator < previous.vertices.size()) {
            throw std::runtime_error(
                "Calculated reference delta points into its prefix");
        }
        delta.triangles.push_back(
            *iterator - static_cast<std::uint32_t>(previous.vertices.size()));
    }
    delta.triangle_references.assign(current.triangle_references.begin() +
            static_cast<std::ptrdiff_t>(previous.triangle_references.size()),
        current.triangle_references.end());
    delta.edges.assign(current.edges.begin() +
            static_cast<std::ptrdiff_t>(previous.edges.size()),
        current.edges.end());
    delta.points.assign(current.points.begin() +
            static_cast<std::ptrdiff_t>(previous.points.size()),
        current.points.end());
    delta.axes.assign(current.axes.begin() +
            static_cast<std::ptrdiff_t>(previous.axes.size()),
        current.axes.end());
    return delta;
}

std::string make_id() {
    return zima::kernel::make_stable_id();
}

// Rotates `value` by `rotation` (RX/RY/RZ, in degrees, applied in X-then-Y-
// then-Z order) -- the same composition every ConstructionObject
// orientation frame uses (see e.g. construction_viewer_mesh()'s identical,
// separately-scoped `rotated` lambda). Shared here so
// resolve_sketch_plane_reference() can derive a Sketch's FRONT/TOP in-plane
// axes from a referenced Plane container's object.rotation the exact same
// way its own displayed quad is drawn.
zima::kernel::Vec3 rotated_vector(
    zima::kernel::Vec3 value, const zima::kernel::Vec3& rotation) {
    constexpr double radians = std::numbers::pi / 180.0;
    const double cx = std::cos(rotation.x * radians);
    const double sx = std::sin(rotation.x * radians);
    const double cy = std::cos(rotation.y * radians);
    const double sy = std::sin(rotation.y * radians);
    const double cz = std::cos(rotation.z * radians);
    const double sz = std::sin(rotation.z * radians);
    value = {value.x, cx * value.y - sx * value.z,
        sx * value.y + cx * value.z};
    value = {cy * value.x + sy * value.z, value.y,
        -sy * value.x + cy * value.z};
    return zima::kernel::Vec3{cz * value.x - sz * value.y,
        sz * value.x + cz * value.y, value.z};
}

// Derivatives of one global, chord-length-parameterized cubic interpolation.
// Automatic end conditions are natural (zero curvature), so the last span is
// influenced by the complete point sequence instead of being forced onto the
// last point-to-point chord. A checked point direction replaces only that
// point's derivative equation with its persisted local Origin axis.
//
// View, Sweep Bezier controls and Sweep profile planes all consume this one
// result. The displayed trajectory therefore reaches every selected Point
// exactly and cannot acquire a different terminal direction in the kernel.
std::vector<zima::kernel::Vec3> ordinary_curve3d_spline_derivatives(
    const ConstructionObject& curve) {
    using Vec3 = zima::kernel::Vec3;
    const std::size_t count = curve.curve_points.size();
    if (count < 2) return std::vector<Vec3>(count);
    const auto subtract = [](const Vec3& first, const Vec3& second) {
        return Vec3{first.x-second.x, first.y-second.y, first.z-second.z};
    };
    const auto add = [](const Vec3& first, const Vec3& second) {
        return Vec3{first.x+second.x, first.y+second.y, first.z+second.z};
    };
    const auto scale = [](const Vec3& value, double factor) {
        return Vec3{value.x*factor, value.y*factor, value.z*factor};
    };
    const auto explicit_direction = [&](std::size_t index)
            -> std::optional<Vec3> {
        const auto& point = curve.curve_points[index];
        if (!point.curve_tangent_enabled ||
            point.curve_tangent == Curve3DTangentMode::Automatic) {
            return std::nullopt;
        }
        Vec3 axis;
        double sign = 1.0;
        switch (point.curve_tangent) {
            case Curve3DTangentMode::PositiveX: axis = {1,0,0}; break;
            case Curve3DTangentMode::NegativeX:
                axis = {1,0,0}; sign = -1.0; break;
            case Curve3DTangentMode::PositiveY: axis = {0,1,0}; break;
            case Curve3DTangentMode::NegativeY:
                axis = {0,1,0}; sign = -1.0; break;
            case Curve3DTangentMode::PositiveZ: axis = {0,0,1}; break;
            case Curve3DTangentMode::NegativeZ:
                axis = {0,0,1}; sign = -1.0; break;
            case Curve3DTangentMode::Automatic: return std::nullopt;
        }
        return scale(rotated_vector(axis, point.rotation), sign);
    };

    std::vector<double> intervals(count - 1);
    std::vector<Vec3> slopes(count - 1);
    for (std::size_t index = 0; index + 1 < count; ++index) {
        const auto delta = subtract(curve.curve_points[index + 1].origin,
            curve.curve_points[index].origin);
        intervals[index] = std::hypot(std::hypot(delta.x, delta.y), delta.z);
        if (!std::isfinite(intervals[index]) || intervals[index] <= 1.0e-12) {
            return std::vector<Vec3>(count);
        }
        slopes[index] = scale(delta, 1.0 / intervals[index]);
    }

    std::vector<double> lower(count), diagonal(count), upper(count);
    std::vector<Vec3> right(count);
    for (std::size_t index = 0; index < count; ++index) {
        if (const auto direction = explicit_direction(index)) {
            diagonal[index] = 1.0;
            right[index] = *direction;
        } else if (index == 0) {
            diagonal[index] = 2.0;
            upper[index] = 1.0;
            right[index] = scale(slopes.front(), 3.0);
        } else if (index + 1 == count) {
            lower[index] = 1.0;
            diagonal[index] = 2.0;
            right[index] = scale(slopes.back(), 3.0);
        } else {
            const double previous = intervals[index - 1];
            const double next = intervals[index];
            lower[index] = next;
            diagonal[index] = 2.0 * (previous + next);
            upper[index] = previous;
            right[index] = scale(add(
                scale(slopes[index - 1], next),
                scale(slopes[index], previous)), 3.0);
        }
    }

    for (std::size_t index = 1; index < count; ++index) {
        if (std::abs(diagonal[index - 1]) <= 1.0e-15) {
            return std::vector<Vec3>(count);
        }
        const double factor = lower[index] / diagonal[index - 1];
        diagonal[index] -= factor * upper[index - 1];
        right[index] = subtract(
            right[index], scale(right[index - 1], factor));
    }
    if (std::abs(diagonal.back()) <= 1.0e-15) {
        return std::vector<Vec3>(count);
    }
    std::vector<Vec3> derivatives(count);
    derivatives.back() = scale(right.back(), 1.0 / diagonal.back());
    for (std::size_t reverse = count - 1; reverse > 0; --reverse) {
        const std::size_t index = reverse - 1;
        if (std::abs(diagonal[index]) <= 1.0e-15) {
            return std::vector<Vec3>(count);
        }
        derivatives[index] = scale(subtract(right[index],
            scale(derivatives[index + 1], upper[index])),
            1.0 / diagonal[index]);
    }
    return derivatives;
}

using IniSections = std::map<std::string, std::map<std::string, std::string>>;

std::string trim_ini(std::string value) {
    const auto first = value.find_first_not_of(" \t\r");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r");
    value.erase(last+1);if(first!=0)value.erase(0,first);return value;
}

IniSections read_ini(const std::filesystem::path& path) {
    std::ifstream input(native_file_io_path(path),std::ios::binary);
    if (!input) {
        throw std::runtime_error("Cannot open document: " + path_to_utf8(path));
    }
    IniSections result;
    std::string line;
    std::string section;
    const auto consume_line = [&] {
        line = trim_ini(std::move(line));
        if (line.empty() || line.front() == '#' || line.front() == ';') {line.clear();return;}
        if (line.front() == '[' && line.back() == ']') {
            section = trim_ini(line.substr(1, line.size() - 2));
            if (section.empty()) throw std::runtime_error("Invalid INI section");
            result.try_emplace(section);
            line.clear();return;
        }
        const auto separator = line.find('=');
        if (section.empty() || separator == std::string::npos) {
            throw std::runtime_error("Invalid INI document line");
        }
        auto key=trim_ini(line.substr(0,separator));line.erase(0,separator+1);
        result[section][std::move(key)] = trim_ini(std::move(line));line.clear();
    };
    std::array<char,65536> buffer;
    while(input) {
        input.read(buffer.data(),buffer.size());const auto count=static_cast<std::size_t>(input.gcount());
        for(std::size_t offset=0;offset<count;) {
            const auto* first=buffer.data()+offset;const auto* end=static_cast<const char*>(std::memchr(first,'\n',count-offset));
            const auto length=end?static_cast<std::size_t>(end-first):count-offset;
            line.append(first,length);offset+=length+(end?1:0);if(end)consume_line();
        }
    }
    if(!line.empty())consume_line();
    if (!input.eof()) throw std::runtime_error("Cannot read document: " + path_to_utf8(path));
    return result;
}

const std::string& ini_required(
    const IniSections& ini, const std::string& section, const std::string& key) {
    const auto found_section = ini.find(section);
    if (found_section == ini.end()) {
        throw std::runtime_error("Missing INI section [" + section + "]");
    }
    const auto found = found_section->second.find(key);
    if (found == found_section->second.end()) {
        throw std::runtime_error("Missing INI key " + section + "." + key);
    }
    return found->second;
}

std::string ini_value(
    const IniSections& ini, const std::string& section, const std::string& key,
    std::string fallback = {}) {
    const auto found_section = ini.find(section);
    if (found_section == ini.end()) return fallback;
    const auto found = found_section->second.find(key);
    return found == found_section->second.end() ? fallback : found->second;
}

std::string json_text(const nlohmann::json& value) {
    return value.is_string() ? value.get<std::string>() :
        value.is_boolean() ? (value.get<bool>() ? "true" : "false") :
        value.dump();
}

std::string feature_entity_kind(const std::string& type) {
    if (type == "box" || type == "cylinder" || type == "sphere" ||
        type == "cone" || type == "pyramid" || type == "wedge") return type;
    if (type == "extrusion") return "protrusion";
    if (type == "revolution") return "revolve";
    return type;
}

const char* step_topology_kind_name(
    zima::kernel::StepRequest::TopologyIdentity::Kind kind) {
    using Kind = zima::kernel::StepRequest::TopologyIdentity::Kind;
    switch (kind) {
    case Kind::Face: return "face";
    case Kind::Edge: return "edge";
    case Kind::Vertex: return "vertex";
    }
    throw std::invalid_argument("Invalid STEP topology kind");
}

zima::kernel::StepRequest::TopologyIdentity::Kind step_topology_kind(
    const std::string& name) {
    using Kind = zima::kernel::StepRequest::TopologyIdentity::Kind;
    if (name == "face") return Kind::Face;
    if (name == "edge") return Kind::Edge;
    if (name == "vertex") return Kind::Vertex;
    throw std::runtime_error("Invalid persisted STEP topology kind");
}

const char* fillet_mode_name(EdgeTreatmentParameters::FilletMode mode) {
    using Mode = EdgeTreatmentParameters::FilletMode;
    switch (mode) {
    case Mode::Constant: return "constant";
    case Mode::Linear: return "linear";
    }
    throw std::invalid_argument("Invalid Fillet mode");
}

EdgeTreatmentParameters::FilletMode fillet_mode(const std::string& name) {
    using Mode = EdgeTreatmentParameters::FilletMode;
    if (name == "constant") return Mode::Constant;
    if (name == "linear") return Mode::Linear;
    throw std::runtime_error("Invalid persisted Fillet mode");
}

const char* chamfer_mode_name(EdgeTreatmentParameters::ChamferMode mode) {
    using Mode = EdgeTreatmentParameters::ChamferMode;
    switch (mode) {
    case Mode::EqualDistance: return "equal_distance";
    case Mode::TwoDistances: return "two_distances";
    case Mode::DistanceAngle: return "distance_angle";
    }
    throw std::invalid_argument("Invalid Chamfer mode");
}

EdgeTreatmentParameters::ChamferMode chamfer_mode(const std::string& name) {
    using Mode = EdgeTreatmentParameters::ChamferMode;
    if (name == "equal_distance") return Mode::EqualDistance;
    if (name == "two_distances") return Mode::TwoDistances;
    if (name == "distance_angle") return Mode::DistanceAngle;
    throw std::runtime_error("Invalid persisted Chamfer mode");
}

const char* edge_treatment_calculation_method_name(
        EdgeTreatmentParameters::CalculationMethod method) {
    using Method=EdgeTreatmentParameters::CalculationMethod;
    switch(method) {
    case Method::Automatic:return "automatic";
    case Method::Zima:return "zima";
    case Method::Occt:return "occt";
    }
    throw std::invalid_argument(
        "Invalid edge-treatment calculation method");
}

EdgeTreatmentParameters::CalculationMethod
edge_treatment_calculation_method(const std::string& name) {
    using Method=EdgeTreatmentParameters::CalculationMethod;
    if(name=="automatic")return Method::Automatic;
    if(name=="zima")return Method::Zima;
    if(name=="occt")return Method::Occt;
    throw std::runtime_error(
        "Invalid persisted edge-treatment calculation method");
}

const char* edge_treatment_route_end_mode_name(
        EdgeTreatmentParameters::RouteEndMode mode) {
    using Mode=EdgeTreatmentParameters::RouteEndMode;
    switch(mode) {
    case Mode::NoCut:return "no_cut";
    case Mode::Cut:return "cut";
    case Mode::RoundedJoin:return "rounded_join";
    case Mode::RoundedArc:return "rounded_arc";
    }
    throw std::invalid_argument("Invalid edge-treatment route-end mode");
}

EdgeTreatmentParameters::RouteEndMode edge_treatment_route_end_mode(
        const std::string& name) {
    using Mode=EdgeTreatmentParameters::RouteEndMode;
    if(name=="no_cut")return Mode::NoCut;
    if(name=="cut")return Mode::Cut;
    if(name=="rounded_join")return Mode::RoundedJoin;
    if(name=="rounded_arc")return Mode::RoundedArc;
    throw std::runtime_error(
        "Invalid persisted edge-treatment route-end mode");
}

zima::kernel::EdgeTreatmentRouteEndMode kernel_route_end_mode(
        EdgeTreatmentParameters::RouteEndMode mode) {
    using DocumentMode=EdgeTreatmentParameters::RouteEndMode;
    using KernelMode=zima::kernel::EdgeTreatmentRouteEndMode;
    switch(mode) {
    case DocumentMode::NoCut:return KernelMode::NoCut;
    case DocumentMode::Cut:return KernelMode::Cut;
    case DocumentMode::RoundedJoin:return KernelMode::RoundedJoin;
    case DocumentMode::RoundedArc:return KernelMode::RoundedArc;
    }
    throw std::invalid_argument("Invalid edge-treatment route-end mode");
}

zima::kernel::EdgeTreatmentCalculationMethod kernel_calculation_method(
        EdgeTreatmentParameters::CalculationMethod method) {
    using DocumentMethod=EdgeTreatmentParameters::CalculationMethod;
    using KernelMethod=zima::kernel::EdgeTreatmentCalculationMethod;
    switch(method) {
    case DocumentMethod::Automatic:return KernelMethod::Automatic;
    case DocumentMethod::Zima:return KernelMethod::Zima;
    case DocumentMethod::Occt:return KernelMethod::Occt;
    }
    throw std::invalid_argument(
        "Invalid edge-treatment calculation method");
}

bool valid_edge_treatment_values(
    FeatureKind kind, const EdgeTreatmentParameters& parameters) {
    if (parameters.route_end_faces.size() > parameters.routes.size() ||
        std::ranges::any_of(parameters.route_end_faces,
            [](const auto& ends) {
                return (ends.first_vertex.valid()&&
                        !ends.first_vertex.instance_path.empty())||
                    (ends.last_vertex.valid()&&
                        !ends.last_vertex.instance_path.empty())||
                    (ends.first_mode!=
                            EdgeTreatmentParameters::RouteEndMode::NoCut&&
                        !ends.first_vertex.valid())||
                    (ends.last_mode!=
                            EdgeTreatmentParameters::RouteEndMode::NoCut&&
                        !ends.last_vertex.valid())||
                    (ends.first.valid() &&
                        !ends.first.instance_path.empty()) ||
                    (ends.last.valid() &&
                        !ends.last.instance_path.empty());
            })) return false;
    if (!std::isfinite(parameters.primary_size) ||
        parameters.primary_size <= 0.0) return false;
    if (kind == FeatureKind::Fillet) {
        if (parameters.fillet_mode !=
            EdgeTreatmentParameters::FilletMode::Linear) return true;
        return std::isfinite(parameters.secondary_size) &&
            parameters.secondary_size > 0.0 &&
            parameters.route_start_vertices.size() == parameters.routes.size() &&
            std::ranges::all_of(parameters.route_start_vertices,
                [](const auto& vertex) {
                    return vertex.valid() && vertex.instance_path.empty();
                });
    }
    if (kind != FeatureKind::Chamfer) return false;
    if (parameters.chamfer_mode ==
        EdgeTreatmentParameters::ChamferMode::TwoDistances) {
        return std::isfinite(parameters.secondary_size) &&
            parameters.secondary_size > 0.0;
    }
    if (parameters.chamfer_mode ==
        EdgeTreatmentParameters::ChamferMode::DistanceAngle) {
        return std::isfinite(parameters.angle_degrees) &&
            parameters.angle_degrees > 0.0 &&
            parameters.angle_degrees < 180.0;
    }
    return true;
}

// The persisted `combine_mode` field must match Python's `CombineMode` enum
// values ("0", "+", "-"), while the JSON `combine` field keeps the readable
// "add"/"subtract" spelling used elsewhere in this file.
std::string combine_mode_value(const std::string& combine) {
    if (combine == "subtract") return "-";
    if (combine == "add") return "+";
    return "0";
}

std::string feature_container_type(const std::string& type) {
    const auto kind = feature_entity_kind(type);
    std::string result;
    result.reserve(kind.size());
    for (const auto character : kind) {
        result.push_back(static_cast<char>(std::toupper(
            static_cast<unsigned char>(character))));
    }
    return result;
}

bool construction_reference_is_plane_like(
    const ConstructionReference& reference) {
    return reference.semantic_key == "plane" ||
        reference.semantic_key.starts_with("origin:plane:");
}

std::optional<std::string_view> construction_reference_origin_plane_key(
    const ConstructionReference& reference) {
    if (reference.semantic_key == "origin:plane:xy" ||
        reference.semantic_key == "plane:xy") return "xy";
    if (reference.semantic_key == "origin:plane:yz" ||
        reference.semantic_key == "plane:yz") return "yz";
    if (reference.semantic_key == "origin:plane:xz" ||
        reference.semantic_key == "plane:xz") return "xz";
    return std::nullopt;
}

bool construction_references_match_origin_plane_triad(
    const std::vector<std::reference_wrapper<const ConstructionReference>>& references) {
    if (references.size() < 3) return false;
    std::optional<std::string> owner_id;
    bool has_xy = false;
    bool has_yz = false;
    bool has_xz = false;
    for (const auto& wrapped : references) {
        const auto& reference = wrapped.get();
        const auto plane_key = construction_reference_origin_plane_key(reference);
        if (!plane_key) return false;
        if (!owner_id) owner_id = reference.owner_id;
        if (reference.owner_id != *owner_id) return false;
        has_xy = has_xy || *plane_key == "xy";
        has_yz = has_yz || *plane_key == "yz";
        has_xz = has_xz || *plane_key == "xz";
    }
    return has_xy && has_yz && has_xz;
}

void add_common_entity_fields(
    std::map<std::string, std::string>& section,
    const std::string& id, const std::string& name, const std::string& kind,
    const std::string& combine, bool suppressed,
    const Placement& placement = {}) {
    section["id"] = id;
    section["name"] = name;
    section["kind"] = kind;
    section["combine_mode"] = combine;
    section["x"] = std::to_string(placement.x);
    section["y"] = std::to_string(placement.y);
    section["z"] = std::to_string(placement.z);
    section["rx"] = std::to_string(placement.rotation_x);
    section["ry"] = std::to_string(placement.rotation_y);
    section["rz"] = std::to_string(placement.rotation_z);
    section["user_visible"] = "true";
    section["suppressed"] = suppressed ? "true" : "false";
    section["tree_exposure"] = "public";
    section["show_auxiliary_geometry"] = "false";
}

void add_json_parameters(
    std::map<std::string, std::string>& section, const nlohmann::json& value) {
    for (auto it = value.begin(); it != value.end(); ++it) {
        if (it.key() == "id" || it.key() == "name" || it.key() == "type" ||
            it.key() == "combine" || it.key() == "suppressed" ||
            it.key() == "container_origin" || it.key() == "placement" ||
            // Large immutable payloads live in param.cpp_history only.  A raw
            // B-Rep is multiline and is neither an editable feature parameter
            // nor valid as a duplicate INI scalar.
            it.key() == "frozen_brep" || it.key() == "sketch_serialized" ||
            it.key() == "chamfer_sketch_serialized" ||
            it.key() == "tip_sketch_serialized") {
            continue;
        }
        section["param." + it.key()] = json_text(it.value());
    }
}

nlohmann::json read_part_ini(const std::filesystem::path& path,
        std::optional<NativeCalculatedCache>* native_cache = nullptr,
        CacheStorageSharedStrings* shared_strings = nullptr,
        CacheStorageSharedArrays* shared_arrays = nullptr) {
    NativeIoProfile profile("Part read");
    auto ini = read_ini(path);
    profile.phase("INI scan");
    const auto native_format=ini_value(ini, "Document", "format_version");
    const int payload_version=PartFormatConversion::payload_version(native_format);
    nlohmann::json root = {
        {"format", "zima-cad-cpp"},
        {"format_version", payload_version},
        {"document_id", ini_required(ini, "Document", "document_id")},
        {"type", ini_value(ini, "Document", "type", "part")},
        {"name", ini_value(ini, "Document", "name", "Nový díl")},
        {"family", nlohmann::json::parse(ini_required(ini,"Document","family"))},
        {"family_table", ini_value(ini, "Document", "family_table",
            "{\"bindings\":{},\"columns\":[],\"instances\":[]}")},
        {"named_views", ini_value(ini, "Document", "named_views", "[]")},
        {"sketch_views", ini_value(ini, "Document", "sketch_views", "{}")},
        {"sections", nlohmann::json::parse(ini_value(ini,"Document","sections","[]"))},
        {"measurements", nlohmann::json::parse(ini_value(ini,"Document","measurements","[]"))},
        {"symbol_annotations",nlohmann::json::parse(ini_value(ini,"Document","symbol_annotations","[]"))},
        {"symbol_editor_definition",nlohmann::json::parse(ini_value(ini,"Document","symbol_editor_definition","null"))},
        {"form_outward",nlohmann::json::parse(ini_value(ini,"Document","form_outward","false"))},
        {"form_corner_finish",nlohmann::json::parse(ini_value(ini,"Document","form_corner_finish","false"))},
        {"body_properties", nlohmann::json::parse(ini_value(ini,"Document","body_properties"))},
        {"flexibility",nlohmann::json::parse(ini_required(ini,"Document","flexibility"))},
        {"dimension_layouts", nlohmann::json::parse(ini_value(ini,"Document","dimension_layouts","[]"))},
        {"dimension_identifiers", nlohmann::json::parse(ini_required(ini, "Document", "dimension_identifiers"))},
        {"reference_errors", nlohmann::json::parse(ini_required(ini,"Document","reference_errors"))},
        {"removed_reference_states",nlohmann::json::parse(ini_value(ini,"Document","removed_reference_states","{}"))},
        {"body_history", nlohmann::json::parse(ini_required(ini, "Document", "body_history"))},
        {"body_color", ini_value(ini, "Document", "body_color", "#B9C2CC")},
        {"face_colors", nlohmann::json::object()},
        {"surface_wire_visibility", nlohmann::json::parse(ini_value(ini,"Document","surface_wire_visibility","{}"))},
        {"appearance", ini_value(ini, "Document", "appearance", "{}")},
        {"user_parameters", nlohmann::json::object()},
        {"user_parameter_order", nlohmann::json::array()},
        {"user_parameter_labels", nlohmann::json::object()},
        {"user_parameter_values", nlohmann::json::object()},
        {"relations", ""},
        {"document_units", nlohmann::json::object()},
        {"document_precision", nlohmann::json::object()},
        {"physical_parameters", nlohmann::json::object()},
        {"physical_parameter_units", nlohmann::json::object()},
        {"material_parameter_descriptions", nlohmann::json::object()},
        {"history", nlohmann::json::array()},
        {"sketches", nlohmann::json::array()},
        {"constructions", nlohmann::json::array()},
        {"history_order", nlohmann::json::array()},
        {"history_cursor", 0},
        {"calculated_boundaries", nlohmann::json::array()},
    };
    if(payload_version>=85)root["calculated_scope"]=nlohmann::json::parse(
        ini_required(ini,"Document","calculated_scope"));
    if(payload_version>=86)root["sketch_truss"]=nlohmann::json::parse(ini_required(ini,"Document","sketch_truss"));
    const auto tooling=nlohmann::json::parse(ini_value(ini,"Document","bending_tool_default","null"));
    if(!tooling.is_null())root["bending_tool_default"]=tooling;
    const auto copy_section = [&](const char* section_name, const char* root_name) {
        const auto found = ini.find(section_name);
        if (found == ini.end()) return;
        for (const auto& [key, value] : found->second) root[root_name][key] = value;
    };
    copy_section("DocumentUnits", "document_units");
    copy_section("DocumentPrecision", "document_precision");
    copy_section("FaceColors", "face_colors");
    copy_section("MaterialProperties", "physical_parameters");
    if (ini.contains("Material")) {
        const auto material_name = ini_value(ini, "Material", "Name");
        if (!material_name.empty()) {
            root["physical_parameters"]["MATERIAL_NAME"] = material_name;
        }
    }
    copy_section("MaterialUnits", "physical_parameter_units");
    if (const auto found = ini.find("Relations"); found != ini.end() &&
        found->second.contains("Data")) {
        root["relations"] = nlohmann::json::parse(found->second.at("Data"));
    }
    if (const auto found = ini.find("UserParameters"); found != ini.end()) {
        if (const auto order = found->second.find("Order");
            order != found->second.end()) {
            std::stringstream values(order->second);
            std::string value;
            while (std::getline(values, value, ',')) {
                value = trim_ini(std::move(value));
                if (!value.empty()) root["user_parameter_order"].push_back(value);
            }
        }
    }
    const auto read_language_map = [&](const char* section_name, const char* root_name) {
        const auto found = ini.find(section_name);
        if (found == ini.end()) return;
        for (const auto& [key, value] : found->second) {
            const auto separator = key.rfind('\\');
            const auto parameter = separator == std::string::npos
                ? key : key.substr(0, separator);
            const auto language = separator == std::string::npos
                ? std::string{} : key.substr(separator + 1);
            root[root_name][parameter][language] = value;
            if (std::string_view(root_name) == "user_parameter_values" &&
                language.empty()) {
                root["user_parameters"][parameter] = value;
            }
        }
    };
    read_language_map("UserParameterLabels", "user_parameter_labels");
    root["user_parameter_values"]=nlohmann::json::parse(ini_value(ini,"UserParameterValues","Data","{}"));
    for(const auto& [name,values]:root.at("user_parameter_values").items())
        if(values.contains(""))root["user_parameters"][name]=values.at("");
    read_language_map("MaterialDescriptions", "material_parameter_descriptions");

    const auto containers = ini_value(ini, "Containers", "items");
    std::stringstream ids(containers);
    std::string id;
    while (std::getline(ids, id, ',')) {
        id = trim_ini(std::move(id));
        if (id.empty()) continue;
        const auto section = "Container." + id;
        const auto role = ini_value(ini, section, "param.cpp_kind");
        if (role == "history") {
            root["history"].push_back(nlohmann::json::parse(
                ini_required(ini, section, "param.cpp_history")));
            root["history_order"].push_back({
                {"kind", "feature"}, {"id", id}});
        } else if (role == "sketch") {
            auto native_sketch = ini_value(ini, "Entity." + id + ":sketch", "param.cpp_sketch");
            if (native_sketch.empty()) {
                native_sketch = ini_value(ini, "Entity." + id, "param.cpp_sketch");
            }
            if (native_sketch.empty()) {
                native_sketch = ini_required(ini, section, "param.cpp_sketch");
            }
            root["sketches"].push_back(nlohmann::json::parse(native_sketch));
            root["history_order"].push_back({
                {"kind", "sketch"}, {"id", id}});
        } else if (role == "construction") {
            root["constructions"].push_back(nlohmann::json::parse(
                ini_required(ini, section, "param.cpp_construction")));
            root["history_order"].push_back({
                {"kind", "construction"}, {"id", id}});
        }
    }
    // Sketches owned by a Sketch/Extrusion/Revolution history container are
    // nested model data, not independent history entries. Persist them in a
    // dedicated index so the INI transport does not depend on history_order
    // to discover them. Standalone sketches may also be present in the index;
    // avoid duplicating those already read from a legacy-style container row.
    std::unordered_set<std::string> loaded_sketch_ids;
    for (const auto& sketch : root["sketches"]) {
        loaded_sketch_ids.insert(sketch.at("id").get<std::string>());
    }
    std::stringstream sketch_ids(ini_value(ini, "Sketches", "items"));
    std::map<std::string,std::size_t> sketch_order;
    while (std::getline(sketch_ids, id, ',')) {
        id = trim_ini(std::move(id));
        if (id.empty()) continue;
        sketch_order.emplace(id,sketch_order.size());
        if (loaded_sketch_ids.contains(id)) continue;
        const auto serialized = ini_required(ini, "Sketch." + id, "data");
        auto sketch = nlohmann::json::parse(serialized);
        if (sketch.at("id").get<std::string>() != id) {
            throw std::runtime_error("Sketch index ID does not match Sketch data");
        }
        root["sketches"].push_back(std::move(sketch));
        loaded_sketch_ids.insert(id);
    }
    // The explicit Sketch index records the authored entity-table order.
    // History traversal discovers standalone Sketches before owned profiles;
    // restore the persisted order before checking the exact definition proof.
    std::stable_sort(root["sketches"].begin(),root["sketches"].end(),[&](const auto& a,const auto& b) {
        const auto rank=[&](const auto& sketch) {
            const auto found=sketch_order.find(sketch.at("id").template get<std::string>());
            return found==sketch_order.end()?sketch_order.size():found->second;
        };
        return rank(a)<rank(b);
    });
    if (const auto cursor = ini_value(ini, "Document", "history_cursor");
        !cursor.empty()) {
        root["history_cursor"] = std::stoull(cursor);
    }
    if (const auto found = ini.find("CachedBodies"); found != ini.end() && [&] {
        const auto encoding=ini_value(ini,"CachedBodies","encoding");
        return encoding=="zima-shared-body-results-v1"||
            encoding=="zima-shared-body-results-v2"||
            encoding==legacy_final_body_cache_format||
            encoding==final_body_cache_format;
    }()) {
        auto& cache=ini.at("CachedBodies");const auto stored=cache.find("data");
        const std::string empty;const auto& data=stored==cache.end()?empty:stored->second;
        profile.phase("definition decode");
        if (!data.empty()) {
            auto storage=nlohmann::json::parse(data);profile.phase("cache JSON parse");
            root["calculated_boundaries"] = shared_strings
                ?unpack_cache_storage(std::move(storage),shared_strings,shared_arrays)
                :unpack_cache_storage(std::move(storage));
            profile.phase("cache expansion");
        }
        root["calculation_definition_fingerprint"] = ini_required(ini, "CachedBodies", "definition_fingerprint");
        if(native_cache&&stored!=cache.end()&&!stored->second.empty())
            *native_cache=NativeCalculatedCache{
                ini_value(ini,"CachedBodies","encoding"),
                ini_required(ini,"CachedBodies","definition_fingerprint"),
                std::make_shared<const std::string>(std::move(stored->second))};
    }
    return root;
}

NativeCalculatedCachePtr write_part_ini(
    nlohmann::json root, const std::filesystem::path& path,
    NativeCalculatedCachePtr reuse = {},std::size_t operation_count = 0,
    std::string final_source_fingerprint = {}, const CacheStorageSources* cache_sources = nullptr) {
    NativeIoProfile profile("Part write");
    IniSections ini;
    ini["Document"] = {
        {"format_version", "67"},
        {"sketch_truss",root.at("sketch_truss").dump()},
        {"calculated_scope",root.at("calculated_scope").dump()},
        {"calculated_definition", "zima-part-definition-sha256-v1"},
        {"type", "part"},
        {"document_id", root.at("document_id").get<std::string>()},
        {"name", root.at("name").get<std::string>()},
        {"family", root.at("family").dump()},
        {"family_table", root.at("family_table").get<std::string>()},
        {"named_views", root.value("named_views", std::string("[]"))},
        {"sketch_views", root.value("sketch_views", std::string("{}"))},
        {"sections", root.value("sections",nlohmann::json::array()).dump()},
        {"measurements", root.value("measurements",nlohmann::json::array()).dump()},
        {"symbol_annotations",root.value("symbol_annotations",nlohmann::json::array()).dump()},
        {"symbol_editor_definition",root.at("symbol_editor_definition").dump()},
        {"form_outward",root.value("form_outward",false)?"true":"false"},
        {"form_corner_finish",root.value("form_corner_finish",false)?"true":"false"},
        {"bending_tool_default",root.value("bending_tool_default",nlohmann::json(nullptr)).dump()},
        {"body_properties", root.at("body_properties").dump()},
        {"flexibility",root.at("flexibility").dump()},
        {"dimension_layouts", root.value("dimension_layouts",nlohmann::json::array()).dump()},
        {"dimension_identifiers", root.at("dimension_identifiers").dump()},
        {"reference_errors",root.at("reference_errors").dump()},
        {"removed_reference_states",root.at("removed_reference_states").dump()},
        {"body_history", root.at("body_history").dump()},
        {"body_color", root.value("body_color", std::string("#B9C2CC"))},
        {"surface_wire_visibility", root.at("surface_wire_visibility").dump()},
        {"appearance", root.value("appearance", std::string("{}"))},
        {"history_cursor", std::to_string(root.at("history_cursor").get<std::size_t>())},
    };
    const auto copy_object = [&](const char* section_name, const char* root_name) {
        for (auto it = root.at(root_name).begin(); it != root.at(root_name).end(); ++it) {
            ini[section_name][it.key()] = json_text(it.value());
        }
    };
    copy_object("DocumentUnits", "document_units");
    copy_object("DocumentPrecision", "document_precision");
    copy_object("FaceColors", "face_colors");
    copy_object("MaterialProperties", "physical_parameters");
    ini["Material"]["Name"] = root.at("physical_parameters").value("MATERIAL_NAME", "");
    ini.erase("MaterialProperties");
    for (auto it = root.at("physical_parameters").begin();
         it != root.at("physical_parameters").end(); ++it) {
        if (it.key() != "MATERIAL_NAME") ini["MaterialProperties"][it.key()] =
            json_text(it.value());
    }
    copy_object("MaterialUnits", "physical_parameter_units");
    for (auto it = root.at("material_parameter_descriptions").begin();
         it != root.at("material_parameter_descriptions").end(); ++it) {
        for (auto language = it.value().begin(); language != it.value().end(); ++language) {
            ini["MaterialDescriptions"][it.key() +
                (language.key().empty() ? "" : "\\" + language.key())] =
                json_text(language.value());
        }
    }
    if (!root.at("relations").empty()) ini["Relations"]["Data"] =
        root.at("relations").dump();
    std::string order;
    for (const auto& value : root.at("user_parameter_order")) {
        if (!order.empty()) order += ", ";
        order += value.get<std::string>();
    }
    ini["UserParameters"]["Order"] = order;
    for (auto it = root.at("user_parameter_labels").begin();
         it != root.at("user_parameter_labels").end(); ++it) {
        for (auto language = it.value().begin(); language != it.value().end(); ++language) {
            ini["UserParameterLabels"][it.key() +
                (language.key().empty() ? "" : "\\" + language.key())] =
                json_text(language.value());
        }
    }
    ini["UserParameterValues"]["Data"]=root.at("user_parameter_values").dump();
    std::vector<std::string> container_ids;
    std::vector<PartHistoryEntry> order_entries;
    for (const auto& entry : root.at("history_order")) {
        order_entries.push_back({
            entry.at("kind") == "feature" ? PartHistoryKind::Feature
                : entry.at("kind") == "sketch" ? PartHistoryKind::Sketch
                : PartHistoryKind::Construction,
            entry.at("id").get<std::string>()});
    }
    for (const auto& entry : order_entries) {
        container_ids.push_back(entry.id);
        if (entry.kind == PartHistoryKind::Feature) {
            const auto& value = *std::find_if(root.at("history").begin(),
                root.at("history").end(), [&](const auto& item) {
                    return item.at("id") == entry.id;
                });
            const auto type = value.at("type").get<std::string>();
            auto& container = ini["Container." + entry.id];
            add_common_entity_fields(container, entry.id, value.at("name"),
                "container", combine_mode_value(value.at("combine").get<std::string>()),
                value.at("suppressed").get<bool>(), value.value("placement", nlohmann::json::object()).is_object()
                    ? Placement{value.value("placement", nlohmann::json::object()).value("x", 0.0),
                        value.value("placement", nlohmann::json::object()).value("y", 0.0),
                        value.value("placement", nlohmann::json::object()).value("z", 0.0),
                        value.value("placement", nlohmann::json::object()).value("rotation_x", 0.0),
                        value.value("placement", nlohmann::json::object()).value("rotation_y", 0.0),
                        value.value("placement", nlohmann::json::object()).value("rotation_z", 0.0)}
                    : Placement{});
            container["TYPE"] = feature_container_type(type);
            container["param.cpp_kind"] = "history";
            container["param.cpp_history"] = value.dump();
            const auto feature_id = value.at("feature_id").get<std::string>();
            auto& feature = ini["Entity." + feature_id];
            add_common_entity_fields(feature, feature_id, value.at("name"),
                feature_entity_kind(type), combine_mode_value(value.at("combine").get<std::string>()),
                value.at("suppressed").get<bool>());
            feature["tree_exposure"] = "internal";
            feature["param.cpp_feature_id"] = feature_id;
            add_json_parameters(feature, value);
            feature["param.unit"] = "mm";
            feature["param.operation"] = value.at("combine").get<std::string>();
            if (type == "sphere" || type == "cylinder") {
                feature["param.diameter"] = std::to_string(
                    2.0 * value.at("radius").get<double>());
            } else if (type == "cone") {
                feature["param.bottom_diameter"] = std::to_string(
                    2.0 * value.at("bottom_radius").get<double>());
                feature["param.top_diameter"] = std::to_string(
                    2.0 * value.at("top_radius").get<double>());
            } else if (type == "revolution") {
                feature["param.angle"] = std::to_string(
                    value.at("angle_degrees").get<double>());
            } else if (type == "fillet") {
                feature["param.radius"] = std::to_string(
                    value.at("primary_size").get<double>());
                feature["param.mode"] = value.at("mode").get<std::string>();
                feature["param.radius_end"] = std::to_string(
                    value.at("secondary_size").get<double>());
                feature["param.reverse"] = json_text(value.at("reverse"));
            } else if (type == "chamfer") {
                feature["param.distance"] = std::to_string(
                    value.at("primary_size").get<double>());
                feature["param.mode"] = value.at("mode").get<std::string>();
                feature["param.distance_b"] = std::to_string(
                    value.at("secondary_size").get<double>());
                feature["param.angle_degrees"] = std::to_string(
                    value.at("angle_degrees").get<double>());
                feature["param.flip"] = json_text(value.at("flip"));
            } else if (type == "shell") {
                feature["param.thickness"] = std::to_string(
                    value.at("thickness").get<double>());
            }
            ini["Children." + entry.id]["items"] = feature_id;
        } else if (entry.kind == PartHistoryKind::Sketch) {
            const auto& value = *std::find_if(root.at("sketches").begin(),
                root.at("sketches").end(), [&](const auto& item) {
                    return item.at("id") == entry.id;
                });
            auto& container = ini["Container." + entry.id];
            add_common_entity_fields(container, entry.id, value.at("name"),
                "container", "0", value.at("suppressed").get<bool>());
            container["TYPE"] = "SKETCH";
            container["param.cpp_kind"] = "sketch";
            const auto sketch_entity_id = entry.id + ":sketch";
            auto& sketch = ini["Entity." + sketch_entity_id];
            add_common_entity_fields(sketch, sketch_entity_id, value.at("name"), "sketch",
                "0", value.at("suppressed").get<bool>());
            sketch["tree_exposure"] = "internal";
            sketch["param.plane"] = value.value("plane", "xy");
            sketch["param.role"] = "PROFILE";
            sketch["param.cpp_sketch"] = value.dump();
            sketch["param.sketch_data"] =
                "{\"version\":3,\"points\":{},\"geometry\":{},\"constraints\":{},\"dimensions\":{}}";
            ini["Children." + entry.id]["items"] = sketch_entity_id;
        } else {
            const auto& value = *std::find_if(root.at("constructions").begin(),
                root.at("constructions").end(), [&](const auto& item) {
                    return item.at("id") == entry.id;
                });
            const auto kind = value.at("type").get<std::string>();
            auto& container = ini["Container." + entry.id];
            add_common_entity_fields(container, entry.id, value.at("name"),
                "container", "0", value.at("suppressed").get<bool>());
            container["TYPE"] = kind == "point" ? "POINT"
                : kind == "curve3d" ? "CURVE3D"
                : kind == "axis" ? "AXIS" : "PLANE";
            container["param.cpp_kind"] = "construction";
            container["param.cpp_construction"] = value.dump();
            const auto construction_entity_id = entry.id + ":construction";
            auto& construction = ini["Entity." + construction_entity_id];
            add_common_entity_fields(construction, construction_entity_id, value.at("name"), kind,
                "0", value.at("suppressed").get<bool>());
            construction["tree_exposure"] = "internal";
            add_json_parameters(construction, value);
            ini["Children." + entry.id]["items"] = construction_entity_id;
        }
    }
    std::string items;
    for (const auto& id : container_ids) {
        if (!items.empty()) items += ",";
        items += id;
    }
    ini["Containers"]["items"] = items;
    std::string sketch_items;
    for (const auto& sketch : root.at("sketches")) {
        const auto sketch_id = sketch.at("id").get<std::string>();
        if (!sketch_items.empty()) sketch_items += ",";
        sketch_items += sketch_id;
        ini["Sketch." + sketch_id]["data"] = sketch.dump();
    }
    ini["Sketches"]["items"] = sketch_items;
    NativeCalculatedCachePtr written_cache;
    if (reuse) {
        if(reuse->definition_fingerprint!=
                root.at("calculation_definition_fingerprint").get<std::string>())
            throw std::runtime_error("Reusable calculated cache does not match its parameters");
        auto& cache=ini["CachedBodies"];
        cache["encoding"]=reuse->encoding;
        cache["definition_fingerprint"]=reuse->definition_fingerprint;
        if(!reuse->data)throw std::runtime_error(
            "Reusable calculated cache has no encoded data");
        cache["data"]=*reuse->data;
        written_cache=std::move(reuse);
        profile.phase("cache reuse");
    } else if (!root.at("calculated_boundaries").empty()) {
        auto& cache=ini["CachedBodies"];
        cache["encoding"]=root.at("calculated_boundaries").is_object()
            ?final_body_cache_format:"zima-shared-body-results-v2";
        cache["definition_fingerprint"]=root.at("calculation_definition_fingerprint").get<std::string>();
        auto storage=pack_cache_storage(std::move(root.at("calculated_boundaries")),cache_sources);profile.phase("cache packing");
        cache["data"]=storage.dump();profile.phase("cache text encoding");
        written_cache=std::make_shared<const NativeCalculatedCache>(
            NativeCalculatedCache{cache["encoding"],cache["definition_fingerprint"],
                std::make_shared<const std::string>(cache["data"]),operation_count,
                std::move(final_source_fingerprint)});
    }
    profile.phase("INI/cache preparation");
    // The lossless INI/cache text now owns everything needed for one write.
    // Release the expanded history before opening the output stream.
    root.clear();
    profile.phase("release serialized history");
    auto temporary = path;
    temporary += ".tmp";
    temporary = native_file_io_path(temporary);
    bool output_opened=false;
    try {
        std::ofstream output(temporary, std::ios::trunc);
        if (!output) throw std::runtime_error("Cannot write document: " + path_to_utf8(path));
        output_opened=true;
        for (const auto& [section, values] : ini) {
            output << "[" << section << "]\n";
            for (const auto& [key, value] : values) output << key << "=" << value << "\n";
            output << "\n";
        }
        // Closing can report a buffered write failure that was not visible
        // before the final flush. Never replace the original after that error.
        output.close();
        if (!output) throw std::runtime_error("Document write failed: " + path_to_utf8(path));
    } catch (...) {
        std::error_code error;
        if(output_opened)std::filesystem::remove(temporary, error);
        throw;
    }
    profile.phase("disk write");
    ini.clear();
    profile.phase("release encoded text");
    try {
        publish_temporary_file(temporary, path);
    } catch (...) {
        std::error_code cleanup_error;
        std::filesystem::remove(temporary, cleanup_error);
        throw;
    }
    return written_cache;
}

void require_positive(double value, const char* field) {
    if (!std::isfinite(value) || value <= 0.0) {
        throw std::runtime_error(std::string(field) + " must be finite and positive");
    }
}

void require_finite(double value, const char* field) {
    if (!std::isfinite(value)) {
        throw std::runtime_error(std::string(field) + " must be finite");
    }
}

void validate_placement(const Placement& placement) {
    require_finite(placement.x, "placement x");
    require_finite(placement.y, "placement y");
    require_finite(placement.z, "placement z");
    require_finite(placement.rotation_x, "rotation x");
    require_finite(placement.rotation_y, "rotation y");
    require_finite(placement.rotation_z, "rotation z");
    require_finite(placement.absolute_rotation_x, "absolute rotation x");
    require_finite(placement.absolute_rotation_y, "absolute rotation y");
    require_finite(placement.absolute_rotation_z, "absolute rotation z");
    if (placement.orientation_quarter_turns < 0 ||
        placement.orientation_quarter_turns > 3) {
        throw std::runtime_error("orientation quarter turns must be 0..3");
    }
}

void require_default_sketch_feature_placement(const Placement& placement) {
    if (placement.x != 0.0 || placement.y != 0.0 || placement.z != 0.0 ||
        placement.rotation_x != 0.0 || placement.rotation_y != 0.0 ||
        placement.rotation_z != 0.0) {
        throw std::runtime_error(
            "Sketch feature placement is defined by its source Sketch");
    }
}

std::string stable_profile_id(std::string prefix, std::vector<std::string> ids) {
    std::sort(ids.begin(), ids.end());
    for (const auto& id : ids) prefix += ":" + std::to_string(id.size()) + ":" + id;
    return prefix;
}

void validate_extrusion_direction(ExtrusionDirection direction) {
    switch (direction) {
        case ExtrusionDirection::Forward:
        case ExtrusionDirection::Reverse:
        case ExtrusionDirection::Symmetric:
            return;
    }
    throw std::runtime_error("Invalid Extrusion direction");
}

using ProfileLoop = zima::kernel::ExtrusionRequest::ProfileLoop;
using ProfileRegion = zima::kernel::ExtrusionRequest::ProfileRegion;
using ProfilePolygon = std::vector<std::array<double, 2>>;

ProfilePolygon sampled_profile_loop(
    const ProfileLoop& loop, const zima::sketcher::Sketch& sketch) {
    ProfilePolygon result;
    const auto local = [&](const zima::kernel::Vec3& point) {
        return sketch.local_point(point);
    };
    const auto append = [&](const std::array<double, 2>& point) {
        if (result.empty() || std::hypot(result.back()[0] - point[0],
                                        result.back()[1] - point[1]) > 1.0e-9) {
            result.push_back(point);
        }
    };
    std::visit([&](const auto& profile) {
        using Profile = std::decay_t<decltype(profile)>;
        if constexpr (std::is_same_v<Profile,
                          zima::kernel::ExtrusionRequest::PolygonProfile>) {
            for (const auto& point : profile.vertices) append(local(point));
        } else if constexpr (std::is_same_v<Profile,
                                 zima::kernel::ExtrusionRequest::CircleProfile>) {
            const auto center = local(profile.center);
            for (int index = 0; index < 96; ++index) {
                const double angle = 2.0 * std::numbers::pi * index / 96.0;
                append({center[0] + profile.radius * std::cos(angle),
                        center[1] + profile.radius * std::sin(angle)});
            }
        } else if constexpr (std::is_same_v<Profile,
                                 zima::kernel::ExtrusionRequest::EllipseProfile>) {
            const auto center = local(profile.center);
            const auto axis_point = local({
                profile.center.x + profile.major_axis_direction.x,
                profile.center.y + profile.major_axis_direction.y,
                profile.center.z + profile.major_axis_direction.z});
            const std::array<double, 2> axis{
                axis_point[0] - center[0], axis_point[1] - center[1]};
            for (int index = 0; index < 128; ++index) {
                const double angle = 2.0 * std::numbers::pi * index / 128.0;
                append({center[0] + axis[0] * profile.major_radius * std::cos(angle) -
                            axis[1] * profile.minor_radius * std::sin(angle),
                        center[1] + axis[1] * profile.major_radius * std::cos(angle) +
                            axis[0] * profile.minor_radius * std::sin(angle)});
            }
        } else {
            for (const auto& curve_variant : profile.curves) {
                std::visit([&](const auto& curve) {
                    using Curve = std::decay_t<decltype(curve)>;
                    if constexpr (std::is_same_v<Curve,
                                      zima::kernel::ExtrusionRequest::LineCurve>) {
                        append(local(curve.start));
                        append(local(curve.end));
                    } else if constexpr (std::is_same_v<Curve,
                                             zima::kernel::ExtrusionRequest::ArcCurve>) {
                        const auto first = local(curve.start);
                        const auto middle = local(curve.middle);
                        const auto last = local(curve.end);
                        const double divisor = 2.0 * (first[0] * (middle[1] - last[1]) +
                            middle[0] * (last[1] - first[1]) +
                            last[0] * (first[1] - middle[1]));
                        if (std::abs(divisor) <= 1.0e-12) {
                            append(first); append(last); return;
                        }
                        const double first_norm = first[0] * first[0] + first[1] * first[1];
                        const double middle_norm = middle[0] * middle[0] + middle[1] * middle[1];
                        const double last_norm = last[0] * last[0] + last[1] * last[1];
                        const std::array<double, 2> center{
                            (first_norm * (middle[1] - last[1]) +
                             middle_norm * (last[1] - first[1]) +
                             last_norm * (first[1] - middle[1])) / divisor,
                            (first_norm * (last[0] - middle[0]) +
                             middle_norm * (first[0] - last[0]) +
                             last_norm * (middle[0] - first[0])) / divisor};
                        const double radius = std::hypot(
                            first[0] - center[0], first[1] - center[1]);
                        double start = std::atan2(first[1] - center[1], first[0] - center[0]);
                        double mid = std::atan2(middle[1] - center[1], middle[0] - center[0]);
                        double end = std::atan2(last[1] - center[1], last[0] - center[0]);
                        while (mid < start) mid += 2.0 * std::numbers::pi;
                        while (end < start) end += 2.0 * std::numbers::pi;
                        if (mid > end) end -= 2.0 * std::numbers::pi;
                        for (int index = 0; index <= 48; ++index) {
                            const double angle = start + (end - start) * index / 48.0;
                            append({center[0] + radius * std::cos(angle),
                                    center[1] + radius * std::sin(angle)});
                        }
                    } else if constexpr (std::is_same_v<Curve,
                                             zima::kernel::ExtrusionRequest::EllipticalArcCurve>) {
                        const auto center = local(curve.center);
                        const auto axis_point = local({
                            curve.center.x + curve.major_axis_direction.x,
                            curve.center.y + curve.major_axis_direction.y,
                            curve.center.z + curve.major_axis_direction.z});
                        const std::array<double, 2> axis{
                            axis_point[0] - center[0], axis_point[1] - center[1]};
                        for (int index = 0; index <= 64; ++index) {
                            const double parameter = curve.start_parameter +
                                (curve.end_parameter - curve.start_parameter) * index / 64.0;
                            const double signed_parameter = curve.reversed ? -parameter : parameter;
                            append({center[0] + axis[0] * curve.major_radius *
                                        std::cos(signed_parameter) - axis[1] *
                                        curve.minor_radius * std::sin(signed_parameter),
                                    center[1] + axis[1] * curve.major_radius *
                                        std::cos(signed_parameter) + axis[0] *
                                        curve.minor_radius * std::sin(signed_parameter)});
                        }
                    } else {
                        if(!curve.knots.empty()) {
                            const zima::kernel::BSplineGeometry exact{curve.degree,curve.control_points,curve.knots,curve.weights};
                            for(unsigned i=0;i<=256;++i)append(local(zima::kernel::bspline_value(exact,i/256.)));
                        } else for (const auto& point : curve.control_points) append(local(point));
                    }
                }, curve_variant);
            }
        }
    }, loop);
    if (result.size() >= 2 && std::hypot(result.front()[0] - result.back()[0],
                                        result.front()[1] - result.back()[1]) <= 1.0e-9) {
        result.pop_back();
    }
    return result;
}

std::vector<ProfileRegion> request_regions(
    zima::kernel::ExtrusionRequest request) {
    ProfileRegion first;
    first.region_id = std::move(request.profile_region_id);
    first.outer_boundary_id = std::move(request.outer_boundary_id);
    first.inner_boundary_ids = std::move(request.inner_boundary_ids);
    first.outer_edge_source_ids = std::move(request.outer_edge_source_ids);
    first.inner_edge_source_ids = std::move(request.inner_edge_source_ids);
    first.outer_vertex_source_ids = std::move(request.outer_vertex_source_ids);
    first.inner_vertex_source_ids = std::move(request.inner_vertex_source_ids);
    first.outer_profile = std::move(request.outer_profile);
    first.inner_profiles = std::move(request.inner_profiles);
    std::vector<ProfileRegion> regions;
    regions.push_back(std::move(first));
    regions.insert(regions.end(),
        std::make_move_iterator(request.additional_profile_regions.begin()),
        std::make_move_iterator(request.additional_profile_regions.end()));
    return regions;
}

void assign_regions(zima::kernel::ExtrusionRequest& request,
                    std::vector<ProfileRegion> regions) {
    if (regions.empty()) throw std::runtime_error("Profile has no solid region");
    request.profile_region_id = std::move(regions.front().region_id);
    request.outer_boundary_id = std::move(regions.front().outer_boundary_id);
    request.inner_boundary_ids = std::move(regions.front().inner_boundary_ids);
    request.outer_edge_source_ids = std::move(regions.front().outer_edge_source_ids);
    request.inner_edge_source_ids = std::move(regions.front().inner_edge_source_ids);
    request.outer_vertex_source_ids =
        std::move(regions.front().outer_vertex_source_ids);
    request.inner_vertex_source_ids =
        std::move(regions.front().inner_vertex_source_ids);
    request.outer_profile = std::move(regions.front().outer_profile);
    request.inner_profiles = std::move(regions.front().inner_profiles);
    request.additional_profile_regions.assign(
        std::make_move_iterator(regions.begin() + 1),
        std::make_move_iterator(regions.end()));
}

zima::kernel::ExtrusionRequest extrusion_request(
    const zima::sketcher::Sketch& sketch, double height,
    ExtrusionDirection direction_mode,
    bool separate_linear_and_circular_profiles = false) {
    if(std::ranges::any_of(sketch.offsets,[](const auto& c){return c.broken;}) || std::ranges::any_of(sketch.curve_trims,[](const auto& c){return c.broken;}))
        throw std::runtime_error("Sketch contains an unresolved offset or trim intersection");
    require_positive(height, "extrusion height");
    validate_extrusion_direction(direction_mode);
    if(zima::sketcher::has_vector_profiles(sketch)) {
        struct Cached {std::string input;ExtrusionDirection direction;bool separate;double symmetric_height;zima::kernel::ExtrusionRequest unit;};
        thread_local std::list<Cached> profiles;
        const auto key=sketch.serialized();
        auto cached=std::find_if(profiles.begin(),profiles.end(),[&](const auto& item){
            return item.input==key&&item.direction==direction_mode&&item.separate==separate_linear_and_circular_profiles && item.symmetric_height==(direction_mode==ExtrusionDirection::Symmetric?height:1.);});
        if(cached==profiles.end()) {
            const double extent=direction_mode==ExtrusionDirection::Symmetric?height:1.;
            const auto expanded=zima::sketcher::expanded_vector_profiles(sketch);
            const auto ordinary=[](const auto& curves){return std::ranges::any_of(curves,[](const auto& curve){return !curve.construction;});};
            std::vector<zima::kernel::ExtrusionRequest> requests;
            if(ordinary(expanded.segments)||ordinary(expanded.circles)||ordinary(expanded.arcs)||ordinary(expanded.ellipses)||ordinary(expanded.elliptical_arcs)||ordinary(expanded.bsplines)||
                std::ranges::any_of(expanded.texts,[](const auto& t){return t.modeling_geometry;}))
                requests.push_back(extrusion_request(expanded,extent,direction_mode,separate_linear_and_circular_profiles));
            for(const auto& image:sketch.reference_images)if(image.modeling_geometry) {
                for(const auto& fill:zima::sketcher::exact_svg_fills(image)) {
                    auto profile=zima::sketcher::Sketch::create_default();profile.id=fill.source_key+":profile";
                    profile.plane=sketch.plane;profile.plane_offset=sketch.plane_offset;
                    profile.resolved_origin=sketch.resolved_origin;profile.resolved_x_axis=sketch.resolved_x_axis;
                    profile.resolved_y_axis=sketch.resolved_y_axis;profile.resolved_normal=sketch.resolved_normal;
                    zima::sketcher::append_exact_profile(profile,fill.source_key,fill.boundaries);
                    // Validate all original loops before removing redundant nonzero
                    // boundaries; crossing paths must never become a guessed region.
                    auto request=extrusion_request(profile,extent,direction_mode);
                    if(!fill.even_odd) {
                        const auto boundaries=zima::sketcher::nonzero_fill_boundaries(fill.boundaries);
                        if(boundaries.size()!=fill.boundaries.size()) {
                            profile.bsplines.clear();profile.points.clear();
                            zima::sketcher::append_exact_profile(profile,fill.source_key,boundaries);
                            request=extrusion_request(profile,extent,direction_mode);
                        }
                    }
                    requests.push_back(std::move(request));
                }
            }
            if(requests.empty())throw std::runtime_error("Profile has no solid region");
            auto unit=requests.front();std::vector<ProfileRegion> regions;
            for(auto& request:requests) {
                auto current=request_regions(std::move(request));
                regions.insert(regions.end(),std::make_move_iterator(current.begin()),std::make_move_iterator(current.end()));
            }
            assign_regions(unit,std::move(regions));unit.merge_profile_regions=requests.size()>1;

            profiles.push_front({key,direction_mode,separate_linear_and_circular_profiles,direction_mode==ExtrusionDirection::Symmetric?height:1.,std::move(unit)});
            std::size_t bytes=0;for(const auto& item:profiles)bytes+=item.input.size();
            while(profiles.size()>1&&(profiles.size()>8||bytes>64*1024*1024)){bytes-=profiles.back().input.size();profiles.pop_back();}
            cached=profiles.begin();
        } else profiles.splice(profiles.begin(),profiles,cached);
        auto result=profiles.front().unit;
        if(direction_mode!=ExtrusionDirection::Symmetric) {result.direction.x*=height;result.direction.y*=height;result.direction.z*=height;}
        return result;
    }
    if (std::any_of(sketch.corner_radii.begin(), sketch.corner_radii.end(),
            [](const auto& value) {
                return !value.suppressed && value.radius > 1.0e-9;
            })) {
        return extrusion_request(
            sketch.evaluated_profile_sketch(), height, direction_mode,
            separate_linear_and_circular_profiles);
    }
    zima::kernel::ExtrusionRequest request;
    const auto normal = sketch.normal();
    request.direction = {normal.x * height, normal.y * height, normal.z * height};
    if (direction_mode == ExtrusionDirection::Reverse) {
        request.first_cap_is_start = false;
        request.direction.x = -request.direction.x;
        request.direction.y = -request.direction.y;
        request.direction.z = -request.direction.z;
    }
    const auto finalize = [&](zima::kernel::ExtrusionRequest value) {
        // Polygon winding must agree with analytic hole wires, which are
        // constructed about the extrusion direction, including the reverse side.
        const auto orient_polygon=[&](auto& loop,auto& edges,auto& points) {
            auto* polygon=std::get_if<zima::kernel::ExtrusionRequest::PolygonProfile>(&loop);
            if(!polygon)return;
            const auto sample=sampled_profile_loop(loop,sketch);double area=0;
            for(std::size_t i=0;i<sample.size();++i){const auto a=sample[i],b=sample[(i+1)%sample.size()];area+=a[0]*b[1]-a[1]*b[0];}
            if(area*(direction_mode==ExtrusionDirection::Reverse?-1:1)>=0)return;
            std::reverse(polygon->vertices.begin(),polygon->vertices.end());std::reverse(points.begin(),points.end());
            std::reverse(edges.begin(),edges.end());if(!edges.empty())std::rotate(edges.begin(),edges.begin()+1,edges.end());
        };
        orient_polygon(value.outer_profile,value.outer_edge_source_ids,value.outer_vertex_source_ids);
        for(std::size_t i=0;i<value.inner_profiles.size();++i)
            orient_polygon(value.inner_profiles[i],value.inner_edge_source_ids.at(i),value.inner_vertex_source_ids.at(i));
        for(auto& region:value.additional_profile_regions) {
            orient_polygon(region.outer_profile,region.outer_edge_source_ids,region.outer_vertex_source_ids);
            for(std::size_t i=0;i<region.inner_profiles.size();++i)
                orient_polygon(region.inner_profiles[i],region.inner_edge_source_ids.at(i),region.inner_vertex_source_ids.at(i));
        }
        if (direction_mode != ExtrusionDirection::Symmetric) return value;
        const zima::kernel::Vec3 offset{
            -0.5 * value.direction.x,
            -0.5 * value.direction.y,
            -0.5 * value.direction.z};
        const auto shift = [&](auto& profile_variant) {
            std::visit([&](auto& profile) {
                using Profile = std::decay_t<decltype(profile)>;
                if constexpr (std::is_same_v<Profile,
                                  zima::kernel::ExtrusionRequest::PolygonProfile>) {
                    for (auto& point : profile.vertices) {
                        point.x += offset.x;
                        point.y += offset.y;
                        point.z += offset.z;
                    }
                } else if constexpr (std::is_same_v<Profile,
                                         zima::kernel::ExtrusionRequest::CircleProfile>) {
                    profile.center.x += offset.x;
                    profile.center.y += offset.y;
                    profile.center.z += offset.z;
                } else if constexpr (std::is_same_v<Profile,
                                         zima::kernel::ExtrusionRequest::EllipseProfile>) {
                    profile.center.x += offset.x;
                    profile.center.y += offset.y;
                    profile.center.z += offset.z;
                } else {
                    for (auto& curve : profile.curves) {
                        std::visit([&](auto& exact_curve) {
                            const auto shift_point = [&](auto& point) {
                                point.x += offset.x;
                                point.y += offset.y;
                                point.z += offset.z;
                            };
                            shift_point(exact_curve.start);
                            if constexpr (std::is_same_v<
                                              std::decay_t<decltype(exact_curve)>,
                                              zima::kernel::ExtrusionRequest::ArcCurve>) {
                                shift_point(exact_curve.middle);
                            }
                            if constexpr (std::is_same_v<
                                              std::decay_t<decltype(exact_curve)>,
                                              zima::kernel::ExtrusionRequest::EllipticalArcCurve>) {
                                shift_point(exact_curve.center);
                            }
                            if constexpr (std::is_same_v<
                                              std::decay_t<decltype(exact_curve)>,
                                              zima::kernel::ExtrusionRequest::BSplineCurve>) {
                                for (auto& point : exact_curve.control_points) {
                                    shift_point(point);
                                }
                            }
                            shift_point(exact_curve.end);
                        }, curve);
                    }
                }
            }, profile_variant);
        };
        shift(value.outer_profile);
        for (auto& profile : value.inner_profiles) shift(profile);
        for (auto& region : value.additional_profile_regions) {
            shift(region.outer_profile);
            for (auto& profile : region.inner_profiles) shift(profile);
        }
        return value;
    };
    std::vector<const zima::sketcher::SketchSegment*> profile_segments;
    for (const auto& segment : sketch.segments) {
        if (!segment.construction) profile_segments.push_back(&segment);
    }
    std::vector<const zima::sketcher::SketchCircle*> profile_circles;
    for (const auto& circle : sketch.circles) {
        if (!circle.construction) profile_circles.push_back(&circle);
    }
    std::vector<const zima::sketcher::SketchArc*> profile_arcs;
    for (const auto& arc : sketch.arcs) {
        if (!arc.construction) profile_arcs.push_back(&arc);
    }
    std::vector<const zima::sketcher::SketchEllipse*> profile_ellipses;
    for (const auto& ellipse : sketch.ellipses) {
        if (!ellipse.construction) profile_ellipses.push_back(&ellipse);
    }
    std::vector<const zima::sketcher::SketchEllipticalArc*>
        profile_elliptical_arcs;
    for (const auto& arc : sketch.elliptical_arcs) {
        if (!arc.construction) profile_elliptical_arcs.push_back(&arc);
    }
    std::vector<const zima::sketcher::SketchBSpline*> profile_splines;
    for (const auto& spline : sketch.bsplines) {
        if (!spline.construction) profile_splines.push_back(&spline);
    }
    const auto exact_spline = [&](const auto& spline) {
        // Use the same native curve as the Sketcher, including its seam and
        // interpolation. Passing interpolation points to OCCT would fit a
        // different curve and leave a self-closed spline without exact knots.
        const auto geometry = zima::sketcher::sketch_curve_geometry(sketch, spline.id);
        zima::kernel::ExtrusionRequest::BSplineCurve curve;
        curve.knots = geometry.knots; curve.weights = geometry.weights;
        curve.degree = geometry.degree;
        for (const auto& point : geometry.poles)
            curve.control_points.push_back(sketch.world_point(point.x, point.y));
        curve.start = curve.control_points.front();
        curve.end = curve.control_points.back();
        return curve;
    };
    const auto exact_elliptical_arc = [&](const auto& arc) {
        const auto* center = sketch.find_point(arc.center_point_id);
        const auto* major = sketch.find_point(arc.major_point_id);
        const auto* minor = sketch.find_point(arc.minor_point_id);
        const auto* start = sketch.find_point(arc.start_point_id);
        const auto* end = sketch.find_point(arc.end_point_id);
        const auto center_world = sketch.world_point(center->x, center->y);
        const bool swap_axes = arc.major_radius < arc.minor_radius;
        const auto axis_world = swap_axes
            ? sketch.world_point(minor->x, minor->y)
            : sketch.world_point(major->x, major->y);
        const double major_radius = swap_axes ? arc.minor_radius : arc.major_radius;
        zima::kernel::ExtrusionRequest::EllipticalArcCurve curve;
        curve.start = sketch.world_point(start->x, start->y);
        curve.end = sketch.world_point(end->x, end->y);
        curve.center = center_world;
        curve.major_axis_direction = {
            (axis_world.x - center_world.x) / major_radius,
            (axis_world.y - center_world.y) / major_radius,
            (axis_world.z - center_world.z) / major_radius};
        curve.major_radius = major_radius;
        curve.minor_radius = swap_axes ? arc.major_radius : arc.minor_radius;
        curve.start_parameter = arc.start_parameter -
            (swap_axes ? 3.14159265358979323846 / 2.0 : 0.0);
        curve.end_parameter = arc.end_parameter -
            (swap_axes ? 3.14159265358979323846 / 2.0 : 0.0);
        curve.reversed = arc.reversed !=
            (direction_mode == ExtrusionDirection::Reverse);
        return curve;
    };
    const bool has_ordinary_profile = !profile_segments.empty() ||
        !profile_circles.empty() || !profile_arcs.empty() ||
        !profile_ellipses.empty() || !profile_elliptical_arcs.empty() ||
        !profile_splines.empty();
    const bool has_modeling_text = std::ranges::any_of(sketch.texts,
        [](const auto& text) { return text.modeling_geometry; });
    const bool has_nonelliptic_profile=!profile_segments.empty()||!profile_circles.empty()||
        !profile_arcs.empty()||!profile_elliptical_arcs.empty()||!profile_splines.empty();
    const bool mixed_ellipses=!profile_ellipses.empty()&&
        (profile_ellipses.size()>1||has_nonelliptic_profile||has_modeling_text);
    // Separate native loops (for example several slots or rectangles) use the same
    // exact nesting, crossing validation and ancestry path as mixed profiles.
    std::vector<std::set<std::string>> curve_groups;
    if(!profile_segments.empty()||!profile_arcs.empty()||!profile_elliptical_arcs.empty()||!profile_splines.empty()) {
        std::map<std::string,std::set<std::string>> ends;
        for(const auto* c:profile_segments)ends[c->id]={c->first_point_id,c->second_point_id};
        for(const auto* c:profile_arcs)ends[c->id]={c->start_point_id,c->end_point_id};
        for(const auto* c:profile_elliptical_arcs)ends[c->id]={c->start_point_id,c->end_point_id};
        for(const auto* c:profile_splines)if(!c->control_point_ids.empty())ends[c->id]={c->control_point_ids.front(),c->control_point_ids.back()};
        for(const auto* c:profile_circles)ends[c->id]={};
        while(!ends.empty()) {
            std::set<std::string> group{ends.begin()->first},points=ends.begin()->second;ends.erase(ends.begin());
            bool changed=true;while(changed){changed=false;for(auto it=ends.begin();it!=ends.end();) {
                if(std::ranges::any_of(it->second,[&](const auto& id){return points.contains(id);})) {
                    group.insert(it->first);points.insert(it->second.begin(),it->second.end());it=ends.erase(it);changed=true;
                }else ++it;
            }}curve_groups.push_back(std::move(group));
        }
    }
    const bool multiple_curved_loops=curve_groups.size()>1;
    const bool mixed_linear_and_circular =
        !multiple_curved_loops && separate_linear_and_circular_profiles && !profile_segments.empty() &&
        !profile_circles.empty() && profile_arcs.empty() &&
        profile_ellipses.empty() && profile_elliptical_arcs.empty() &&
        profile_splines.empty();
    if ((has_modeling_text && has_ordinary_profile) || mixed_ellipses ||
            multiple_curved_loops || mixed_linear_and_circular) {
        // Compose exact loops through the same nesting/ancestry contract used
        // by text and ordinary geometry. Ellipses remain analytic kernel loops.
        std::vector<zima::kernel::ExtrusionRequest> partial_requests;
        auto ordinary_sketch = sketch;
        ordinary_sketch.texts.clear();
        if(mixed_ellipses)ordinary_sketch.ellipses.clear();
        if(mixed_linear_and_circular)ordinary_sketch.circles.clear();
        if(multiple_curved_loops) {
            for(const auto& group:curve_groups) {
                auto one=ordinary_sketch;
                const auto remove=[&](auto& curves){std::erase_if(curves,[&](const auto& curve){return !group.contains(curve.id);});};
                remove(one.segments);remove(one.arcs);remove(one.elliptical_arcs);remove(one.bsplines);remove(one.circles);one.ellipses.clear();
                partial_requests.push_back(extrusion_request(one,height,direction_mode));
            }
        }else if(has_nonelliptic_profile || (!mixed_ellipses&&!profile_ellipses.empty()))
            partial_requests.push_back(extrusion_request(ordinary_sketch,height,direction_mode));
        if(mixed_linear_and_circular) {
            auto circles=sketch;
            circles.segments.clear();circles.arcs.clear();circles.ellipses.clear();
            circles.elliptical_arcs.clear();circles.bsplines.clear();
            circles.texts.clear();
            partial_requests.push_back(
                extrusion_request(circles,height,direction_mode));
        }
        auto isolated=sketch;
        isolated.segments.clear();isolated.circles.clear();isolated.arcs.clear();
        isolated.ellipses.clear();isolated.elliptical_arcs.clear();isolated.bsplines.clear();
        if(has_modeling_text)partial_requests.push_back(extrusion_request(isolated,height,direction_mode));
        isolated.texts.clear();
        if(mixed_ellipses)for(const auto* ellipse:profile_ellipses) {
            isolated.ellipses={*ellipse};
            partial_requests.push_back(extrusion_request(isolated,height,direction_mode));
        }
        auto combined=partial_requests.front();
        struct Boundary {
            std::string id;
            ProfileLoop loop;
            std::vector<std::string> edge_source_ids;
            std::vector<std::string> vertex_source_ids;
            ProfilePolygon sample;
            int parent{-1};
            double area{};
        };
        std::vector<Boundary> boundaries;
        const auto append_regions = [&](std::vector<ProfileRegion> regions) {
            for (auto& region : regions) {
                boundaries.push_back({region.outer_boundary_id,
                    std::move(region.outer_profile),
                    std::move(region.outer_edge_source_ids),
                    std::move(region.outer_vertex_source_ids)});
                for (std::size_t index = 0; index < region.inner_profiles.size(); ++index) {
                    boundaries.push_back({
                        index < region.inner_boundary_ids.size()
                            ? region.inner_boundary_ids[index]
                            : region.outer_boundary_id + ":inner:" +
                                std::to_string(index),
                        std::move(region.inner_profiles[index])});
                    boundaries.back().edge_source_ids =
                        index < region.inner_edge_source_ids.size()
                            ? std::move(region.inner_edge_source_ids[index])
                            : std::vector<std::string>{};
                    boundaries.back().vertex_source_ids =
                        index < region.inner_vertex_source_ids.size()
                            ? std::move(region.inner_vertex_source_ids[index])
                            : std::vector<std::string>{};
                }
            }
        };
        for(auto& partial:partial_requests)append_regions(request_regions(std::move(partial)));
        const auto cross = [](const auto& a, const auto& b, const auto& c) {
            return (b[0] - a[0]) * (c[1] - a[1]) -
                (b[1] - a[1]) * (c[0] - a[0]);
        };
        const auto on_segment = [&](const auto& point, const auto& a, const auto& b) {
            return std::abs(cross(a, b, point)) <= 1.0e-7 &&
                point[0] >= std::min(a[0], b[0]) - 1.0e-7 &&
                point[0] <= std::max(a[0], b[0]) + 1.0e-7 &&
                point[1] >= std::min(a[1], b[1]) - 1.0e-7 &&
                point[1] <= std::max(a[1], b[1]) + 1.0e-7;
        };
        const auto intersects = [&](const auto& a, const auto& b,
                                     const auto& c, const auto& d) {
            const double ab_c = cross(a, b, c), ab_d = cross(a, b, d);
            const double cd_a = cross(c, d, a), cd_b = cross(c, d, b);
            return ((ab_c > 1.0e-7 && ab_d < -1.0e-7) ||
                    (ab_c < -1.0e-7 && ab_d > 1.0e-7)) &&
                       ((cd_a > 1.0e-7 && cd_b < -1.0e-7) ||
                        (cd_a < -1.0e-7 && cd_b > 1.0e-7)) ||
                on_segment(c, a, b) || on_segment(d, a, b) ||
                on_segment(a, c, d) || on_segment(b, c, d);
        };
        const auto contains = [](const ProfilePolygon& polygon,
                                 const std::array<double, 2>& point) {
            bool inside = false;
            for (std::size_t i = 0, j = polygon.size() - 1;
                 i < polygon.size(); j = i++) {
                const auto& a = polygon[i];
                const auto& b = polygon[j];
                if ((a[1] > point[1]) != (b[1] > point[1]) &&
                    point[0] < (b[0] - a[0]) * (point[1] - a[1]) /
                            (b[1] - a[1]) + a[0]) inside = !inside;
            }
            return inside;
        };
        for (auto& boundary : boundaries) {
            boundary.sample = sampled_profile_loop(boundary.loop, sketch);
            if (boundary.sample.size() < 3) {
                throw std::runtime_error("Mixed profile boundary is degenerate");
            }
            for (std::size_t index = 0; index < boundary.sample.size(); ++index) {
                const auto& a = boundary.sample[index];
                const auto& b = boundary.sample[(index + 1) % boundary.sample.size()];
                boundary.area += a[0] * b[1] - b[0] * a[1];
            }
            // Circular/elliptical wires follow the extrusion normal. Other
            // loops must use that winding too, before the kernel reverses holes.
            if(boundary.area*(direction_mode==ExtrusionDirection::Reverse?-1:1)<0) {
                if(auto* polygon=std::get_if<zima::kernel::ExtrusionRequest::PolygonProfile>(&boundary.loop)) {
                    std::reverse(polygon->vertices.begin(),polygon->vertices.end());
                    std::reverse(boundary.vertex_source_ids.begin(),boundary.vertex_source_ids.end());
                    std::reverse(boundary.edge_source_ids.begin(),boundary.edge_source_ids.end());
                    if(!boundary.edge_source_ids.empty())std::rotate(boundary.edge_source_ids.begin(),boundary.edge_source_ids.begin()+1,boundary.edge_source_ids.end());
                } else if(auto* curved=std::get_if<zima::kernel::ExtrusionRequest::CurvedProfile>(&boundary.loop)) {
                    std::reverse(curved->curves.begin(),curved->curves.end());
                    std::reverse(boundary.edge_source_ids.begin(),boundary.edge_source_ids.end());
                    std::reverse(boundary.vertex_source_ids.begin(),boundary.vertex_source_ids.end());
                    if(!boundary.vertex_source_ids.empty())std::rotate(boundary.vertex_source_ids.begin(),boundary.vertex_source_ids.end()-1,boundary.vertex_source_ids.end());
                    for(auto& variant:curved->curves)std::visit([](auto& curve) {
                        std::swap(curve.start,curve.end);
                        using Curve=std::decay_t<decltype(curve)>;
                        if constexpr(std::is_same_v<Curve,zima::kernel::ExtrusionRequest::EllipticalArcCurve>) {
                            const double start=curve.start_parameter;curve.start_parameter=-curve.end_parameter;curve.end_parameter=-start;curve.reversed=!curve.reversed;
                        } else if constexpr(std::is_same_v<Curve,zima::kernel::ExtrusionRequest::BSplineCurve>) {
                            std::reverse(curve.control_points.begin(),curve.control_points.end());
                            zima::kernel::reverse_bspline_parameters(curve.knots,curve.weights);
                        }
                    },variant);
                }
            }
            boundary.area = std::abs(boundary.area) * 0.5;
        }
        for (std::size_t first = 0; first < boundaries.size(); ++first) {
            for (std::size_t second = first + 1; second < boundaries.size(); ++second) {
                for (std::size_t a = 0; a < boundaries[first].sample.size(); ++a) {
                    for (std::size_t b = 0; b < boundaries[second].sample.size(); ++b) {
                        if (intersects(boundaries[first].sample[a],
                                boundaries[first].sample[(a + 1) %
                                    boundaries[first].sample.size()],
                                boundaries[second].sample[b],
                                boundaries[second].sample[(b + 1) %
                                    boundaries[second].sample.size()])) {
                            throw std::runtime_error(
                                "Mixed profile boundaries overlap or touch");
                        }
                    }
                }
            }
        }
        for (std::size_t index = 0; index < boundaries.size(); ++index) {
            double parent_area = std::numeric_limits<double>::infinity();
            for (std::size_t candidate = 0; candidate < boundaries.size(); ++candidate) {
                if (candidate != index && boundaries[candidate].area > boundaries[index].area &&
                    contains(boundaries[candidate].sample,
                             boundaries[index].sample.front()) &&
                    boundaries[candidate].area < parent_area) {
                    boundaries[index].parent = static_cast<int>(candidate);
                    parent_area = boundaries[candidate].area;
                }
            }
        }
        const auto depth = [&](std::size_t index) {
            int result{};
            for (int parent = boundaries[index].parent; parent >= 0;
                 parent = boundaries[parent].parent) {
                if (++result > static_cast<int>(boundaries.size())) {
                    throw std::runtime_error("Mixed profile containment is cyclic");
                }
            }
            return result;
        };
        std::vector<ProfileRegion> regions;
        for (std::size_t index = 0; index < boundaries.size(); ++index) {
            if (depth(index) % 2 != 0) continue;
            ProfileRegion region;
            region.region_id = "profile-region:" + boundaries[index].id;
            region.outer_boundary_id = boundaries[index].id;
            region.outer_profile = std::move(boundaries[index].loop);
            region.outer_edge_source_ids =
                std::move(boundaries[index].edge_source_ids);
            region.outer_vertex_source_ids =
                std::move(boundaries[index].vertex_source_ids);
            for (std::size_t child = 0; child < boundaries.size(); ++child) {
                if (boundaries[child].parent == static_cast<int>(index)) {
                    region.inner_boundary_ids.push_back(boundaries[child].id);
                    region.inner_profiles.push_back(std::move(boundaries[child].loop));
                    region.inner_edge_source_ids.push_back(
                        std::move(boundaries[child].edge_source_ids));
                    region.inner_vertex_source_ids.push_back(
                        std::move(boundaries[child].vertex_source_ids));
                }
            }
            regions.push_back(std::move(region));
        }
        assign_regions(combined, std::move(regions));
        return combined;
    }
    if (has_modeling_text) {
        using Contour = std::vector<std::array<double, 2>>;
        std::vector<Contour> contours;
        std::vector<std::string> contour_ids;
        std::vector<std::string> contour_source_ids;
        for (const auto& text : sketch.texts) {
            if (!text.modeling_geometry) continue;
            for (std::size_t index = 0; index < text.contours.size(); ++index) {
                contours.push_back(text.contours[index]);
                contour_ids.push_back(
                    "text:" + text.id + ":contour:" + std::to_string(index));
                contour_source_ids.push_back(text.id);
            }
        }
        const auto cross = [](const auto& a, const auto& b, const auto& c) {
            return (b[0] - a[0]) * (c[1] - a[1]) -
                (b[1] - a[1]) * (c[0] - a[0]);
        };
        const auto on_segment = [&](const auto& point, const auto& a, const auto& b) {
            return std::abs(cross(a, b, point)) <= 1.0e-9 &&
                point[0] >= std::min(a[0], b[0]) - 1.0e-9 &&
                point[0] <= std::max(a[0], b[0]) + 1.0e-9 &&
                point[1] >= std::min(a[1], b[1]) - 1.0e-9 &&
                point[1] <= std::max(a[1], b[1]) + 1.0e-9;
        };
        const auto segments_intersect = [&](const auto& a, const auto& b,
                                             const auto& c, const auto& d) {
            const double ab_c = cross(a, b, c);
            const double ab_d = cross(a, b, d);
            const double cd_a = cross(c, d, a);
            const double cd_b = cross(c, d, b);
            return ((ab_c > 1.0e-9 && ab_d < -1.0e-9) ||
                    (ab_c < -1.0e-9 && ab_d > 1.0e-9)) &&
                       ((cd_a > 1.0e-9 && cd_b < -1.0e-9) ||
                        (cd_a < -1.0e-9 && cd_b > 1.0e-9)) ||
                on_segment(c, a, b) || on_segment(d, a, b) ||
                on_segment(a, c, d) || on_segment(b, c, d);
        };
        for (std::size_t first = 0; first < contours.size(); ++first) {
            const auto& contour = contours[first];
            for (std::size_t a = 0; a < contour.size(); ++a) {
                for (std::size_t b = a + 1; b < contour.size(); ++b) {
                    if (b == a + 1 || (a == 0 && b + 1 == contour.size())) continue;
                    if (segments_intersect(contour[a], contour[(a + 1) % contour.size()],
                                           contour[b], contour[(b + 1) % contour.size()])) {
                        throw std::runtime_error("Text profile contour self-intersects");
                    }
                }
            }
            for (std::size_t second = first + 1; second < contours.size(); ++second) {
                for (std::size_t a = 0; a < contour.size(); ++a) {
                    for (std::size_t b = 0; b < contours[second].size(); ++b) {
                        if (segments_intersect(
                                contour[a], contour[(a + 1) % contour.size()],
                                contours[second][b],
                                contours[second][(b + 1) % contours[second].size()])) {
                            throw std::runtime_error(
                                "Text profile contours overlap or touch");
                        }
                    }
                }
            }
        }
        const auto contains = [](const Contour& contour,
                                 const std::array<double, 2>& point) {
            bool inside = false;
            for (std::size_t i = 0, j = contour.size() - 1; i < contour.size(); j = i++) {
                const auto& a = contour[i];
                const auto& b = contour[j];
                if ((a[1] > point[1]) != (b[1] > point[1]) &&
                    point[0] < (b[0] - a[0]) * (point[1] - a[1]) /
                            (b[1] - a[1]) + a[0]) inside = !inside;
            }
            return inside;
        };
        std::vector<int> parent(contours.size(), -1);
        std::vector<double> areas(contours.size());
        for (std::size_t index = 0; index < contours.size(); ++index) {
            for (std::size_t point = 0; point < contours[index].size(); ++point) {
                const auto& a = contours[index][point];
                const auto& b = contours[index][(point + 1) % contours[index].size()];
                areas[index] += a[0] * b[1] - b[0] * a[1];
            }
            areas[index] = std::abs(areas[index]) * 0.5;
        }
        for (std::size_t index = 0; index < contours.size(); ++index) {
            double parent_area = std::numeric_limits<double>::infinity();
            for (std::size_t candidate = 0; candidate < contours.size(); ++candidate) {
                if (candidate != index && contains(contours[candidate], contours[index][0]) &&
                    areas[candidate] < parent_area) {
                    parent[index] = static_cast<int>(candidate);
                    parent_area = areas[candidate];
                }
            }
        }
        const auto depth = [&](std::size_t index) {
            int value{};
            for (int current = parent[index]; current >= 0; current = parent[current]) {
                if (++value > static_cast<int>(contours.size())) {
                    throw std::runtime_error("Text profile containment is cyclic");
                }
            }
            return value;
        };
        const auto polygon_profile = [&](const Contour& contour) {
            zima::kernel::ExtrusionRequest::PolygonProfile profile;
            double signed_area=0;
            for(std::size_t i=0;i<contour.size();++i) {
                const auto& a=contour[i];const auto& b=contour[(i+1)%contour.size()];signed_area+=a[0]*b[1]-b[0]*a[1];
                profile.vertices.push_back(sketch.world_point(a[0],a[1]));
            }
            // Profile loops have one common winding. The kernel reverses a
            // hole exactly once; glyph rendering keeps its original winding.
            if(signed_area<0)std::reverse(profile.vertices.begin(),profile.vertices.end());
            return profile;
        };
        std::vector<zima::kernel::ExtrusionRequest::ProfileRegion> regions;
        for (std::size_t index = 0; index < contours.size(); ++index) {
            if (depth(index) % 2 != 0) continue;
            zima::kernel::ExtrusionRequest::ProfileRegion region;
            region.region_id = "profile-region:" + contour_ids[index];
            region.outer_boundary_id = contour_ids[index];
            region.outer_profile = polygon_profile(contours[index]);
            region.outer_edge_source_ids.assign(
                contours[index].size(), contour_source_ids[index]);
            for (std::size_t child = 0; child < contours.size(); ++child) {
                if (parent[child] == static_cast<int>(index)) {
                    region.inner_profiles.push_back(polygon_profile(contours[child]));
                    region.inner_boundary_ids.push_back(contour_ids[child]);
                    region.inner_edge_source_ids.push_back(
                        std::vector<std::string>(contours[child].size(),
                                                 contour_source_ids[child]));
                    region.inner_vertex_source_ids.push_back({});
                }
            }
            regions.push_back(std::move(region));
        }
        if (regions.empty()) throw std::runtime_error("Text profile has no solid region");
        request.outer_profile = std::move(regions.front().outer_profile);
        request.inner_profiles = std::move(regions.front().inner_profiles);
        request.profile_region_id = std::move(regions.front().region_id);
        request.outer_boundary_id = std::move(regions.front().outer_boundary_id);
        request.inner_boundary_ids = std::move(regions.front().inner_boundary_ids);
        request.outer_edge_source_ids =
            std::move(regions.front().outer_edge_source_ids);
        request.inner_edge_source_ids =
            std::move(regions.front().inner_edge_source_ids);
        request.outer_vertex_source_ids =
            std::move(regions.front().outer_vertex_source_ids);
        request.inner_vertex_source_ids =
            std::move(regions.front().inner_vertex_source_ids);
        request.additional_profile_regions.assign(
            std::make_move_iterator(regions.begin() + 1),
            std::make_move_iterator(regions.end()));
        return finalize(std::move(request));
    }
    const auto closed_spline = std::find_if(profile_splines.begin(), profile_splines.end(),
        [](const auto* spline) { return spline->closed; });
    if (closed_spline != profile_splines.end()) {
        if(std::ranges::any_of(profile_splines,[](const auto* c){return !c->closed;}) ||
           !profile_segments.empty() || !profile_arcs.empty() || !profile_elliptical_arcs.empty())
            throw std::runtime_error("Closed spline profiles cannot share an open boundary");
        struct Boundary {std::string id;ProfileLoop loop;ProfilePolygon sample;double area{};int parent{-1};};
        std::vector<Boundary> boundaries;
        for(const auto* spline:profile_splines) {
            auto exact=exact_spline(*spline);
            zima::kernel::ExtrusionRequest::CurvedProfile curved;curved.curves.push_back(exact);
            ProfileLoop loop=curved;
            // Keep a complete rational quadratic circle analytic. Comparing
            // differently sampled circular polygons invents crossings at small offsets.
            if(exact.degree==2 && !exact.knots.empty() && exact.control_points.size()<=9) {
                const zima::kernel::BSplineGeometry geometry{exact.degree,exact.control_points,exact.knots,exact.weights};
                const auto at=[&](double t){const auto p=zima::kernel::bspline_value(geometry,t);return sketch.local_point(p);};
                const auto a=at(0),b=at(.25),c=at(.5);
                const double bx=b[0]-a[0],by=b[1]-a[1],cx=c[0]-a[0],cy=c[1]-a[1],det=2*(bx*cy-by*cx);
                if(std::abs(det)>1e-14) {
                    const double b2=bx*bx+by*by,c2=cx*cx+cy*cy;
                    const std::array center{a[0]+(b2*cy-c2*by)/det,a[1]+(bx*c2-cx*b2)/det};
                    const double radius=std::hypot(a[0]-center[0],a[1]-center[1]);bool circular=true;
                    const double first=exact.knots.front(),range=exact.knots.back()-first;
                    for(std::size_t k=1;k<exact.knots.size()&&circular;++k)if(exact.knots[k]>exact.knots[k-1])
                        for(unsigned j=0;j<=8;++j){const double t=(exact.knots[k-1]+(exact.knots[k]-exact.knots[k-1])*j/8.-first)/range;const auto p=at(t);
                            if(std::abs(std::hypot(p[0]-center[0],p[1]-center[1])-radius)>1e-10){circular=false;break;}}
                    if(circular)loop=zima::kernel::ExtrusionRequest::CircleProfile{sketch.world_point(center[0],center[1]),radius};
                }
            }
            boundaries.push_back({spline->id,std::move(loop)});
        }
        for(const auto* circle:profile_circles){const auto* p=sketch.find_point(circle->center_point_id);boundaries.push_back({circle->id,zima::kernel::ExtrusionRequest::CircleProfile{sketch.world_point(p->x,p->y),circle->radius}});}
        for(const auto* ellipse:profile_ellipses) {
            const auto* p=sketch.find_point(ellipse->center_point_id);
            const bool swap=ellipse->major_radius<ellipse->minor_radius;
            const double angle=ellipse->rotation+(swap?std::numbers::pi/2:0);
            const auto a=sketch.world_point(p->x+std::cos(angle),p->y+std::sin(angle)),o=sketch.world_point(p->x,p->y);
            boundaries.push_back({ellipse->id,zima::kernel::ExtrusionRequest::EllipseProfile{o,{a.x-o.x,a.y-o.y,a.z-o.z},std::max(ellipse->major_radius,ellipse->minor_radius),std::min(ellipse->major_radius,ellipse->minor_radius)}});
        }
        const auto contains=[](const ProfilePolygon& polygon,const std::array<double,2>& p){bool inside=false;for(std::size_t i=0,j=polygon.size()-1;i<polygon.size();j=i++){
            const auto a=polygon[i],b=polygon[j];if((a[1]>p[1])!=(b[1]>p[1])&&p[0]<(b[0]-a[0])*(p[1]-a[1])/(b[1]-a[1])+a[0])inside=!inside;}return inside;};
        const auto cross=[](const auto& a,const auto& b,const auto& c){return (b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]);};
        const auto intersects=[&](const auto& a,const auto& b,const auto& c,const auto& d){
            const double ab_c=cross(a,b,c),ab_d=cross(a,b,d),cd_a=cross(c,d,a),cd_b=cross(c,d,b);
            if(ab_c*ab_d<0&&cd_a*cd_b<0)return true;
            const auto on=[&](const auto& p,const auto& a,const auto& b){return std::abs(cross(a,b,p))<1e-10&&p[0]>=std::min(a[0],b[0])-1e-10&&p[0]<=std::max(a[0],b[0])+1e-10&&p[1]>=std::min(a[1],b[1])-1e-10&&p[1]<=std::max(a[1],b[1])+1e-10;};
            return on(a,c,d)||on(b,c,d)||on(c,a,b)||on(d,a,b);
        };
        for(auto& b:boundaries){b.sample=sampled_profile_loop(b.loop,sketch);if(b.sample.size()<3)throw std::runtime_error("Degenerate closed profile");
            for(std::size_t i=0;i<b.sample.size();++i){const auto a=b.sample[i],c=b.sample[(i+1)%b.sample.size()];b.area+=a[0]*c[1]-a[1]*c[0];}
            // Circle/Ellipse wires follow the requested profile normal. Give
            // exact closed spline wires that same orientation before adding holes.
            if(b.area*(direction_mode==ExtrusionDirection::Reverse?-1:1)<0)
                if(auto* loop=std::get_if<zima::kernel::ExtrusionRequest::CurvedProfile>(&b.loop)) {
                    std::reverse(loop->curves.begin(),loop->curves.end());
                    for(auto& variant:loop->curves)if(auto* curve=std::get_if<zima::kernel::ExtrusionRequest::BSplineCurve>(&variant)) {
                        std::swap(curve->start,curve->end);std::reverse(curve->control_points.begin(),curve->control_points.end());
                        zima::kernel::reverse_bspline_parameters(curve->knots,curve->weights);
                    }
                }
            b.area=std::abs(b.area)/2;
        }
        for(std::size_t i=0;i<boundaries.size();++i)for(std::size_t j=i+1;j<boundaries.size();++j)
            for(std::size_t a=0;a<boundaries[i].sample.size();++a)for(std::size_t b=0;b<boundaries[j].sample.size();++b)
                if(intersects(boundaries[i].sample[a],boundaries[i].sample[(a+1)%boundaries[i].sample.size()],boundaries[j].sample[b],boundaries[j].sample[(b+1)%boundaries[j].sample.size()]))throw std::runtime_error("Closed profile boundaries overlap or touch");
        for(std::size_t i=0;i<boundaries.size();++i){double area=std::numeric_limits<double>::infinity();for(std::size_t j=0;j<boundaries.size();++j)
            if(boundaries[j].area>boundaries[i].area&&boundaries[j].area<area&&contains(boundaries[j].sample,boundaries[i].sample.front())){boundaries[i].parent=static_cast<int>(j);area=boundaries[j].area;}}
        std::vector<ProfileRegion> regions;
        for(std::size_t i=0;i<boundaries.size();++i){unsigned depth=0;for(int p=boundaries[i].parent;p>=0;p=boundaries[p].parent)if(++depth>boundaries.size())throw std::runtime_error("Cyclic profile nesting");if(depth%2)continue;
            ProfileRegion region;region.region_id="profile-region:"+boundaries[i].id;region.outer_boundary_id=boundaries[i].id;region.outer_edge_source_ids={boundaries[i].id};region.outer_profile=boundaries[i].loop;
            for(const auto& inner:boundaries)if(inner.parent==static_cast<int>(i)){region.inner_boundary_ids.push_back(inner.id);region.inner_edge_source_ids.push_back({inner.id});region.inner_vertex_source_ids.push_back({});region.inner_profiles.push_back(inner.loop);}regions.push_back(std::move(region));}
        assign_regions(request,std::move(regions));return finalize(std::move(request));
    }
    if (!profile_ellipses.empty()) {
        if (profile_ellipses.size() != 1 || !profile_segments.empty() ||
            !profile_circles.empty() || !profile_arcs.empty() ||
            !profile_elliptical_arcs.empty()) {
            throw std::runtime_error(
                "Ellipse profile must currently be one standalone closed loop");
        }
        const auto* ellipse = profile_ellipses.front();
        const auto* center = sketch.find_point(ellipse->center_point_id);
        const auto* major = sketch.find_point(ellipse->major_point_id);
        const auto* minor = sketch.find_point(ellipse->minor_point_id);
        auto center_world = sketch.world_point(center->x, center->y);
        auto axis_point = ellipse->major_radius >= ellipse->minor_radius
            ? sketch.world_point(major->x, major->y)
            : sketch.world_point(minor->x, minor->y);
        const double major_radius = std::max(
            ellipse->major_radius, ellipse->minor_radius);
        const double minor_radius = std::min(
            ellipse->major_radius, ellipse->minor_radius);
        request.outer_profile = zima::kernel::ExtrusionRequest::EllipseProfile{
            center_world,
            {(axis_point.x - center_world.x) / major_radius,
             (axis_point.y - center_world.y) / major_radius,
             (axis_point.z - center_world.z) / major_radius},
            major_radius, minor_radius};
        request.outer_boundary_id = ellipse->id;
        request.outer_edge_source_ids = {ellipse->id};
        request.profile_region_id = "profile-region:" + ellipse->id;
        return finalize(std::move(request));
    }
    if (!profile_arcs.empty() || !profile_elliptical_arcs.empty() ||
        !profile_splines.empty()) {
        struct CurveRecord {
            std::string id;
            std::string start_point_id;
            std::string end_point_id;
            std::array<double, 2> start;
            std::array<double, 2> end;
            std::variant<zima::kernel::ExtrusionRequest::LineCurve,
                         zima::kernel::ExtrusionRequest::ArcCurve,
                         zima::kernel::ExtrusionRequest::EllipticalArcCurve,
                         zima::kernel::ExtrusionRequest::BSplineCurve> curve;
            std::size_t start_node{};
            std::size_t end_node{};
        };
        std::vector<CurveRecord> curves;
        for (const auto* segment : profile_segments) {
            const auto* first = sketch.find_point(segment->first_point_id);
            const auto* second = sketch.find_point(segment->second_point_id);
            curves.push_back({segment->id, segment->first_point_id,
                segment->second_point_id, {first->x, first->y},
                {second->x, second->y},
                zima::kernel::ExtrusionRequest::LineCurve{
                    sketch.world_point(first->x, first->y),
                    sketch.world_point(second->x, second->y)}});
        }
        for (const auto* arc : profile_arcs) {
            const auto* center = sketch.find_point(arc->center_point_id);
            const auto* start_point = sketch.find_point(arc->start_point_id);
            const auto* end_point = sketch.find_point(arc->end_point_id);
            const double middle_angle = 0.5 * (arc->start_angle + arc->end_angle);
            const std::array<double, 2> start{
                start_point->x, start_point->y};
            const std::array<double, 2> middle{
                center->x + arc->radius * std::cos(middle_angle),
                center->y + arc->radius * std::sin(middle_angle)};
            const std::array<double, 2> end{
                end_point->x, end_point->y};
            curves.push_back({arc->id, arc->start_point_id, arc->end_point_id,
                start, end,
                zima::kernel::ExtrusionRequest::ArcCurve{
                    sketch.world_point(start[0], start[1]),
                    sketch.world_point(middle[0], middle[1]),
                    sketch.world_point(end[0], end[1])}});
        }
        for (const auto* arc : profile_elliptical_arcs) {
            const auto* start = sketch.find_point(arc->start_point_id);
            const auto* end = sketch.find_point(arc->end_point_id);
            curves.push_back({arc->id, arc->start_point_id, arc->end_point_id,
                {start->x, start->y}, {end->x, end->y},
                exact_elliptical_arc(*arc)});
        }
        for (const auto* spline : profile_splines) {
            const auto* first = sketch.find_point(spline->control_point_ids.front());
            const auto* last = sketch.find_point(spline->control_point_ids.back());
            curves.push_back({spline->id, spline->control_point_ids.front(),
                spline->control_point_ids.back(), {first->x, first->y},
                {last->x, last->y}, exact_spline(*spline)});
        }
        std::vector<std::string> nodes;
        std::vector<std::vector<std::size_t>> incident_curves;
        const auto node_for = [&](const std::string& point_id) {
            for (std::size_t index = 0; index < nodes.size(); ++index) {
                if (nodes[index] == point_id) return index;
            }
            nodes.push_back(point_id);
            incident_curves.emplace_back();
            return nodes.size() - 1;
        };
        for (std::size_t index = 0; index < curves.size(); ++index) {
            curves[index].start_node = node_for(curves[index].start_point_id);
            curves[index].end_node = node_for(curves[index].end_point_id);
            incident_curves[curves[index].start_node].push_back(index);
            incident_curves[curves[index].end_node].push_back(index);
        }
        for (const auto& incident : incident_curves) {
            if (incident.size() != 2) {
                throw std::runtime_error(
                    "Curved Extrusion profile must be one closed non-branching loop");
            }
        }
        const auto first_curve = static_cast<std::size_t>(std::distance(
            curves.begin(), std::min_element(curves.begin(), curves.end(),
                [](const auto& left, const auto& right) {
                    return left.id < right.id;
                })));
        const std::size_t first_node = curves[first_curve].start_node;
        std::size_t current_node = first_node;
        std::optional<std::size_t> previous_curve;
        std::unordered_set<std::size_t> visited;
        zima::kernel::ExtrusionRequest::CurvedProfile ordered;
        std::vector<std::string> ordered_source_ids;
        std::vector<std::string> ordered_vertex_source_ids;
        do {
            auto candidates = incident_curves[current_node];
            std::sort(candidates.begin(), candidates.end(), [&](auto left, auto right) {
                return curves[left].id < curves[right].id;
            });
            const std::size_t next = previous_curve && candidates.front() == *previous_curve
                ? candidates.back() : candidates.front();
            if (!visited.insert(next).second) {
                throw std::runtime_error(
                    "Curved Extrusion profile contains multiple loops");
            }
            auto exact_curve = curves[next].curve;
            const bool forward = curves[next].start_node == current_node;
            if (!forward) {
                std::visit([](auto& curve) {
                    std::swap(curve.start, curve.end);
                    if constexpr (std::is_same_v<std::decay_t<decltype(curve)>,
                                      zima::kernel::ExtrusionRequest::EllipticalArcCurve>) {
                        const double old_start = curve.start_parameter;
                        const double old_end = curve.end_parameter;
                        curve.reversed = !curve.reversed;
                        curve.start_parameter = -old_end;
                        curve.end_parameter = -old_start;
                    }
                    if constexpr (std::is_same_v<std::decay_t<decltype(curve)>,
                                      zima::kernel::ExtrusionRequest::BSplineCurve>) {
                        std::reverse(curve.control_points.begin(),
                                     curve.control_points.end());
                        zima::kernel::reverse_bspline_parameters(curve.knots, curve.weights);
                    }
                },
                           exact_curve);
            }
            ordered.curves.push_back(std::move(exact_curve));
            ordered_source_ids.push_back(curves[next].id);
            ordered_vertex_source_ids.push_back(nodes[current_node]);
            current_node = forward
                ? curves[next].end_node : curves[next].start_node;
            previous_curve = next;
        } while (current_node != first_node);
        if (visited.size() != curves.size()) {
            throw std::runtime_error(
                "Curved Extrusion profile contains disconnected loops");
        }
        request.outer_profile = std::move(ordered);
        request.outer_edge_source_ids = std::move(ordered_source_ids);
        request.outer_vertex_source_ids =
            std::move(ordered_vertex_source_ids);
        std::vector<std::string> curve_ids;
        for (const auto& curve : curves) curve_ids.push_back(curve.id);
        request.outer_boundary_id = stable_profile_id("curve-loop", curve_ids);
        request.profile_region_id = "profile-region:" + request.outer_boundary_id;
        for (const auto* circle : profile_circles) {
            const auto* center = sketch.find_point(circle->center_point_id);
            request.inner_profiles.push_back(
                zima::kernel::ExtrusionRequest::CircleProfile{
                    sketch.world_point(center->x, center->y), circle->radius});
            request.inner_boundary_ids.push_back(circle->id);
            request.inner_edge_source_ids.push_back({circle->id});
            request.inner_vertex_source_ids.push_back({});
        }
        return finalize(std::move(request));
    }
    const auto circle_profile = [&](const auto* circle) {
        const auto* center = sketch.find_point(circle->center_point_id);
        return zima::kernel::ExtrusionRequest::CircleProfile{
            sketch.world_point(center->x, center->y), circle->radius};
    };
    if (profile_segments.empty()) {
        if (profile_circles.empty()) {
            throw std::runtime_error("Extrusion profile has no closed geometry");
        }
        std::vector<int> parent(profile_circles.size(), -1);
        for (std::size_t first = 0; first < profile_circles.size(); ++first) {
            const auto* first_center =
                sketch.find_point(profile_circles[first]->center_point_id);
            double parent_radius = std::numeric_limits<double>::infinity();
            for (std::size_t second = 0; second < profile_circles.size(); ++second) {
                if (first == second) continue;
                const auto* second_center =
                    sketch.find_point(profile_circles[second]->center_point_id);
                const double distance = std::hypot(
                    first_center->x - second_center->x,
                    first_center->y - second_center->y);
                const double first_radius = profile_circles[first]->radius;
                const double second_radius = profile_circles[second]->radius;
                if (distance <= first_radius + second_radius + 1.0e-9 &&
                    distance + std::min(first_radius, second_radius) >=
                        std::max(first_radius, second_radius) - 1.0e-9) {
                    throw std::runtime_error(
                        "Circular profile boundaries overlap or touch");
                }
                if (distance + first_radius < second_radius - 1.0e-9 &&
                    second_radius < parent_radius) {
                    parent[first] = static_cast<int>(second);
                    parent_radius = second_radius;
                }
            }
        }
        const auto depth = [&](std::size_t index) {
            int result{};
            for (int current = parent[index]; current >= 0; current = parent[current]) {
                if (++result > static_cast<int>(profile_circles.size())) {
                    throw std::runtime_error("Circular profile containment is cyclic");
                }
            }
            return result;
        };
        std::vector<ProfileRegion> regions;
        for (std::size_t index = 0; index < profile_circles.size(); ++index) {
            if (depth(index) % 2 != 0) continue;
            ProfileRegion region;
            region.region_id = "profile-region:" + profile_circles[index]->id;
            region.outer_boundary_id = profile_circles[index]->id;
            region.outer_profile = circle_profile(profile_circles[index]);
            region.outer_edge_source_ids = {profile_circles[index]->id};
            for (std::size_t child = 0; child < profile_circles.size(); ++child) {
                if (parent[child] == static_cast<int>(index)) {
                    region.inner_boundary_ids.push_back(profile_circles[child]->id);
                    region.inner_profiles.push_back(circle_profile(profile_circles[child]));
                    region.inner_edge_source_ids.push_back(
                        {profile_circles[child]->id});
                    region.inner_vertex_source_ids.push_back({});
                }
            }
            regions.push_back(std::move(region));
        }
        assign_regions(request, std::move(regions));
        return finalize(std::move(request));
    }
    if (profile_circles.empty()) {
        std::unordered_map<std::string,
            std::vector<const zima::sketcher::SketchSegment*>> incident;
        for (const auto* segment : profile_segments) {
            incident[segment->first_point_id].push_back(segment);
            incident[segment->second_point_id].push_back(segment);
        }
        for (const auto& [point_id, segments] : incident) {
            if (segments.size() != 2) {
                throw std::runtime_error(
                    "Segment profile must contain closed non-branching loops");
            }
        }
        struct PolygonLoop {
            ProfilePolygon points;
            std::vector<std::string> segment_ids;
            std::vector<std::string> point_ids;
            int parent{-1};
            double area{};
        };
        std::vector<PolygonLoop> loops;
        std::unordered_set<std::string> visited;
        std::vector<const zima::sketcher::SketchSegment*> starts = profile_segments;
        std::sort(starts.begin(), starts.end(), [](const auto* left, const auto* right) {
            return left->id < right->id;
        });
        for (const auto* start_segment : starts) {
            if (visited.contains(start_segment->id)) continue;
            PolygonLoop loop;
            std::string start = start_segment->first_point_id;
            std::string current = start;
            const zima::sketcher::SketchSegment* previous{};
            do {
                const auto* point = sketch.find_point(current);
                loop.points.push_back({point->x, point->y});
                loop.point_ids.push_back(current);
                auto candidates = incident.at(current);
                std::sort(candidates.begin(), candidates.end(),
                    [](const auto* left, const auto* right) { return left->id < right->id; });
                const auto* next = candidates.front() == previous
                    ? candidates.back() : candidates.front();
                if (!visited.insert(next->id).second) {
                    throw std::runtime_error("Segment profile loop repeats an edge");
                }
                loop.segment_ids.push_back(next->id);
                current = next->first_point_id == current
                    ? next->second_point_id : next->first_point_id;
                previous = next;
            } while (current != start);
            loops.push_back(std::move(loop));
        }
        const auto cross = [](const auto& a, const auto& b, const auto& c) {
            return (b[0] - a[0]) * (c[1] - a[1]) -
                (b[1] - a[1]) * (c[0] - a[0]);
        };
        const auto on_segment = [&](const auto& point, const auto& a, const auto& b) {
            return std::abs(cross(a, b, point)) <= 1.0e-9 &&
                point[0] >= std::min(a[0], b[0]) - 1.0e-9 &&
                point[0] <= std::max(a[0], b[0]) + 1.0e-9 &&
                point[1] >= std::min(a[1], b[1]) - 1.0e-9 &&
                point[1] <= std::max(a[1], b[1]) + 1.0e-9;
        };
        const auto intersects = [&](const auto& a, const auto& b,
                                     const auto& c, const auto& d) {
            const double ab_c = cross(a, b, c), ab_d = cross(a, b, d);
            const double cd_a = cross(c, d, a), cd_b = cross(c, d, b);
            return ((ab_c > 1.0e-9 && ab_d < -1.0e-9) ||
                    (ab_c < -1.0e-9 && ab_d > 1.0e-9)) &&
                       ((cd_a > 1.0e-9 && cd_b < -1.0e-9) ||
                        (cd_a < -1.0e-9 && cd_b > 1.0e-9)) ||
                on_segment(c, a, b) || on_segment(d, a, b) ||
                on_segment(a, c, d) || on_segment(b, c, d);
        };
        const auto contains = [](const ProfilePolygon& polygon,
                                 const std::array<double, 2>& point) {
            bool inside = false;
            for (std::size_t i = 0, j = polygon.size() - 1;
                 i < polygon.size(); j = i++) {
                const auto& a = polygon[i]; const auto& b = polygon[j];
                if ((a[1] > point[1]) != (b[1] > point[1]) &&
                    point[0] < (b[0] - a[0]) * (point[1] - a[1]) /
                            (b[1] - a[1]) + a[0]) inside = !inside;
            }
            return inside;
        };
        for (std::size_t first = 0; first < loops.size(); ++first) {
            for (std::size_t edge = 0; edge < loops[first].points.size(); ++edge) {
                const auto& a = loops[first].points[edge];
                const auto& b = loops[first].points[(edge + 1) % loops[first].points.size()];
                loops[first].area += a[0] * b[1] - b[0] * a[1];
                for (std::size_t other = edge + 1; other < loops[first].points.size(); ++other) {
                    if (other == edge + 1 || (edge == 0 && other + 1 == loops[first].points.size())) continue;
                    if (intersects(a, b, loops[first].points[other],
                            loops[first].points[(other + 1) % loops[first].points.size()])) {
                        throw std::runtime_error("Segment profile loop self-intersects");
                    }
                }
            }
            loops[first].area = std::abs(loops[first].area) * 0.5;
            if (loops[first].area <= 1.0e-12) {
                throw std::runtime_error("Segment profile loop has zero area");
            }
            for (std::size_t second = first + 1; second < loops.size(); ++second) {
                for (std::size_t a = 0; a < loops[first].points.size(); ++a) {
                    for (std::size_t b = 0; b < loops[second].points.size(); ++b) {
                        if (intersects(loops[first].points[a],
                                loops[first].points[(a + 1) % loops[first].points.size()],
                                loops[second].points[b],
                                loops[second].points[(b + 1) % loops[second].points.size()])) {
                            throw std::runtime_error("Segment profile loops overlap or touch");
                        }
                    }
                }
            }
        }
        for (std::size_t index = 0; index < loops.size(); ++index) {
            double parent_area = std::numeric_limits<double>::infinity();
            for (std::size_t candidate = 0; candidate < loops.size(); ++candidate) {
                if (candidate != index && loops[candidate].area > loops[index].area &&
                    contains(loops[candidate].points, loops[index].points.front()) &&
                    loops[candidate].area < parent_area) {
                    loops[index].parent = static_cast<int>(candidate);
                    parent_area = loops[candidate].area;
                }
            }
        }
        const auto depth = [&](std::size_t index) {
            int result{};
            for (int current = loops[index].parent; current >= 0; current = loops[current].parent) {
                if (++result > static_cast<int>(loops.size())) {
                    throw std::runtime_error("Segment profile containment is cyclic");
                }
            }
            return result;
        };
        std::vector<ProfileRegion> regions;
        for (std::size_t index = 0; index < loops.size(); ++index) {
            if (depth(index) % 2 != 0) continue;
            ProfileRegion region;
            region.outer_boundary_id = stable_profile_id(
                "segment-loop", loops[index].segment_ids);
            region.region_id = "profile-region:" + region.outer_boundary_id;
            zima::kernel::ExtrusionRequest::PolygonProfile outer;
            for (const auto& point : loops[index].points) {
                outer.vertices.push_back(sketch.world_point(point[0], point[1]));
            }
            region.outer_profile = std::move(outer);
            region.outer_edge_source_ids = loops[index].segment_ids;
            region.outer_vertex_source_ids = loops[index].point_ids;
            for (std::size_t child = 0; child < loops.size(); ++child) {
                if (loops[child].parent != static_cast<int>(index)) continue;
                region.inner_boundary_ids.push_back(stable_profile_id(
                    "segment-loop", loops[child].segment_ids));
                zima::kernel::ExtrusionRequest::PolygonProfile inner;
                for (const auto& point : loops[child].points) {
                    inner.vertices.push_back(sketch.world_point(point[0], point[1]));
                }
                region.inner_profiles.push_back(std::move(inner));
                region.inner_edge_source_ids.push_back(loops[child].segment_ids);
                region.inner_vertex_source_ids.push_back(loops[child].point_ids);
            }
            regions.push_back(std::move(region));
        }
        assign_regions(request, std::move(regions));
        return finalize(std::move(request));
    }
    if (profile_segments.size() < 3) {
        throw std::runtime_error("Extrusion profile requires at least three segments");
    }
    std::unordered_map<std::string, std::vector<const zima::sketcher::SketchSegment*>>
        incident;
    for (const auto* segment : profile_segments) {
        incident[segment->first_point_id].push_back(segment);
        incident[segment->second_point_id].push_back(segment);
    }
    for (const auto& [point_id, segments] : incident) {
        if (segments.size() != 2) {
            throw std::runtime_error(
                "Extrusion profile must be one closed non-branching loop");
        }
    }
    std::string current = std::min_element(
        incident.begin(), incident.end(), [](const auto& left, const auto& right) {
            return left.first < right.first;
        })->first;
    const std::string start = current;
    const zima::sketcher::SketchSegment* previous{};
    std::unordered_set<std::string> visited_segments;
    std::vector<std::string> ordered_segment_ids;
    std::vector<std::string> ordered_point_ids;
    std::vector<std::array<double, 2>> polygon;
    do {
        const auto* point = sketch.find_point(current);
        polygon.push_back({point->x, point->y});
        ordered_point_ids.push_back(current);
        std::get<zima::kernel::ExtrusionRequest::PolygonProfile>(
            request.outer_profile)
            .vertices.push_back(sketch.world_point(point->x, point->y));
        auto candidates = incident.at(current);
        std::sort(candidates.begin(), candidates.end(), [](const auto* left, const auto* right) {
            return left->id < right->id;
        });
        const auto* next = candidates.front() == previous
            ? candidates.back() : candidates.front();
        if (!visited_segments.insert(next->id).second) {
            throw std::runtime_error("Extrusion profile contains multiple loops");
        }
        ordered_segment_ids.push_back(next->id);
        current = next->first_point_id == current
            ? next->second_point_id : next->first_point_id;
        previous = next;
    } while (current != start);
    if (visited_segments.size() != profile_segments.size()) {
        throw std::runtime_error("Extrusion profile contains disconnected loops");
    }
    const auto orientation = [](const auto& first, const auto& second,
                                const auto& third) {
        return (second[0] - first[0]) * (third[1] - first[1]) -
            (second[1] - first[1]) * (third[0] - first[0]);
    };
    const auto lies_on_segment = [](const auto& point, const auto& first,
                                    const auto& second) {
        return point[0] >= std::min(first[0], second[0]) - 1.0e-9 &&
            point[0] <= std::max(first[0], second[0]) + 1.0e-9 &&
            point[1] >= std::min(first[1], second[1]) - 1.0e-9 &&
            point[1] <= std::max(first[1], second[1]) + 1.0e-9;
    };
    for (std::size_t first = 0; first < polygon.size(); ++first) {
        const std::size_t first_next = (first + 1) % polygon.size();
        for (std::size_t second = first + 1; second < polygon.size(); ++second) {
            const std::size_t second_next = (second + 1) % polygon.size();
            if (first == second_next || first_next == second) continue;
            const double first_a = orientation(
                polygon[first], polygon[first_next], polygon[second]);
            const double first_b = orientation(
                polygon[first], polygon[first_next], polygon[second_next]);
            const double second_a = orientation(
                polygon[second], polygon[second_next], polygon[first]);
            const double second_b = orientation(
                polygon[second], polygon[second_next], polygon[first_next]);
            const bool proper_crossing =
                ((first_a > 1.0e-9 && first_b < -1.0e-9) ||
                 (first_a < -1.0e-9 && first_b > 1.0e-9)) &&
                ((second_a > 1.0e-9 && second_b < -1.0e-9) ||
                 (second_a < -1.0e-9 && second_b > 1.0e-9));
            const bool touching =
                (std::abs(first_a) <= 1.0e-9 && lies_on_segment(
                    polygon[second], polygon[first], polygon[first_next])) ||
                (std::abs(first_b) <= 1.0e-9 && lies_on_segment(
                    polygon[second_next], polygon[first], polygon[first_next])) ||
                (std::abs(second_a) <= 1.0e-9 && lies_on_segment(
                    polygon[first], polygon[second], polygon[second_next])) ||
                (std::abs(second_b) <= 1.0e-9 && lies_on_segment(
                    polygon[first_next], polygon[second], polygon[second_next]));
            if (proper_crossing || touching) {
                throw std::runtime_error(
                    "Extrusion outer profile must not self-intersect");
            }
        }
    }
    double signed_area{};
    for (std::size_t index = 0; index < polygon.size(); ++index) {
        const auto& first = polygon[index];
        const auto& second = polygon[(index + 1) % polygon.size()];
        signed_area += first[0] * second[1] - second[0] * first[1];
    }
    if (std::abs(signed_area) <= 1.0e-12) {
        throw std::runtime_error("Extrusion outer profile has zero area");
    }
    if (signed_area < 0.0) {
        std::reverse(polygon.begin(), polygon.end());
        auto& vertices =
            std::get<zima::kernel::ExtrusionRequest::PolygonProfile>(
                request.outer_profile).vertices;
        std::reverse(vertices.begin(), vertices.end());
        std::reverse(ordered_segment_ids.begin(), ordered_segment_ids.end());
        std::rotate(ordered_segment_ids.begin(),
                    ordered_segment_ids.begin() + 1,
                    ordered_segment_ids.end());
        std::reverse(ordered_point_ids.begin(), ordered_point_ids.end());
    }
    std::vector<std::string> segment_ids;
    for (const auto* segment : profile_segments) segment_ids.push_back(segment->id);
    request.outer_boundary_id = stable_profile_id("segment-loop", segment_ids);
    request.outer_edge_source_ids = std::move(ordered_segment_ids);
    request.outer_vertex_source_ids = std::move(ordered_point_ids);
    request.profile_region_id = "profile-region:" + request.outer_boundary_id;
    const auto circle_inside_polygon = [&](const auto* circle) {
        const auto* center = sketch.find_point(circle->center_point_id);
        bool inside = false;
        double minimum_edge_distance = std::numeric_limits<double>::infinity();
        for (std::size_t index = 0; index < polygon.size(); ++index) {
            const auto& first = polygon[index];
            const auto& second = polygon[(index + 1) % polygon.size()];
            if ((first[1] > center->y) != (second[1] > center->y) &&
                center->x < (second[0] - first[0]) * (center->y - first[1]) /
                        (second[1] - first[1]) + first[0]) {
                inside = !inside;
            }
            const double dx = second[0] - first[0];
            const double dy = second[1] - first[1];
            const double length_squared = dx * dx + dy * dy;
            if (length_squared <= 1.0e-18) {
                throw std::runtime_error(
                    "Extrusion profile contains a zero-length segment");
            }
            const double parameter = std::clamp(
                ((center->x - first[0]) * dx + (center->y - first[1]) * dy) /
                    length_squared,
                0.0, 1.0);
            minimum_edge_distance = std::min(minimum_edge_distance, std::hypot(
                center->x - (first[0] + parameter * dx),
                center->y - (first[1] + parameter * dy)));
        }
        return inside && minimum_edge_distance > circle->radius + 1.0e-9;
    };
    for (const auto* circle : profile_circles) {
        if (!circle_inside_polygon(circle)) {
            throw std::runtime_error(
                "Circular extrusion hole must lie strictly inside the outer loop");
        }
        request.inner_profiles.push_back(circle_profile(circle));
        request.inner_boundary_ids.push_back(circle->id);
        request.inner_edge_source_ids.push_back({circle->id});
        request.inner_vertex_source_ids.push_back({});
    }
    for (std::size_t first = 0; first < profile_circles.size(); ++first) {
        const auto* first_center =
            sketch.find_point(profile_circles[first]->center_point_id);
        for (std::size_t second = first + 1; second < profile_circles.size(); ++second) {
            const auto* second_center =
                sketch.find_point(profile_circles[second]->center_point_id);
            if (std::hypot(first_center->x - second_center->x,
                           first_center->y - second_center->y) <=
                profile_circles[first]->radius +
                    profile_circles[second]->radius + 1.0e-9) {
                throw std::runtime_error("Extrusion holes must not overlap");
            }
        }
    }
    return finalize(std::move(request));
}

zima::kernel::ExtrusionRequest body_profile_request(
    const zima::sketcher::Sketch&, double, ExtrusionDirection,
    ProfileResultType, double, ThinMode);

zima::kernel::RevolutionRequest revolution_request(
    const zima::sketcher::Sketch& sketch,
    const std::string& axis_segment_id, double angle_degrees,
    ProfileResultType result_type = ProfileResultType::Solid,
    double thickness = 1.0, ThinMode thin_mode = ThinMode::OneSide,
    const zima::kernel::ViewerAxis* referenced_axis = nullptr) {
    if (!std::isfinite(angle_degrees) || angle_degrees <= 0.0 ||
        angle_degrees > 360.0) {
        throw std::runtime_error("Revolution angle must be in (0, 360] degrees");
    }
    const auto source = body_profile_request(
        sketch, 1.0, ExtrusionDirection::Forward, result_type, thickness, thin_mode);
    zima::kernel::RevolutionRequest request;
    request.outer_profile = source.outer_profile;
    request.inner_profiles = source.inner_profiles;
    request.additional_profile_regions = source.additional_profile_regions;
    request.profile_region_id = source.profile_region_id;
    request.outer_boundary_id = source.outer_boundary_id;
    request.inner_boundary_ids = source.inner_boundary_ids;
    request.outer_edge_source_ids = source.outer_edge_source_ids;
    request.inner_edge_source_ids = source.inner_edge_source_ids;
    request.outer_vertex_source_ids = source.outer_vertex_source_ids;
    request.inner_vertex_source_ids = source.inner_vertex_source_ids;
    request.profile_normal = source.direction;
    request.wall = source.wall;
    request.surface_result = source.surface_result;
    request.open_profile_end_id = source.open_profile_end_id;
    request.angle_degrees = angle_degrees;
    if(referenced_axis) {
        request.axis_point=referenced_axis->point;request.axis_direction=referenced_axis->direction;
        return request;
    }
    auto axis = sketch.segments.end();
    if (!axis_segment_id.empty()) {
        axis = std::find_if(sketch.segments.begin(), sketch.segments.end(),
            [&](const auto& segment) {
                return segment.id == axis_segment_id && segment.construction &&
                    segment.centerline;
            });
    }
    if (axis == sketch.segments.end()) {
        axis = std::find_if(sketch.segments.begin(), sketch.segments.end(),
            [](const auto& segment) { return segment.construction && segment.centerline; });
    }
    if (axis == sketch.segments.end()) {
        throw std::runtime_error(
            "Revolution requires a persisted green construction centerline");
    }
    const auto* first = sketch.find_point(axis->first_point_id);
    const auto* second = sketch.find_point(axis->second_point_id);
    request.axis_point = sketch.world_point(first->x, first->y);
    const auto axis_end = sketch.world_point(second->x, second->y);
    request.axis_direction = {
        axis_end.x - request.axis_point.x,
        axis_end.y - request.axis_point.y,
        axis_end.z - request.axis_point.z};
    request.angle_degrees = angle_degrees;
    return request;
}

// --- Universal container placement (origin + FRONT/TOP orientation) -------
//
// Ports the reference application's `_plane_reference_rotation` /
// `_rotation_with_local_offset` frame math so every container kind (not just
// Plane construction objects) can be positioned by a point/axis/plane
// reference and oriented by a FRONT/TOP reference pair, with an additional
// manual RX/RY/RZ correction composed on top. The rotation convention
// (columns = local X/Y/Z axes, R = Rz * Ry * Rx) matches
// zima::kernel primitive_transform() exactly, so the resolved degrees can be
// fed to the OCCT adapter unchanged.

zima::kernel::Vec3 placement_vec_normalized(zima::kernel::Vec3 value) {
    const double length = std::sqrt(
        value.x * value.x + value.y * value.y + value.z * value.z);
    if (length <= 1.0e-12) return {0.0, 0.0, 0.0};
    return {value.x / length, value.y / length, value.z / length};
}

zima::kernel::Vec3 placement_vec_cross(
    const zima::kernel::Vec3& a, const zima::kernel::Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x};
}

double placement_vec_dot(
    const zima::kernel::Vec3& a, const zima::kernel::Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

zima::kernel::Vec3 placement_vec_sub(
    const zima::kernel::Vec3& a, const zima::kernel::Vec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

bool placement_vec_is_zero(const zima::kernel::Vec3& value) {
    return std::abs(value.x) <= 1.0e-12 && std::abs(value.y) <= 1.0e-12 &&
        std::abs(value.z) <= 1.0e-12;
}

zima::kernel::Vec3 placement_vec_project_perpendicular(
    const zima::kernel::Vec3& value, const zima::kernel::Vec3& fixed_axis) {
    const double projection = placement_vec_dot(value, fixed_axis);
    return placement_vec_normalized({value.x - projection * fixed_axis.x,
        value.y - projection * fixed_axis.y,
        value.z - projection * fixed_axis.z});
}

using PlacementRotationMatrix = std::array<std::array<double, 3>, 3>;

PlacementRotationMatrix placement_rotation_matrix_from_columns(
    const zima::kernel::Vec3& x_axis, const zima::kernel::Vec3& y_axis,
    const zima::kernel::Vec3& z_axis) {
    return {{{x_axis.x, y_axis.x, z_axis.x},
             {x_axis.y, y_axis.y, z_axis.y},
             {x_axis.z, y_axis.z, z_axis.z}}};
}

PlacementRotationMatrix placement_rotation_matrix_from_euler_degrees(
    const zima::kernel::Vec3& degrees) {
    constexpr double radians_per_degree = std::numbers::pi / 180.0;
    const double cx = std::cos(degrees.x * radians_per_degree);
    const double sx = std::sin(degrees.x * radians_per_degree);
    const double cy = std::cos(degrees.y * radians_per_degree);
    const double sy = std::sin(degrees.y * radians_per_degree);
    const double cz = std::cos(degrees.z * radians_per_degree);
    const double sz = std::sin(degrees.z * radians_per_degree);
    return {{{cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx},
             {sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx},
             {-sy, cy * sx, cy * cx}}};
}

PlacementRotationMatrix placement_rotation_matrix_multiply(
    const PlacementRotationMatrix& a, const PlacementRotationMatrix& b) {
    PlacementRotationMatrix result{};
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 3; ++column) {
            double sum = 0.0;
            for (int inner = 0; inner < 3; ++inner) {
                sum += a[row][inner] * b[inner][column];
            }
            result[row][column] = sum;
        }
    }
    return result;
}

PlacementRotationMatrix placement_rotation_matrix_transpose(
    const PlacementRotationMatrix& value) {
    PlacementRotationMatrix result{};
    for (int row = 0; row < 3; ++row)
        for (int column = 0; column < 3; ++column)
            result[row][column] = value[column][row];
    return result;
}

bool placement_rotation_matrices_equal(const PlacementRotationMatrix& left,
        const PlacementRotationMatrix& right, double tolerance = 1.0e-9) {
    for (int row = 0; row < 3; ++row)
        for (int column = 0; column < 3; ++column)
            if (std::abs(left[row][column] - right[row][column]) > tolerance)
                return false;
    return true;
}

zima::kernel::Vec3 placement_euler_degrees_from_rotation_matrix(
    const PlacementRotationMatrix& matrix) {
    constexpr double degrees_per_radian = 180.0 / std::numbers::pi;
    const double ry = std::asin(std::clamp(-matrix[2][0], -1.0, 1.0));
    double rx;
    double rz;
    if (std::abs(std::cos(ry)) > 1.0e-10) {
        rx = std::atan2(matrix[2][1], matrix[2][2]);
        rz = std::atan2(matrix[1][0], matrix[0][0]);
    } else {
        // Gimbal lock at RY = +/-90 deg: mirror the reference
        // implementation's tie-breaking so a manual RX correction still
        // resolves consistently at this frame.
        rx = std::atan2(matrix[0][1] * (ry >= 0.0 ? 1.0 : -1.0), matrix[1][1]);
        rz = 0.0;
    }
    return {rx * degrees_per_radian, ry * degrees_per_radian,
        rz * degrees_per_radian};
}

// Builds the FRONT (local Y) / TOP (local Z) orthonormal frame from one or
// two supplied directions. With one direction, choose the Euler
// representation whose genuinely free local parameter is zero: FRONT fixes
// RX/RZ and leaves RY, while TOP fixes RX/RY and leaves RZ. This is not merely
// a display convention. It makes the computed, disabled absolute fields
// describe the real reference frame without consuming the remaining DOF.
// std::nullopt means neither direction was supplied.
std::optional<zima::kernel::Vec3> placement_frame_base_rotation_degrees(
    const std::optional<zima::kernel::Vec3>& front_direction,
    const std::optional<zima::kernel::Vec3>& top_direction) {
    if (!front_direction && !top_direction) return std::nullopt;
    zima::kernel::Vec3 x_axis{};
    zima::kernel::Vec3 y_axis{};
    zima::kernel::Vec3 z_axis{};
    if (front_direction && top_direction) {
        y_axis = placement_vec_normalized(*front_direction);
        z_axis = placement_vec_project_perpendicular(*top_direction, y_axis);
        if (placement_vec_is_zero(z_axis)) return std::nullopt;
        x_axis = placement_vec_normalized(placement_vec_cross(y_axis, z_axis));
        z_axis = placement_vec_normalized(placement_vec_cross(x_axis, y_axis));
    } else if (front_direction) {
        y_axis = placement_vec_normalized(*front_direction);
        if (placement_vec_is_zero(y_axis)) return std::nullopt;
        constexpr double degrees_per_radian = 180.0 / std::numbers::pi;
        const double horizontal = std::hypot(y_axis.x, y_axis.y);
        return zima::kernel::Vec3{
            std::atan2(y_axis.z, horizontal) * degrees_per_radian,
            0.0,
            // At the pole the azimuth is undefined. Trigonometric roundoff
            // from a placed Origin must not turn it into an arbitrary twist.
            horizontal<=1e-12?0.0:std::atan2(-y_axis.x, y_axis.y) * degrees_per_radian};
    } else {
        z_axis = placement_vec_normalized(*top_direction);
        if (placement_vec_is_zero(z_axis)) return std::nullopt;
        constexpr double degrees_per_radian = 180.0 / std::numbers::pi;
        const double horizontal = std::hypot(z_axis.x, z_axis.z);
        return zima::kernel::Vec3{
            std::atan2(-z_axis.y, horizontal) * degrees_per_radian,
            horizontal<=1e-12?0.0:std::atan2(z_axis.x, z_axis.z) * degrees_per_radian,
            0.0};
    }
    return placement_euler_degrees_from_rotation_matrix(
        placement_rotation_matrix_from_columns(x_axis, y_axis, z_axis));
}

// Composes the FRONT/TOP base frame (when present) with the manual
// rotation_offset_* correction, matching `_rotation_with_local_offset`.
zima::kernel::Vec3 placement_compose_orientation_degrees(
    const std::optional<zima::kernel::Vec3>& front_direction,
    const std::optional<zima::kernel::Vec3>& top_direction,
    const zima::kernel::Vec3& manual_offset_degrees) {
    const auto base = placement_frame_base_rotation_degrees(
        front_direction, top_direction);
    if (!base) return manual_offset_degrees;
    const auto combined = placement_rotation_matrix_multiply(
        placement_rotation_matrix_from_euler_degrees(*base),
        placement_rotation_matrix_from_euler_degrees(manual_offset_degrees));
    return placement_euler_degrees_from_rotation_matrix(combined);
}

zima::kernel::Vec3 placement_apply_view_orientation_degrees(
    const zima::kernel::Vec3& base_degrees, bool back, int quarter_turns,
    const zima::kernel::Vec3& correction_degrees, int back_rotation_axis = 0,
    int quarter_rotation_axis = 2) {
    auto combined = placement_rotation_matrix_from_euler_degrees(base_degrees);
    if (back) {
        const zima::kernel::Vec3 flip = back_rotation_axis == 1
            ? zima::kernel::Vec3{0.0, 180.0, 0.0}
            : zima::kernel::Vec3{180.0, 0.0, 0.0};
        combined = placement_rotation_matrix_multiply(combined,
            placement_rotation_matrix_from_euler_degrees(flip));
    }
    const int normalized_turns = ((quarter_turns % 4) + 4) % 4;
    if (normalized_turns != 0) {
        const double degrees = normalized_turns * 90.0;
        const zima::kernel::Vec3 quarter_turn = quarter_rotation_axis == 0
            ? zima::kernel::Vec3{degrees, 0.0, 0.0}
            : quarter_rotation_axis == 1
                ? zima::kernel::Vec3{0.0, degrees, 0.0}
                : zima::kernel::Vec3{0.0, 0.0, degrees};
        combined = placement_rotation_matrix_multiply(combined,
            placement_rotation_matrix_from_euler_degrees(quarter_turn));
    }
    combined = placement_rotation_matrix_multiply(combined,
        placement_rotation_matrix_from_euler_degrees(correction_degrees));
    return placement_euler_degrees_from_rotation_matrix(combined);
}

zima::kernel::Vec3 placement_transform_point(
    const PlacementRotationMatrix& rotation,
    const zima::kernel::Vec3& translation, const zima::kernel::Vec3& point) {
    return {rotation[0][0] * point.x + rotation[0][1] * point.y +
                rotation[0][2] * point.z + translation.x,
            rotation[1][0] * point.x + rotation[1][1] * point.y +
                rotation[1][2] * point.z + translation.y,
            rotation[2][0] * point.x + rotation[2][1] * point.y +
                rotation[2][2] * point.z + translation.z};
}

zima::kernel::Vec3 placement_transform_direction(
    const PlacementRotationMatrix& rotation, const zima::kernel::Vec3& direction) {
    return {rotation[0][0] * direction.x + rotation[0][1] * direction.y +
                rotation[0][2] * direction.z,
            rotation[1][0] * direction.x + rotation[1][1] * direction.y +
                rotation[1][2] * direction.z,
            rotation[2][0] * direction.x + rotation[2][1] * direction.y +
                rotation[2][2] * direction.z};
}

zima::kernel::Vec3 placement_reference_manual_rotation_degrees(
    bool fully_constrained,
    const std::optional<zima::kernel::Vec3>& front_direction,
    const std::optional<zima::kernel::Vec3>& top_direction,
    const zima::kernel::Vec3& absolute_degrees,
    const zima::kernel::Vec3& correction_degrees) {
    if (fully_constrained || (front_direction && top_direction))
        return correction_degrees;
    if (front_direction) {
        // FRONT is local Y: only rotation about local Y remains absolute.
        return {correction_degrees.x, absolute_degrees.y,
            correction_degrees.z};
    }
    if (top_direction) {
        // TOP is local Z: only rotation about local Z remains absolute.
        return {correction_degrees.x, correction_degrees.y,
            absolute_degrees.z};
    }
    return absolute_degrees;
}

zima::kernel::Vec3 placement_inverse_transform_point(
    const PlacementRotationMatrix& rotation,
    const zima::kernel::Vec3& translation, const zima::kernel::Vec3& point) {
    const zima::kernel::Vec3 shifted{
        point.x - translation.x, point.y - translation.y,
        point.z - translation.z};
    // A rigid rotation's inverse is its transpose.
    return {rotation[0][0] * shifted.x + rotation[1][0] * shifted.y +
                rotation[2][0] * shifted.z,
            rotation[0][1] * shifted.x + rotation[1][1] * shifted.y +
                rotation[2][1] * shifted.z,
            rotation[0][2] * shifted.x + rotation[1][2] * shifted.y +
                rotation[2][2] * shifted.z};
}

zima::kernel::Vec3 placement_inverse_transform_direction(
    const PlacementRotationMatrix& rotation,
    const zima::kernel::Vec3& direction) {
    return {rotation[0][0] * direction.x + rotation[1][0] * direction.y +
                rotation[2][0] * direction.z,
            rotation[0][1] * direction.x + rotation[1][1] * direction.y +
                rotation[2][1] * direction.z,
            rotation[0][2] * direction.x + rotation[1][2] * direction.y +
                rotation[2][2] * direction.z};
}

zima::kernel::ViewerReferenceGeometry transform_reference_geometry(
    zima::kernel::ViewerReferenceGeometry geometry,
    const zima::kernel::Vec3& origin, const zima::kernel::Vec3& rotation_degrees,
    bool to_local = true) {
    const auto rotation =
        placement_rotation_matrix_from_euler_degrees(rotation_degrees);
    const auto point = [&](const zima::kernel::Vec3& value) {
        return to_local ? placement_inverse_transform_point(rotation, origin, value)
            : placement_transform_point(rotation, origin, value);
    };
    const auto direction = [&](const zima::kernel::Vec3& value) {
        return to_local ? placement_inverse_transform_direction(rotation, value)
            : placement_transform_direction(rotation, value);
    };
    // Each invocation has one exact transform. Keep original surfaces alive
    // while sharing their transformed analytic data across repeated triangles.
    std::unordered_map<const zima::kernel::SurfaceGeometry*,std::pair<
        std::shared_ptr<const zima::kernel::SurfaceGeometry>,
        std::shared_ptr<const zima::kernel::SurfaceGeometry>>> placed_surfaces;
    kernel::ExactSurfaceTransformCache exact_surfaces;
    const auto face = [&](auto& reference) {
        exact_surfaces.apply(reference.exact_surface,point,direction);
        if(reference.contour_surface) {
            const auto original=reference.contour_surface;
            if(const auto cached=placed_surfaces.find(original.get());cached!=placed_surfaces.end())reference.contour_surface=cached->second.second;
            else {
                auto surface=std::make_shared<zima::kernel::SurfaceGeometry>(*original);
                surface->origin=point(surface->origin);surface->axis=direction(surface->axis);surface->radial=direction(surface->radial);
                reference.contour_surface=surface;placed_surfaces.emplace(original.get(),std::make_pair(original,std::move(surface)));
            }
        }
        if (!reference.surface) return;
        const auto original=reference.surface;
        if(const auto cached=placed_surfaces.find(original.get());cached!=placed_surfaces.end()) {
            reference.surface=cached->second.second;return;
        }
        auto surface = std::make_shared<zima::kernel::SurfaceGeometry>(*reference.surface);
        surface->origin = point(surface->origin);
        surface->axis = direction(surface->axis);
        surface->radial = direction(surface->radial);
        reference.surface = surface;
        placed_surfaces.emplace(original.get(),std::make_pair(original,std::move(surface)));
    };
    for (auto& reference : geometry.triangle_references) face(reference);
    for (auto& value : geometry.vertices) value = point(value);
    for (auto& edge : geometry.edges) {
        if(edge.annotation)kernel::transform_annotation(*edge.annotation,point);
        for (auto& reference : edge.edge_treatment_side_references) face(reference);
        for (auto& value : edge.points) value = point(value);
        if (edge.exact_spline) for (auto& value : edge.exact_spline->poles) value = point(value);
        for (auto& side : edge.edge_treatment_side_directions) {
            for (auto& value : side) value = direction(value);
        }
    }
    for (auto& value : geometry.points) value.position = point(value.position);
    for (auto& value : geometry.axes) {
        value.point = point(value.point);
        value.direction = direction(value.direction);
    }
    return geometry;
}

zima::kernel::ViewerMesh body_placed_mesh(zima::kernel::ViewerMesh mesh,
    const zima::document::BodyPlacement& scope) {
    zima::kernel::ViewerReferenceGeometry display{
        std::move(mesh.vertices), std::move(mesh.triangles), std::move(mesh.triangle_references),
        std::move(mesh.edges), std::move(mesh.points), std::move(mesh.axes)};
    display = transform_reference_geometry(std::move(display), scope.translation(), scope.rotation_degrees(), false);
    mesh.vertices = std::move(display.vertices);
    mesh.triangles = std::move(display.triangles);
    mesh.triangle_references = std::move(display.triangle_references);
    mesh.edges = std::move(display.edges);
    mesh.points = std::move(display.points);
    mesh.axes = std::move(display.axes);
    mesh.original_references = transform_reference_geometry(std::move(mesh.original_references),
        scope.translation(), scope.rotation_degrees(), false);
    const auto rotation = placement_rotation_matrix_from_euler_degrees(scope.rotation_degrees());
    const auto point = [&](auto& value) { value = placement_transform_point(rotation, scope.translation(), value); };
    for(auto& [key,frame]:mesh.annotation_frames){point(frame.origin);for(auto& axis:frame.axes)axis=placement_transform_direction(rotation,axis);}
    for (auto& dimension : mesh.dimensions) {
        point(dimension.witness_first); point(dimension.witness_second);
        point(dimension.line_first); point(dimension.line_second);
        dimension.plane_normal = placement_transform_direction(rotation, dimension.plane_normal);
        if(dimension.measurement_direction)dimension.measurement_direction=placement_transform_direction(rotation,*dimension.measurement_direction);
        if (dimension.label_position) point(*dimension.label_position);
    }
    for (auto& marker : mesh.constraint_markers) point(marker.position);
    for(auto& image:mesh.images) {
        for(auto& corner:image.corners)point(corner);
        for(auto& vertex:image.surface_vertices)point(vertex);
    }
    return mesh;
}

void append_body_mesh(zima::kernel::ViewerMesh& target, zima::kernel::ViewerMesh source) {
    target.images.insert(target.images.end(),std::make_move_iterator(source.images.begin()),std::make_move_iterator(source.images.end()));
    const auto offset = static_cast<std::uint32_t>(target.vertices.size());
    target.vertices.insert(target.vertices.end(), source.vertices.begin(), source.vertices.end());
    for (const auto index : source.triangles) target.triangles.push_back(offset + index);
    target.triangle_references.insert(target.triangle_references.end(), source.triangle_references.begin(), source.triangle_references.end());
    target.edges.insert(target.edges.end(), source.edges.begin(), source.edges.end());
    target.points.insert(target.points.end(), source.points.begin(), source.points.end());
    target.axes.insert(target.axes.end(), source.axes.begin(), source.axes.end());
    target.dimensions.insert(target.dimensions.end(), source.dimensions.begin(), source.dimensions.end());
    target.constraint_markers.insert(target.constraint_markers.end(), source.constraint_markers.begin(), source.constraint_markers.end());
    append_reference_geometry(target.original_references, source.original_references);
}

// Applies a container's resolved placement (rotation about the world origin
// followed by translation) to a sketch-built profile loop, in place. This is
// how a Sketch profile -- always built in the source Sketch's own plane --
// is carried along by the owning Extrusion/Revolution container's origin
// and FRONT/TOP orientation, without the Sketch itself moving.
void placement_transform_profile_loop(
    zima::kernel::ExtrusionRequest::ProfileLoop& profile_variant,
    const PlacementRotationMatrix& rotation, const zima::kernel::Vec3& translation) {
    std::visit([&](auto& profile) {
        using Profile = std::decay_t<decltype(profile)>;
        if constexpr (std::is_same_v<Profile,
                          zima::kernel::ExtrusionRequest::PolygonProfile>) {
            for (auto& point : profile.vertices) {
                point = placement_transform_point(rotation, translation, point);
            }
        } else if constexpr (std::is_same_v<Profile,
                                 zima::kernel::ExtrusionRequest::CircleProfile>) {
            profile.center = placement_transform_point(
                rotation, translation, profile.center);
        } else if constexpr (std::is_same_v<Profile,
                                 zima::kernel::ExtrusionRequest::EllipseProfile>) {
            profile.center = placement_transform_point(
                rotation, translation, profile.center);
            profile.major_axis_direction = placement_transform_direction(
                rotation, profile.major_axis_direction);
        } else {
            for (auto& curve : profile.curves) {
                std::visit([&](auto& exact_curve) {
                    using Curve = std::decay_t<decltype(exact_curve)>;
                    exact_curve.start = placement_transform_point(
                        rotation, translation, exact_curve.start);
                    exact_curve.end = placement_transform_point(
                        rotation, translation, exact_curve.end);
                    if constexpr (std::is_same_v<Curve,
                                      zima::kernel::ExtrusionRequest::ArcCurve>) {
                        exact_curve.middle = placement_transform_point(
                            rotation, translation, exact_curve.middle);
                    }
                    if constexpr (std::is_same_v<Curve,
                                      zima::kernel::ExtrusionRequest::EllipticalArcCurve>) {
                        exact_curve.center = placement_transform_point(
                            rotation, translation, exact_curve.center);
                        exact_curve.major_axis_direction =
                            placement_transform_direction(
                                rotation, exact_curve.major_axis_direction);
                    }
                    if constexpr (std::is_same_v<Curve,
                                      zima::kernel::ExtrusionRequest::BSplineCurve>) {
                        for (auto& point : exact_curve.control_points) {
                            point = placement_transform_point(
                                rotation, translation, point);
                        }
                    }
                }, curve);
            }
        }
    }, profile_variant);
}

bool placement_is_identity(const Placement& placement) {
    return placement.x == 0.0 && placement.y == 0.0 && placement.z == 0.0 &&
        placement.rotation_x == 0.0 && placement.rotation_y == 0.0 &&
        placement.rotation_z == 0.0;
}

// Composes the owning container's resolved placement with an
// Extrusion built (by extrusion_request()) directly in its source Sketch's
// own plane. The target plane/surface fields are left untouched: they
// reference already-absolute geometry captured from prior history or an
// external datum plane, independent of this container's own placement.
void apply_container_placement(
    zima::kernel::ExtrusionRequest& request, const Placement& placement) {
    if (placement_is_identity(placement)) return;
    const auto rotation = placement_rotation_matrix_from_euler_degrees(
        {placement.rotation_x, placement.rotation_y, placement.rotation_z});
    const zima::kernel::Vec3 translation{placement.x, placement.y, placement.z};
    placement_transform_profile_loop(request.outer_profile, rotation, translation);
    for (auto& profile : request.inner_profiles) {
        placement_transform_profile_loop(profile, rotation, translation);
    }
    for (auto& region : request.additional_profile_regions) {
        placement_transform_profile_loop(region.outer_profile, rotation, translation);
        for (auto& profile : region.inner_profiles) {
            placement_transform_profile_loop(profile, rotation, translation);
        }
    }
    request.direction = placement_transform_direction(rotation, request.direction);
}

// Same composition as above, for a Revolution built directly in its source
// Sketch's own plane and about its own local axis.
void apply_container_placement(
    zima::kernel::RevolutionRequest& request, const Placement& placement) {
    if (placement_is_identity(placement)) return;
    const auto rotation = placement_rotation_matrix_from_euler_degrees(
        {placement.rotation_x, placement.rotation_y, placement.rotation_z});
    const zima::kernel::Vec3 translation{placement.x, placement.y, placement.z};
    placement_transform_profile_loop(request.outer_profile, rotation, translation);
    for (auto& profile : request.inner_profiles) {
        placement_transform_profile_loop(profile, rotation, translation);
    }
    for (auto& region : request.additional_profile_regions) {
        placement_transform_profile_loop(region.outer_profile, rotation, translation);
        for (auto& profile : region.inner_profiles) {
            placement_transform_profile_loop(profile, rotation, translation);
        }
    }
    request.profile_normal = placement_transform_direction(
        rotation, request.profile_normal);
    request.axis_point = placement_transform_point(
        rotation, translation, request.axis_point);
    request.axis_direction = placement_transform_direction(
        rotation, request.axis_direction);
}

template <typename Reference>
bool placement_reference_matches(
    const Reference& reference, const ConstructionReference& expected) {
    return reference.instance_path == expected.instance_path &&
        reference.owner_id == expected.owner_id &&
        reference.semantic_key == expected.semantic_key;
}


std::optional<zima::kernel::Vec3> placement_reference_point(
    const ConstructionReference& reference,
    const zima::kernel::ViewerReferenceGeometry& geometry) {
    const auto found = std::find_if(geometry.points.begin(), geometry.points.end(),
        [&](const auto& candidate) {
            return placement_reference_matches(candidate.reference, reference);
        });
    if (found != geometry.points.end()) return found->position;
    if(const auto midpoint=kernel::find_edge_midpoint(geometry,reference))return midpoint->position;
    return std::nullopt;
}

struct PlacementReferenceAxis {
    zima::kernel::Vec3 point;
    zima::kernel::Vec3 direction;
};

bool placement_uses_secondary_direction(const ConstructionReference& reference,
        bool front_assigned) {
    return front_assigned && reference.orientation_only &&
        (reference.orientation_role == "direction" || reference.orientation_role == "top" ||
         reference.orientation_role == "bottom" || reference.orientation_role == "left" ||
         reference.orientation_role == "right");
}

std::optional<PlacementReferenceAxis> placement_straight_direction(
        const std::vector<zima::kernel::Vec3>& points) {
    if (points.size() < 2) return std::nullopt;
    const auto& first = points.front();
    const auto& last = points.back();
    auto direction = placement_vec_normalized({last.x-first.x,last.y-first.y,last.z-first.z});
    if (placement_vec_is_zero(direction)) return std::nullopt;
    double previous = 0;
    for (const auto& point : points) {
        const zima::kernel::Vec3 delta{point.x-first.x,point.y-first.y,point.z-first.z};
        const auto deviation = placement_vec_cross(delta,direction);
        const double along = placement_vec_dot(delta,direction);
        if (std::hypot(deviation.x,deviation.y,deviation.z)>1e-7 || along<previous-1e-7)
            return std::nullopt;
        previous = along;
    }
    return PlacementReferenceAxis{first,direction};
}

zima::kernel::Vec3 placement_vec_add(zima::kernel::Vec3 a,zima::kernel::Vec3 b) {
    return {a.x+b.x,a.y+b.y,a.z+b.z};
}
zima::kernel::Vec3 placement_vec_scale(zima::kernel::Vec3 a,double scale) {
    return {a.x*scale,a.y*scale,a.z*scale};
}

std::optional<PlacementReferenceAxis> placement_reference_axis(
    const ConstructionReference& reference,
    const zima::kernel::ViewerReferenceGeometry& geometry,
    const zima::kernel::Vec3& origin = {}, bool secondary_direction = false) {
    if (reference.semantic_key.starts_with(kernel::placement_route_prefix)) {
        const auto route=kernel::placement_route_pieces(geometry.edges,reference.owner_id,
            reference.semantic_key,reference.instance_path);
        std::optional<PlacementReferenceAxis> tangent;
        for (const auto& piece:route) {
            const auto projection=piece.project(origin);
            if (projection.squared_distance>1e-12 || !projection.unique_tangent) continue;
            const auto direction=placement_vec_normalized(projection.tangent);
            if (tangent && placement_vec_dot(direction,tangent->direction)<1.-1e-6) return {};
            tangent=PlacementReferenceAxis{projection.point,direction};
        }
        return tangent;
    }
    if(reference.use_axis) {
        const auto* surface=placement_surface(reference,geometry);
        if(!surface || !placement_surface_has_axis(*surface))return std::nullopt;
        const double middle=(surface->axial_min+surface->axial_max)*0.5;
        return PlacementReferenceAxis{placement_vec_add(surface->origin,
            placement_vec_scale(surface->axis,middle)),surface->axis};
    }
    const auto found = std::find_if(geometry.axes.begin(), geometry.axes.end(),
        [&](const auto& candidate) {
            return placement_reference_matches(candidate.reference, reference);
        });
    if (found != geometry.axes.end()) return PlacementReferenceAxis{found->point, found->direction};
    const auto edge = std::find_if(geometry.edges.begin(), geometry.edges.end(),
        [&](const auto& candidate) {
            return placement_reference_matches(candidate.reference, reference);
        });
    if (edge == geometry.edges.end() || edge->points.size() < 2) return std::nullopt;
    if (edge->exact_spline) {
        // Once FRONT is fixed, a straight edge determines only the remaining
        // roll. Its constant direction does not depend on where the edge lies.
        // Curved references still need a unique tangent at the anchored origin.
        if (secondary_direction)
            if (const auto straight=placement_straight_direction(edge->exact_spline->poles))
                return straight;
        const auto projected=zima::kernel::project_bspline(*edge->exact_spline,origin);
        if ((!reference.perpendicular_distance && projected.squared_distance>1e-12) || !projected.unique_tangent) return std::nullopt;
        return PlacementReferenceAxis{projected.point,placement_vec_normalized(projected.tangent)};
    }
    return placement_straight_direction(edge->points);
}

struct PlacementReferencePlane {
    zima::kernel::Vec3 point;
    zima::kernel::Vec3 normal;
    zima::kernel::Vec3 front;
    zima::kernel::Vec3 top;
};

std::optional<PlacementReferencePlane> placement_reference_plane(
    const ConstructionReference& reference,
    const zima::kernel::ViewerReferenceGeometry& geometry,
    const zima::kernel::Vec3& at = {}) {
    if(reference.use_axis)return std::nullopt;
    if(const auto* surface=placement_surface(reference,geometry)) {
        const auto projected=project_placement_surface(*surface,at);
        if(!projected)return std::nullopt;
        const auto tangent=surface->kind==zima::kernel::SurfaceGeometry::Kind::Plane
            ? surface->radial:placement_vec_normalized(placement_vec_cross(surface->axis,projected->normal));
        return PlacementReferencePlane{projected->point,projected->normal,
            tangent,placement_vec_cross(projected->normal,tangent)};
    }
    if(placement_exact::is_surface(reference,geometry))return std::nullopt;
    for (std::size_t index = 0; index < geometry.triangle_references.size(); ++index) {
        if (!placement_reference_matches(geometry.triangle_references[index], reference)) continue;
        const auto& a = geometry.vertices[geometry.triangles[index * 3]];
        const auto& b = geometry.vertices[geometry.triangles[index * 3 + 1]];
        const auto& c = geometry.vertices[geometry.triangles[index * 3 + 2]];
        const zima::kernel::Vec3 front_delta{
            b.x - a.x, b.y - a.y, b.z - a.z};
        const zima::kernel::Vec3 top_delta{
            c.x - b.x, c.y - b.y, c.z - b.z};
        if (placement_vec_is_zero(front_delta) || placement_vec_is_zero(top_delta)) {
            return std::nullopt;
        }
        const auto front = placement_vec_normalized(front_delta);
        const auto top = placement_vec_normalized(top_delta);
        zima::kernel::Vec3 normal{
            front.y * top.z - front.z * top.y,
            front.z * top.x - front.x * top.z,
            front.x * top.y - front.y * top.x};
        if (placement_vec_is_zero(normal)) return std::nullopt;
        normal = placement_vec_normalized(normal);
        // Datum planes without analytic packets remain supported. A curved
        // face without an exact packet must never masquerade as one triangle.
        for(std::size_t other=0;other<geometry.triangle_references.size();++other) {
            if(!placement_reference_matches(geometry.triangle_references[other],reference))continue;
            for(int corner=0;corner<3;++corner) {
                const auto& p=geometry.vertices[geometry.triangles[other*3+corner]];
                if(std::abs(placement_vec_dot(placement_vec_sub(p,a),normal))>1e-7)
                    return std::nullopt;
            }
        }
        return PlacementReferencePlane{a, normal, front, top};
    }
    return std::nullopt;
}

bool construction_reference_is_planar_face(
    const ConstructionReference& reference,
    const zima::kernel::ViewerReferenceGeometry& geometry) {
    if(reference.use_axis)return false;
    if(const auto* surface=placement_surface(reference,geometry))
        return surface->kind==zima::kernel::SurfaceGeometry::Kind::Plane;
    if (construction_reference_is_plane_like(reference)) {
        return true;
    }
    const auto resolved = placement_reference_plane(reference, geometry);
    if (!resolved) return false;
    bool matched_triangle = false;
    for (std::size_t index = 0; index < geometry.triangle_references.size(); ++index) {
        if (!placement_reference_matches(geometry.triangle_references[index], reference)) {
            continue;
        }
        matched_triangle = true;
        for (int corner = 0; corner < 3; ++corner) {
            const auto& vertex = geometry.vertices[geometry.triangles[index * 3 + corner]];
            const zima::kernel::Vec3 point{vertex.x, vertex.y, vertex.z};
            const auto delta = placement_vec_sub(point, resolved->point);
            if (std::abs(placement_vec_dot(delta, resolved->normal)) > 1.0e-7) {
                return false;
            }
        }
        const auto& a = geometry.vertices[geometry.triangles[index * 3]];
        const auto& b = geometry.vertices[geometry.triangles[index * 3 + 1]];
        const auto& c = geometry.vertices[geometry.triangles[index * 3 + 2]];
        const auto triangle_normal = placement_vec_normalized(placement_vec_cross(
            {b.x - a.x, b.y - a.y, b.z - a.z},
            {c.x - a.x, c.y - a.y, c.z - a.z}));
        if (placement_vec_is_zero(triangle_normal)) return false;
        if (std::abs(placement_vec_dot(triangle_normal, resolved->normal)) <
            1.0 - 1.0e-7) {
            return false;
        }
    }
    return matched_triangle;
}

#include "placement_perpendicular_distance.inc"

const ConstructionReference* placement_angle_cylinder_source(
        const std::vector<std::reference_wrapper<const ConstructionReference>>& references,
        const kernel::ViewerReferenceGeometry& geometry) {
    const ConstructionReference* cylinder{};
    for (const auto& item:references) {
        const auto& ref=item.get();
        if (ref.orientation_only || ref.use_angle) continue;
        const auto* candidate=placement_surface(ref,geometry);
        const bool axis=std::ranges::any_of(geometry.axes,[&](const auto& a){return placement_reference_matches(a.reference,ref);});
        if ((!candidate || !placement_surface_has_axis(*candidate)) && !axis) continue;
        if (cylinder) return {}; // No implicit choice between different axes.
        cylinder=&ref;
    }
    return cylinder;
}

std::optional<CylindricalAngleFrame> placement_angle_frame(
        const ConstructionReference& angle,
        const std::vector<std::reference_wrapper<const ConstructionReference>>& references,
        const kernel::ViewerReferenceGeometry& geometry) {
    if (angle.use_axis || angle.orientation_only || angle.orientation_drives_rotation ||
        angle.station_mode!=PlacementStationMode::None || !angle.supports_offset ||
        !std::isfinite(angle.offset) || !construction_reference_is_planar_face(angle,geometry)) return {};
    const auto plane=placement_reference_plane(angle,geometry);
    if (!plane) return {};
    const auto* cylinder=placement_angle_cylinder_source(references,geometry);
    if (!cylinder || !std::isfinite(cylinder->offset)) return {};
    const auto* surface=placement_surface(*cylinder,geometry);
    const bool on_axis=cylinder->use_axis || !surface;
    const auto source_axis=on_axis?placement_reference_axis(*cylinder,geometry):std::optional<PlacementReferenceAxis>{};
    if(on_axis && (!source_axis || cylinder->offset!=0.))return {};
    const double slope=!on_axis&&surface->kind==kernel::SurfaceGeometry::Kind::Cone?std::tan(surface->semi_angle):0.;
    const double radius=on_axis?0.:surface->radius+(surface->reversed?-cylinder->offset:cylinder->offset)*std::hypot(1.,slope);
    if (!std::isfinite(slope)||!std::isfinite(radius)||(!on_axis&&slope==0.&&!(radius>1e-9))) return {};
    const auto axis=placement_vec_normalized(on_axis?source_axis->direction:surface->axis);
    if(placement_vec_is_zero(axis))return {};
    auto normal=placement_vec_scale(plane->normal,angle.flip?-1.:1.);
    auto zero=placement_vec_sub(normal,placement_vec_scale(axis,placement_vec_dot(normal,axis)));
    if (std::hypot(zero.x,zero.y,zero.z)<=1e-9) return {};
    zero=placement_vec_normalized(zero);
    const auto tangent=placement_vec_cross(axis,zero);
    const double radians=std::remainder(angle.offset,360.)*std::numbers::pi/180.;
    const auto radial=placement_vec_add(placement_vec_scale(zero,std::cos(radians)),
        placement_vec_scale(tangent,std::sin(radians)));
    return CylindricalAngleFrame{on_axis?source_axis->point:surface->origin,axis,zero,radial,radius,cylinder,slope,on_axis};
}

// Solves the origin from an arbitrary set of point/axis/plane position
// references using the same weighted least-squares projection as
// ConstructionDefinition::PointReference, so a container can be positioned
// by more than one reference (e.g. a point plus a plane offset).
struct PlacementPointStation {
    const ConstructionReference* reference{};
    zima::kernel::Vec3 direction;
};

std::optional<PlacementPointStation> placement_point_station(
        const std::vector<std::reference_wrapper<const ConstructionReference>>& positional,
        const zima::kernel::ViewerReferenceGeometry& geometry) {
    // Ordered Edge -> containing Plane -> Point is a station along the edge.
    // A Point entered first remains an ordinary coincident origin anchor.
    if(positional.size()!=3)return std::nullopt;
    const auto& first=positional[0].get();const auto& plane_ref=positional[1].get();
    if(first.perpendicular_distance || plane_ref.perpendicular_distance)return std::nullopt;
    const auto& point=positional[2].get();
    if(!placement_reference_point(point,geometry))return std::nullopt;
    const auto edge=std::ranges::find_if(geometry.edges,[&](const auto& e){return placement_reference_matches(e.reference,first);});
    if(edge==geometry.edges.end())return std::nullopt;
    const auto axis=placement_straight_direction(edge->exact_spline?edge->exact_spline->poles:edge->points);
    const auto plane=placement_reference_plane(plane_ref,geometry);
    if(!axis||!plane||!construction_reference_is_planar_face(plane_ref,geometry))return std::nullopt;
    if(std::abs(placement_vec_dot(axis->direction,plane->normal))>1e-7 ||
        std::abs(placement_vec_dot(placement_vec_sub(axis->point,plane->point),plane->normal)-plane_ref.offset)>1e-7)
        return std::nullopt;
    return PlacementPointStation{&point,axis->direction};
}

bool placement_solve_position_step(
    const std::vector<std::reference_wrapper<const ConstructionReference>>&
        placement_references,
    const zima::kernel::ViewerReferenceGeometry& geometry,
    zima::kernel::Vec3& origin,const PlacementEquations& additional = {}) {
    if (placement_references.empty() && additional.empty()) return true;
    PlacementEquations equations=additional;
    std::vector<zima::kernel::BSplineGeometry> curves;
    const auto station=placement_point_station(placement_references,geometry);
    const auto add_axis_equations = [&](const PlacementReferenceAxis& value) {
        const auto seed = std::abs(value.direction.x) < 0.8
            ? zima::kernel::Vec3{1.0, 0.0, 0.0}
            : zima::kernel::Vec3{0.0, 1.0, 0.0};
        const auto first = placement_vec_normalized(
            placement_vec_cross(value.direction, seed));
        const auto second = placement_vec_normalized(
            placement_vec_cross(value.direction, first));
        equations.push_back({first, placement_vec_dot(first, value.point)});
        equations.push_back({second, placement_vec_dot(second, value.point)});
    };
    std::optional<CylindricalAngleFrame> angular;
    for (const auto& item:placement_references) if (item.get().use_angle) {
        if (angular) return false;
        angular=placement_angle_frame(item.get(),placement_references,geometry);
        if (!angular) return false;
        // A directed angle selects one exact generator of a cylinder/cone.
        // Normal offsets shift the cone's radius by offset/cos(semi_angle).
        add_axis_equations({placement_vec_add(angular->axis_origin,
            placement_vec_scale(angular->radial,angular->radius)),placement_vec_normalized(
                placement_vec_add(angular->axis,placement_vec_scale(angular->radial,angular->slope)))});
    }
    for (const auto& wrapped : placement_references) {
        const auto& reference = wrapped.get();
        if (reference.use_angle || (angular && angular->cylinder==&reference)) continue;
        if(reference.use_axis) {
            const auto axis=placement_reference_axis(reference,geometry);
            if(!axis || reference.offset!=0)return false;
            add_axis_equations(*axis);continue;
        }
        const auto curve=std::ranges::find_if(geometry.edges,[&](const auto& e){
            return e.exact_spline && placement_reference_matches(e.reference,reference);});
        if (curve!=geometry.edges.end()) {
            curves.push_back(*curve->exact_spline);
        } else if (const auto resolved = placement_reference_point(reference, geometry)) {
            if(station && station->reference==&reference) {
                equations.push_back({station->direction,placement_vec_dot(station->direction,*resolved)});
                continue;
            }
            equations.push_back({{1.0, 0.0, 0.0}, resolved->x});
            equations.push_back({{0.0, 1.0, 0.0}, resolved->y});
            equations.push_back({{0.0, 0.0, 1.0}, resolved->z});
        } else if (const auto resolved = placement_reference_axis(reference, geometry)) {
            add_axis_equations(*resolved);
        } else if (const auto resolved = placement_reference_plane(reference, geometry, origin)) {
            equations.push_back({resolved->normal,
                placement_vec_dot(resolved->normal, resolved->point) +
                    reference.offset});
        } else {
            return false;
        }
    }
    if (!curves.empty()) return zima::kernel::solve_curve_constraints(curves,equations,origin);
    if (equations.empty()) return false;
    // Project onto an orthonormal basis of the constraint row space.
    // The old weighted normal equations (weight 1e10) amplified rounding
    // into tangential motion on oblique planes on every regeneration.
    // Null-space coordinates must remain exactly those of the input origin.
    std::vector<std::pair<zima::kernel::Vec3,double>> basis;
    for (const auto& [normal,rhs] : equations) {
        auto row=normal;
        double target=rhs;
        for(int pass=0;pass<2;++pass) for(const auto& [axis,value]:basis) {
            const double factor=placement_vec_dot(row,axis);
            row={row.x-factor*axis.x,row.y-factor*axis.y,row.z-factor*axis.z};
            target-=factor*value;
        }
        const double length=std::hypot(std::hypot(row.x,row.y),row.z);
        if(length<=1e-10) {
            if(std::abs(target)>1e-5)return false;
            continue;
        }
        basis.push_back({{row.x/length,row.y/length,row.z/length},target/length});
    }
    auto solved=origin;
    for(const auto& [axis,target]:basis) {
        const double current=placement_vec_dot(axis,origin);
        const double delta=target-current;
        // Preserve already satisfied coordinates bit-for-bit. This also
        // prevents roundoff-only changes from invalidating persisted caches.
        const double tolerance=64*std::numeric_limits<double>::epsilon()*
            std::max({1.0,std::abs(target),std::abs(current),
                std::abs(origin.x),std::abs(origin.y),std::abs(origin.z)});
        if(std::abs(delta)<=tolerance)continue;
        solved={solved.x+delta*axis.x,solved.y+delta*axis.y,solved.z+delta*axis.z};
    }
    const bool consistent = std::all_of(equations.begin(), equations.end(),
        [&](const auto& equation) {
            const auto& [normal, rhs] = equation;
            return std::abs(placement_vec_dot(normal, solved) - rhs) <= 1.0e-5;
        });
    if (!consistent) return false;
    if (angular && angular->slope!=0.) {
        const double station=placement_vec_dot(placement_vec_sub(solved,angular->axis_origin),angular->axis);
        if (!(angular->radius+station*angular->slope>1e-9))return false;
        const auto* surface=placement_surface(*angular->cylinder,geometry);
        if(!surface||!project_placement_surface(*surface,solved))return false;
    }
    origin = solved;
    return true;
}

#include "placement_branches.inc"
#include "placement_exact_constraints.inc"

bool placement_solve_position(
    const std::vector<std::reference_wrapper<const ConstructionReference>>& references,
    const zima::kernel::ViewerReferenceGeometry& geometry,zima::kernel::Vec3& origin,
    const PlacementEquations& additional = {}) {
    if(std::ranges::any_of(references,[](const auto& r){return r.get().perpendicular_distance.has_value();}))
        return additional.empty() && placement_solve_distance(references,geometry,origin);
    if (std::ranges::any_of(references,[](const auto& ref){return ref.get().use_angle;})) {
        // The angle removes the cylinder's two-root intersection ambiguity.
        // Other curved loci still require their established nonlinear solver;
        // do not mistake a tangent plane for an exact additional constraint.
        for (const auto& item:references) {
            const auto& ref=item.get();
            if (ref.station_mode!=PlacementStationMode::None) return false;
            const auto* surface=placement_surface(ref,geometry);
            if (!ref.use_axis && !ref.use_angle && surface &&
                surface->kind!=kernel::SurfaceGeometry::Kind::Plane &&
                !placement_surface_has_axis(*surface)) return false;
            if (!ref.use_axis && !surface && placement_exact::is_surface(ref,geometry) &&
                !construction_reference_is_planar_face(ref,geometry)) return false;
        }
        return placement_solve_position_step(references,geometry,origin,additional);
    }
    if (!references.empty()) {
        const auto& route=references.front().get();
        if (route.station_mode!=PlacementStationMode::None) return false;
        const bool whole=route.semantic_key.starts_with(kernel::placement_route_prefix);
        const auto station=references.size()>1 ? &references[1].get() : nullptr;
        if (whole || (station && station->station_mode!=PlacementStationMode::None)) {
            if(!additional.empty())return false;
            std::vector<kernel::PlacementRoutePiece> pieces;
            if (whole) {
                pieces=kernel::placement_route_pieces(geometry.edges,route.owner_id,route.semantic_key,route.instance_path);
            } else if (kernel::is_placement_route_member(route.semantic_key)) {
                const auto edge=std::ranges::find_if(geometry.edges,[&](const auto& value) {
                    return placement_reference_matches(value.reference,route);
                });
                if (edge!=geometry.edges.end() && kernel::has_exact_placement_route_geometry(*edge)) pieces.push_back({&*edge,false});
            }
            if (pieces.empty()) return false;
            if (station && station->station_mode!=PlacementStationMode::None) {
                if (references.size()!=2) return false;
                const auto anchor=placement_reference_point(*station,geometry);
                if (!anchor) return false;
                const auto placed=kernel::placement_route_station(pieces,*anchor,station->offset,
                    station->station_mode==PlacementStationMode::Fraction);
                if (!placed) return false;
                origin=*placed;
                return true;
            }
            std::optional<kernel::Vec3> closest;
            double distance=std::numeric_limits<double>::infinity();
            for (const auto& piece:pieces) {
                auto projected=piece.project(origin);
                if (station) {
                    auto member=route;
                    member.semantic_key=piece.edge->reference.semantic_key;
                    member.solution_branch=0;
                    member.branch_sources.clear();
                    auto local=references;
                    local.front()=std::cref(member);
                    auto candidate=projected.point;
                    if (!placement_solve_position(local,geometry,candidate)) continue;
                    projected=piece.project(candidate);
                    if (projected.squared_distance>1e-12) continue;
                }
                const auto delta=placement_vec_sub(projected.point,origin);
                const double square=placement_vec_dot(delta,delta);
                if (square<distance) {distance=square;closest=projected.point;}
            }
            if (!closest) return false;
            origin=*closest;
            return true;
        }
    }
    if(const auto mesh=placement_exact_solutions(references,geometry,origin,false,additional)) {
        if(mesh->points.empty())return false;
        const auto solved=*std::ranges::min_element(mesh->points,{},[&](auto p){return placement_exact::square(placement_exact::sub(p,origin));});
        // Preserve a validated fixed point at floating-point roundoff only.
        // Replacing it with another equally accurate representation on each
        // solve prevents exact history/fingerprint convergence. The current
        // surface, trim and equations were still evaluated above; this is not
        // cached validity and does not normalize side choices or signed zero.
        const double roundoff=64*std::numeric_limits<double>::epsilon()*
            std::max({1.,std::abs(origin.x),std::abs(origin.y),std::abs(origin.z),
                std::abs(solved.x),std::abs(solved.y),std::abs(solved.z)});
        if(placement_exact::square(placement_exact::sub(solved,origin))>roundoff*roundoff)
            origin=solved;
        return true;
    }
    if(additional.empty())if(const auto branches=placement_branches(references,geometry,origin)) {
        if(const auto selected=selected_placement_branch(*branches,origin)){origin=*selected;return true;}
        return false;
    }
    if(std::ranges::any_of(references,[](const auto& ref){return ref.get().solution_branch!=0;}))return false;
    const bool curved=std::ranges::any_of(references,[&](const auto& wrapped) {
        const auto& ref=wrapped.get();const auto* surface=placement_surface(ref,geometry);
        return !ref.use_axis&&surface&&surface->kind!=zima::kernel::SurfaceGeometry::Kind::Plane;
    });
    if(!curved)return placement_solve_position_step(references,geometry,origin,additional);
    const auto attempt=[&](zima::kernel::Vec3 candidate)->std::optional<zima::kernel::Vec3> {
    for(const auto& wrapped:references)
        if(const auto point=placement_reference_point(wrapped.get(),geometry)) {candidate=*point;break;}
    for(int iteration=0;iteration<64;++iteration) {
        if(!placement_solve_position_step(references,geometry,candidate,additional))return std::nullopt;
        bool satisfied=true;
        for(const auto& wrapped:references) {
            const auto& ref=wrapped.get();const auto* surface=placement_surface(ref,geometry);
            if(ref.use_axis||!surface)continue;
            const auto projected=project_placement_surface(*surface,candidate);
            if(!projected)return std::nullopt;
            const auto target=placement_vec_add(projected->point,placement_vec_scale(projected->normal,ref.offset));
            const auto error=placement_vec_sub(candidate,target);
            if(std::hypot(error.x,error.y,error.z)>1e-7)satisfied=false;
        }
        if(satisfied)return candidate;
    }
    return std::nullopt;
    };
    if(const auto solved=attempt(origin)){origin=*solved;return true;}
    // A seed at a symmetry extremum can have a singular tangent system even
    // when a transverse plane intersects the cylinder. Try deterministic
    // alternative angular seeds, then retain the nearest verified solution.
    std::optional<zima::kernel::Vec3> best;double best_distance=std::numeric_limits<double>::max();
    for(const auto& wrapped:references) {
        const auto& ref=wrapped.get();const auto* surface=placement_surface(ref,geometry);
        if(ref.use_axis||!surface||!placement_surface_has_axis(*surface))continue;
        const auto radial=surface->radial,tangent=placement_vec_cross(surface->axis,radial);
        const double station=placement_vec_dot(placement_vec_sub(origin,surface->origin),surface->axis);
        const double radius=std::abs(surface->radius+station*std::tan(surface->semi_angle));
        for(int i=0;i<8;++i) {
            const double angle=(i+.5)*std::numbers::pi/4;
            const auto seed=placement_vec_add(placement_vec_add(surface->origin,placement_vec_scale(surface->axis,station)),
                placement_vec_add(placement_vec_scale(radial,radius*std::cos(angle)),placement_vec_scale(tangent,radius*std::sin(angle))));
            if(const auto solved=attempt(seed)) {
                const auto d=placement_vec_sub(*solved,origin);const double distance=placement_vec_dot(d,d);
                if(distance<best_distance){best=*solved;best_distance=distance;}
            }
        }
        break;
    }
    if(best){origin=*best;return true;}
    return false;
}

bool placement_solve_distance(const PlacementReferences& refs,
        const kernel::ViewerReferenceGeometry& geometry,kernel::Vec3& origin) {
    PlacementReferences ordinary,distances;
    for(const auto& item:refs)(item.get().perpendicular_distance?distances:ordinary).push_back(item);
    auto candidate=origin;
    for(unsigned iteration=0;iteration<64;++iteration) {
        PlacementEquations equations;
        for(const auto& r:distances)
            if(!placement_distance_equations(r.get(),refs,geometry,candidate,equations))return false;
        const auto previous=candidate;
        if(!placement_solve_position(ordinary,geometry,candidate,equations))return false;
        const auto step=placement_vec_sub(candidate,previous);
        const double step_roundoff=64*std::numeric_limits<double>::epsilon()*
            std::max({1.,std::abs(candidate.x),std::abs(candidate.y),std::abs(candidate.z)});
        if(std::hypot(step.x,step.y,step.z)<=step_roundoff &&
                std::ranges::all_of(distances,[&](const auto& r){return placement_distance_satisfied(r.get(),refs,geometry,candidate);})) {
            const auto delta=placement_vec_sub(candidate,origin);
            const double roundoff=64*std::numeric_limits<double>::epsilon()*
                std::max({1.,std::abs(origin.x),std::abs(origin.y),std::abs(origin.z)});
            if(std::hypot(delta.x,delta.y,delta.z)>roundoff)origin=candidate;
            return true;
        }
        if(candidate==previous)return false;
    }
    return false;
}

bool placement_directions_independent(const zima::kernel::Vec3& a,
        const zima::kernel::Vec3& b) {
    const auto cross = placement_vec_cross(placement_vec_normalized(a), placement_vec_normalized(b));
    return std::hypot(cross.x, cross.y, cross.z) >=
        std::sin(placement_direction_limit_degrees * std::numbers::pi / 180.0);
}

void placement_assign_orientation_direction(
    const ConstructionReference& reference, zima::kernel::Vec3 direction,
    std::optional<zima::kernel::Vec3>& front,
    std::optional<zima::kernel::Vec3>& top) {
    direction = placement_vec_normalized(direction);
    if (reference.flip) direction = {-direction.x, -direction.y, -direction.z};
    const auto& role = reference.orientation_role;
    if (role == "back" || role == "bottom" || role == "right")
        direction = {-direction.x, -direction.y, -direction.z};
    const bool secondary = role == "top" || role == "bottom" || role == "left" ||
        role == "right" || (role == "direction" && front.has_value());
    if (secondary) {
        if (top || (front && !placement_directions_independent(*front, direction))) return;
        if (role == "left" || role == "right") {
            if (!front) return;
            direction = placement_vec_normalized(placement_vec_cross(direction, *front));
        }
        top = direction;
    } else if (!front) {
        front = direction;
        if (top && !placement_directions_independent(*front, *top)) top.reset();
    }
    // The first direction owns FRONT. Later positional or mirrored references
    // must never overwrite it. A nearly parallel TOP leaves the roll free.
}

struct PlacementDirections {
    std::optional<zima::kernel::Vec3> front, top;
    bool valid{true};
    bool axis_angle{};
};

std::optional<PlacementDirections> placement_axis_angle_directions(
        const std::vector<ConstructionReference>& references,
        const kernel::ViewerReferenceGeometry& geometry) {
    std::vector<std::reference_wrapper<const ConstructionReference>> positional;
    for(const auto& ref:references)if(!ref.orientation_only)positional.push_back(ref);
    for(const auto& ref:references)if(ref.use_angle) {
        const auto frame=placement_angle_frame(ref,positional,geometry);
        if(!frame || !frame->on_axis)continue;
        // Reuse the source axis's authored FRONT/TOP role, including its side.
        // The angle replaces the other direction; corrections remain composed
        // once by the ordinary frame resolver after this base is established.
        auto driver=*frame->cylinder;
        for(const auto& candidate:references)
            if(candidate.orientation_drives_rotation && placement_reference_matches(candidate,driver)) {
                driver=candidate;break;
            }
        if(driver.orientation_role=="none" || driver.orientation_role==placement_position_only_role)
            driver.orientation_role="front";
        PlacementDirections result;result.axis_angle=true;
        placement_assign_orientation_direction(driver,frame->axis,result.front,result.top);
        // Stored angles are normal-relative, displayed angles plane-relative.
        // At displayed zero the secondary direction is the plane's normal.
        const auto direction=placement_vec_cross(frame->radial,frame->axis);
        if(result.front)result.top=direction;
        else result.front=direction;
        return result;
    }
    return {};
}

PlacementDirections placement_resolve_directions(
        const std::vector<ConstructionReference>& references,
        const zima::kernel::ViewerReferenceGeometry& geometry,
        const zima::kernel::Vec3& origin, bool marked_only) {
    if(const auto angular=placement_axis_angle_directions(references,geometry))return *angular;
    PlacementDirections result;
    std::vector<const ConstructionReference*> seen;
    for (const auto& reference : references) {
        if (reference.use_angle || (marked_only && !reference.orientation_drives_rotation)) continue;
        if (std::ranges::any_of(seen, [&](const auto* prior) {
                return prior->owner_id == reference.owner_id &&
                    prior->semantic_key == reference.semantic_key &&
                    prior->instance_path == reference.instance_path;
            })) continue;
        seen.push_back(&reference);
        std::optional<zima::kernel::Vec3> direction;
        if (const auto axis = placement_reference_axis(reference, geometry, origin,
                placement_uses_secondary_direction(reference, result.front.has_value())))
            direction = axis->direction;
        else if (const auto plane = placement_contact_plane(reference, geometry, origin))
            direction = plane->normal;
        else if (reference.orientation_role == "direction")
            if (const auto point = placement_reference_point(reference, geometry))
                direction = placement_vec_sub(*point, origin);
        if (!direction || placement_vec_is_zero(*direction)) {
            result.valid = false;
            continue;
        }
        placement_assign_orientation_direction(reference, *direction, result.front, result.top);
    }
    return result;
}

struct PlacementOrderedThreePointFrame {
    zima::kernel::Vec3 origin;
    zima::kernel::Vec3 x_axis;
    zima::kernel::Vec3 y_axis;
    zima::kernel::Vec3 z_axis;
};

std::vector<const ConstructionReference*> placement_ordered_three_point_references(
        const std::vector<ConstructionReference>& references,
        const zima::kernel::ViewerReferenceGeometry& geometry) {
    std::vector<const ConstructionReference*> positional;
    std::vector<const ConstructionReference*> directions;
    for (const auto& reference : references) {
        if (!reference.orientation_only) positional.push_back(&reference);
        else if (reference.orientation_role == "direction")
            directions.push_back(&reference);
    }
    std::vector<const ConstructionReference*> result;
    if (positional.size() >= 3) {
        result.assign(positional.begin(), positional.begin() + 3);
    } else if (positional.size() == 1 && directions.size() >= 2) {
        // The shared placement picker persists the second and third point as
        // direction-only rows.  They still form the same ordered P1/P2/P3
        // definition as three positional point rows.
        result = {positional.front(), directions[0], directions[1]};
    }
    if (result.size() != 3 || std::ranges::any_of(result,
            [&](const auto* reference) {
                return !placement_reference_point(*reference, geometry);
            })) return {};
    return result;
}

std::optional<PlacementOrderedThreePointFrame>
placement_ordered_three_point_frame(
        const std::vector<ConstructionReference>& references,
        const zima::kernel::ViewerReferenceGeometry& geometry) {
    const auto ordered = placement_ordered_three_point_references(
        references, geometry);
    if (ordered.size() != 3) return std::nullopt;
    const auto first = *placement_reference_point(*ordered[0], geometry);
    const auto second = *placement_reference_point(*ordered[1], geometry);
    const auto third = *placement_reference_point(*ordered[2], geometry);
    const auto second_difference = placement_vec_sub(second, first);
    const auto third_difference = placement_vec_sub(third, first);
    if (!placement_directions_independent(second_difference, third_difference))
        return std::nullopt;
    const auto x_axis = placement_vec_normalized(second_difference);
    const auto y_axis = placement_vec_project_perpendicular(
        third_difference, x_axis);
    const auto z_axis = placement_vec_normalized(
        placement_vec_cross(x_axis, y_axis));
    if (placement_vec_is_zero(x_axis) || placement_vec_is_zero(y_axis) ||
            placement_vec_is_zero(z_axis)) return std::nullopt;
    return PlacementOrderedThreePointFrame{
        first, x_axis, y_axis, z_axis};
}

}  // namespace

bool placement_references_define_local_xy_work_plane(
        const std::vector<ConstructionReference>& references,
        const zima::kernel::ViewerReferenceGeometry& geometry) {
    if (placement_ordered_three_point_frame(references, geometry)) return true;
    std::vector<std::reference_wrapper<const ConstructionReference>> positional;
    for (const auto& reference : references)
        if (!reference.orientation_only) positional.push_back(reference);
    return placement_point_station(positional, geometry).has_value();
}

void initialize_placement_solution_branch(std::vector<ConstructionReference>& references,
        const kernel::ViewerReferenceGeometry& geometry,kernel::Vec3 seed) {
    if (std::ranges::any_of(references,[](const auto& ref){return ref.use_angle || ref.perpendicular_distance;})) return;
    std::vector<std::reference_wrapper<const ConstructionReference>> refs;
    for(const auto& ref:references)if(!ref.orientation_only && !ref.owner_id.empty())refs.push_back(ref);
    const auto branches=placement_branches(refs,geometry,seed);
    if(!branches || branches->source->solution_branch)return;
    const auto chosen=selected_placement_branch(*branches,seed);if(!chosen)return;
    auto& ref=references[static_cast<std::size_t>(branches->source-references.data())];
    for(const auto& [branch,point]:branches->points)if(point==*chosen) {
        ref.solution_branch=branch;ref.branch_sources=branches->sources;break;
    }
}

std::vector<Placement> placement_solution_branches(Placement placement,
        const kernel::ViewerReferenceGeometry& geometry) {
    if (std::ranges::any_of(placement.references,[](const auto& ref){return ref.use_angle || ref.perpendicular_distance;})) return {};
    for(auto& ref:placement.references){ref.solution_branch=0;ref.branch_sources.clear();}
    std::vector<std::reference_wrapper<const ConstructionReference>> refs;
    for(const auto& ref:placement.references)if(!ref.orientation_only)refs.push_back(ref);
    if(const auto mesh=placement_exact_solutions(refs,geometry,{placement.x,placement.y,placement.z},true)) {
        std::vector<Placement> result;
        if(!mesh->discrete)return result;
        for(const auto point:mesh->points) {
            auto candidate=placement;candidate.x=point.x;candidate.y=point.y;candidate.z=point.z;
            // The persisted resolved position anchors this solution. Display
            // tessellation and UV enumeration never become branch identities.
            if(resolve_placement(candidate,geometry))result.push_back(std::move(candidate));
        }
        return result;
    }
    const auto branches=placement_branches(refs,geometry,{placement.x,placement.y,placement.z});
    std::vector<Placement> result;if(!branches)return result;
    const auto index=static_cast<std::size_t>(branches->source-placement.references.data());
    for(const auto& [branch,point]:branches->points) {
        auto candidate=placement;candidate.x=point.x;candidate.y=point.y;candidate.z=point.z;
        candidate.references[index].solution_branch=branch;
        candidate.references[index].branch_sources=branches->sources;
        if(resolve_placement(candidate,geometry))result.push_back(std::move(candidate));
    }
    return result;
}

std::optional<double> measure_placement_reference_offset(const ConstructionReference& reference,
        const zima::kernel::ViewerReferenceGeometry& geometry,const zima::kernel::Vec3& point) {
    if(!reference.supports_offset || reference.use_angle)return std::nullopt;
    if(reference.perpendicular_distance) {
        const auto contact=placement_distance_contact(reference,geometry,point);if(!contact)return {};
        const auto delta=placement_vec_sub(point,contact->point);
        const auto positive=placement_distance_positive(reference,{std::cref(reference)},geometry,*contact);
        return std::copysign(std::hypot(delta.x,delta.y,delta.z),placement_vec_dot(delta,positive));
    }
    const auto plane=placement_contact_plane(reference,geometry,point);if(!plane)return std::nullopt;
    return (point.x-plane->point.x)*plane->normal.x+(point.y-plane->point.y)*plane->normal.y+(point.z-plane->point.z)*plane->normal.z;
}

bool placement_reference_supports_perpendicular_distance(const ConstructionReference& ref,
        const kernel::ViewerReferenceGeometry& geometry) {
    if(std::ranges::any_of(geometry.axes,[&](const auto& a){return placement_reference_matches(a.reference,ref);}))return true;
    const kernel::BSplineGeometry* source{};
    for(const auto& edge:geometry.edges)if(placement_reference_matches(edge.reference,ref)) {
        if(edge.parameter_seam || !edge.exact_spline)return false;
        if(source && *source!=*edge.exact_spline)return false;
        source=&*edge.exact_spline;
    }
    return source!=nullptr;
}

bool set_placement_perpendicular_distance(ConstructionReference& ref,
        const std::vector<ConstructionReference>& references,const kernel::ViewerReferenceGeometry& geometry,kernel::Vec3 p) {
    auto candidate=ref;candidate.use_angle=false;candidate.use_axis=false;candidate.station_mode=PlacementStationMode::None;
    const auto contact=placement_distance_contact(candidate,geometry,p);if(!contact)return false;
    const auto t=contact->tangent;
    const auto delta=placement_vec_sub(p,contact->point);
    auto n=placement_vec_sub(delta,placement_vec_scale(t,placement_vec_dot(delta,t)));
    const bool has_side=std::hypot(n.x,n.y,n.z)>1e-9;
    if(has_side)n=placement_vec_normalized(n);
    else n=placement_vec_normalized(placement_vec_cross(t,std::abs(t.x)<.8?kernel::Vec3{1,0,0}:kernel::Vec3{0,1,0}));
    PerpendicularDistance side;
    for(const auto& plane_ref:references) {
        if(plane_ref.orientation_only || plane_ref.perpendicular_distance || placement_reference_matches(plane_ref,ref) ||
                !construction_reference_is_planar_face(plane_ref,geometry))continue;
        const auto plane=placement_reference_plane(plane_ref,geometry,p);if(!plane)continue;
        auto normal=placement_vec_cross(plane->normal,t);
        if(std::hypot(normal.x,normal.y,normal.z)<=1e-9)continue;
        normal=placement_vec_normalized(normal);
        side.plane_side=has_side&&placement_vec_dot(n,normal)<0?-1:1;
        side.plane_source=placement_distance_identity(plane_ref);
        if(!has_side)n=placement_vec_scale(normal,side.plane_side);
        break;
    }
    side.tangent={t.x,t.y,t.z};side.direction={n.x,n.y,n.z};
    candidate.perpendicular_distance=side;candidate.supports_offset=true;
    if(!candidate.orientation_drives_rotation && candidate.orientation_role=="none")candidate.orientation_role=placement_position_only_role;
    candidate.offset=std::hypot(delta.x,delta.y,delta.z);
    candidate.solution_branch=0;candidate.branch_sources.clear();
    ref=std::move(candidate);return true;
}

std::optional<CylindricalAngleFrame> cylindrical_angle_frame(const ConstructionReference& reference,
        const std::vector<ConstructionReference>& references,const kernel::ViewerReferenceGeometry& geometry) {
    std::vector<std::reference_wrapper<const ConstructionReference>> positional;
    for (const auto& ref:references) if (!ref.orientation_only) positional.push_back(ref);
    return placement_angle_frame(reference,positional,geometry);
}

const ConstructionReference* placement_angle_cylinder(const std::vector<ConstructionReference>& references,
        const kernel::ViewerReferenceGeometry& geometry) {
    std::vector<std::reference_wrapper<const ConstructionReference>> positional;
    for (const auto& ref:references) if (!ref.orientation_only) positional.push_back(ref);
    return placement_angle_cylinder_source(positional,geometry);
}

std::optional<double> measure_placement_reference_value(const ConstructionReference& reference,
        const std::vector<ConstructionReference>& references,const kernel::ViewerReferenceGeometry& geometry,
        const kernel::Vec3& point) {
    if (!reference.use_angle) return measure_placement_reference_offset(reference,geometry,point);
    const auto frame=cylindrical_angle_frame(reference,references,geometry);
    if (!frame) return {};
    if(frame->on_axis)return {}; // A point on an axis cannot measure frame roll.
    const auto delta=placement_vec_sub(point,frame->axis_origin);
    const auto radial=placement_vec_sub(delta,placement_vec_scale(frame->axis,placement_vec_dot(delta,frame->axis)));
    if (std::hypot(radial.x,radial.y,radial.z)<=1e-9) return {};
    return std::atan2(placement_vec_dot(radial,placement_vec_cross(frame->axis,frame->zero)),
        placement_vec_dot(radial,frame->zero))*180./std::numbers::pi;
}

std::optional<double> measure_placement_frame_angle(const ConstructionReference& reference,
        const std::vector<ConstructionReference>& references,const kernel::ViewerReferenceGeometry& geometry,
        const Placement& placement) {
    const auto frame=cylindrical_angle_frame(reference,references,geometry);
    if(!frame || !frame->on_axis)return {};
    auto trial=placement;trial.references=references;
    const auto found=std::ranges::find_if(trial.references,[&](const auto& ref){return placement_reference_matches(ref,reference);});
    const auto index=static_cast<std::size_t>(found-trial.references.begin());
    if(found==trial.references.end())trial.references.push_back(reference);
    else *found=reference;
    auto& angular=trial.references[index];
    angular.offset=placement_reference_stored_value(angular,0.);
    if(!resolve_placement(trial,geometry))return {};
    const auto before=placement_rotation_matrix_from_euler_degrees({trial.rotation_x,trial.rotation_y,trial.rotation_z});
    const auto after=placement_rotation_matrix_from_euler_degrees({placement.rotation_x,placement.rotation_y,placement.rotation_z});
    // Corrections/back/quarter-turn are common on the right and cancel. The
    // remaining relative rotation is measured about the exact source axis.
    const auto delta=placement_rotation_matrix_multiply(after,placement_rotation_matrix_transpose(before));
    const kernel::Vec3 skew{delta[2][1]-delta[1][2],delta[0][2]-delta[2][0],delta[1][0]-delta[0][1]};
    const double degrees=std::atan2(placement_vec_dot(skew,frame->axis),delta[0][0]+delta[1][1]+delta[2][2]-1.)*180./std::numbers::pi;
    return placement_reference_stored_value(reference,degrees);
}

std::optional<double> measure_placement_frame_angle(const ConstructionReference& reference,
        const std::vector<ConstructionReference>& references,const kernel::ViewerReferenceGeometry& geometry,
        const ConstructionObject& object) {
    Placement p;p.x=object.origin.x;p.y=object.origin.y;p.z=object.origin.z;
    p.rotation_x=object.rotation.x;p.rotation_y=object.rotation.y;p.rotation_z=object.rotation.z;
    p.absolute_rotation_x=object.absolute_rotation.x;p.absolute_rotation_y=object.absolute_rotation.y;p.absolute_rotation_z=object.absolute_rotation.z;
    p.rotation_offset_x=object.rotation_offset_x;p.rotation_offset_y=object.rotation_offset_y;p.rotation_offset_z=object.rotation_offset_z;
    p.orientation_back=object.orientation_back;p.orientation_quarter_turns=object.orientation_quarter_turns;
    return measure_placement_frame_angle(reference,references,geometry,p);
}

namespace {

using TrajectoryVec3 = zima::kernel::Vec3;

TrajectoryVec3 trajectory_add(
    const TrajectoryVec3& a, const TrajectoryVec3& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

TrajectoryVec3 trajectory_subtract(
    const TrajectoryVec3& a, const TrajectoryVec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

TrajectoryVec3 trajectory_scale(const TrajectoryVec3& value, double scale) {
    return {value.x * scale, value.y * scale, value.z * scale};
}

double trajectory_dot(const TrajectoryVec3& a, const TrajectoryVec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

TrajectoryVec3 trajectory_cross(
    const TrajectoryVec3& a, const TrajectoryVec3& b) {
    return {a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x};
}

double trajectory_length(const TrajectoryVec3& value) {
    return std::sqrt(trajectory_dot(value, value));
}

std::optional<TrajectoryVec3> trajectory_normalized(
    const TrajectoryVec3& value) {
    const double length = trajectory_length(value);
    if (!std::isfinite(length) || length <= 1.0e-9) return std::nullopt;
    return trajectory_scale(value, 1.0 / length);
}

std::vector<TrajectoryVec3> sample_arc_from_start(
    const TrajectoryVec3& start, const TrajectoryVec3& tangent,
    const TrajectoryVec3& end, zima::kernel::BSplineGeometry* exact = nullptr) {
    const auto chord = trajectory_subtract(end, start);
    const auto perpendicular = trajectory_subtract(
        chord, trajectory_scale(tangent, trajectory_dot(chord, tangent)));
    const double perpendicular_squared =
        trajectory_dot(perpendicular, perpendicular);
    if (perpendicular_squared <= 1.0e-14) return {start, end};
    const auto center_offset = trajectory_scale(perpendicular,
        trajectory_dot(chord, chord) / (2.0 * perpendicular_squared));
    const auto center = trajectory_add(start, center_offset);
    const double radius = trajectory_length(center_offset);
    if (!std::isfinite(radius) || radius <= 1.0e-9) return {start, end};
    const auto first = trajectory_scale(
        trajectory_subtract(start, center), 1.0 / radius);
    const auto last = trajectory_scale(
        trajectory_subtract(end, center), 1.0 / radius);
    const auto normal = trajectory_normalized(trajectory_cross(first, tangent));
    if (!normal) return {start, end};
    double angle = std::atan2(
        trajectory_dot(*normal, trajectory_cross(first, last)),
        std::clamp(trajectory_dot(first, last), -1.0, 1.0));
    if (angle <= 1.0e-9) angle += 2.0 * std::numbers::pi;
    constexpr int samples = 24;
    std::vector<TrajectoryVec3> result;
    result.reserve(samples + 1);
    const auto second = trajectory_cross(*normal, first);
    for (int sample = 0; sample <= samples; ++sample) {
        const double value = angle * static_cast<double>(sample) / samples;
        result.push_back(trajectory_add(center,
            trajectory_scale(trajectory_add(
                trajectory_scale(first, std::cos(value)),
                trajectory_scale(second, std::sin(value))), radius)));
    }
    result.front() = start;
    result.back() = end;
    if(exact) {
        // Positive-weight quadratic spans also represent semicircles and major
        // arcs exactly. This reference geometry is independent of display sampling.
        const int spans=static_cast<int>(std::ceil(angle/(std::numbers::pi/2)));
        exact->degree=2;exact->poles.clear();exact->weights.clear();exact->knots={0,0,0};
        const auto point=[&](double a,double factor) {
            return trajectory_add(center,trajectory_scale(trajectory_add(
                trajectory_scale(first,std::cos(a)),trajectory_scale(second,std::sin(a))),radius*factor));
        };
        exact->poles.push_back(start);exact->weights.push_back(1);
        for(int span=0;span<spans;++span) {
            const double a=angle*span/spans,b=angle*(span+1)/spans,weight=std::cos((b-a)/2);
            exact->poles.push_back(point((a+b)/2,1/weight));exact->weights.push_back(weight);
            exact->poles.push_back(span+1==spans?end:point(b,1));exact->weights.push_back(1);
            exact->knots.insert(exact->knots.end(),span+1==spans?3:2,double(span+1)/spans);
        }
        exact->validate();
    }
    return result;
}

} // namespace

kernel::ExtrusionRequest section_boundaries(const sketcher::Sketch& sketch) {
    return extrusion_request(sketch,1.,ExtrusionDirection::Forward);
}

PartDocument PartDocument::create_default() {
    PartDocument document;
    document.document_id = make_id();
    return document;
}


HistoryContainer PartDocument::create_twisted_sheet_container() {
    HistoryContainer container;
    container.id = make_id();
    container.feature_id = make_id();
    container.feature_parent_id = container.id;
    container.container_origin = create_container_origin(container.id);
    container.name = "Kroucený plech";
    container.feature_kind = FeatureKind::TwistedSheet;
    return container;
}

HistoryContainer PartDocument::create_sheet_from_body_container() {
    HistoryContainer container;
    container.id = make_id();
    container.feature_id = make_id();
    container.feature_parent_id = container.id;
    container.container_origin = create_container_origin(container.id);
    container.name = "Plech z tělesa";
    container.feature_kind = FeatureKind::SheetFromBody;
    return container;
}

HistoryContainer PartDocument::create_sheet_profile_container(
        std::string sketch_id) {
    if (sketch_id.empty())
        throw std::invalid_argument("Sheet Profile Sketch ID is required");
    HistoryContainer container;
    container.id = make_id();
    container.feature_id = make_id();
    container.feature_parent_id = container.id;
    container.container_origin = create_container_origin(container.id);
    container.name = "Profil";
    container.feature_kind = FeatureKind::SheetProfile;
    container.sheet_profile.sketch_id = sketch_id;
    container.sheet_profile.width.sketch_id = std::move(sketch_id);
    return container;
}

double twisted_sheet_developed_length(const TwistedSheetParameters& p) {
    if(p.attachment_material_side!=1&&p.attachment_material_side!=-1)
        throw std::invalid_argument("Invalid Twisted Sheet attachment material side.");
    if(!std::isfinite(p.width)||!std::isfinite(p.length)||
        !std::isfinite(p.angle_degrees)||
        !std::isfinite(p.developed_length_correction)||
        p.width<=0||p.length<=0)
        throw std::invalid_argument("Invalid Twisted Sheet development parameters.");
    const double half=p.width/2;
    const double angle=std::abs(p.angle_degrees)*std::numbers::pi/180;
    // Average the neutral-surface fibre length across the rectangular blank.
    // The twist-rate ramps are integrated analytically across width and by a
    // fixed Simpson rule along the inexpensive authored material law.
    constexpr int intervals=128;
    const auto density=[&](double t) {
        const double q=angle*half/p.length*
            zima::kernel::sheet_material::twist_progress_derivative(t);
        if(std::abs(q)<1e-12)return 1.0;
        return .5*(std::sqrt(1+q*q)+std::asinh(q)/q);
    };
    double sum=density(0)+density(1);
    for(int i=1;i<intervals;++i)sum+=(i%2?4.0:2.0)*density(
        static_cast<double>(i)/intervals);
    const double calculated=p.length*sum/(3*intervals);
    const double result=calculated+p.developed_length_correction;
    if(!std::isfinite(result)||result<=0)
        throw std::invalid_argument("Twisted Sheet developed length must be positive.");
    return result;
}

HistoryContainer PartDocument::create_hole_container() {
    HistoryContainer container;
    container.id = make_id();
    container.feature_id = make_id();
    container.feature_parent_id = container.id;
    container.container_origin = create_container_origin(container.id);
    container.name = "Otvor";
    container.feature_kind = FeatureKind::Hole;
    container.combine_mode = CombineMode::Subtract;
    auto sketch = zima::sketcher::Sketch::create_default();
    sketch.name = "Skica otvoru";
    sketch.owner_container_id = container.id;
    container.hole.circle_id = sketch.add_circle(
        0.0, 0.0, container.hole.diameter * 0.5);
    container.hole.sketch_id = sketch.id;
    container.hole.sketch_serialized = sketch.serialized();
    const auto axial_sketch = [&](const char* name,
            const std::array<std::array<double, 2>, 3>& triangle) {
        auto profile = zima::sketcher::Sketch::create_default();
        profile.name = name;
        profile.owner_container_id = container.id;
        profile.plane = zima::sketcher::SketchPlane::XZ;
        profile.refresh_default_frame();
        const auto first = profile.add_segment(triangle[0][0], triangle[0][1],
            triangle[1][0], triangle[1][1]);
        static_cast<void>(profile.add_segment(triangle[1][0], triangle[1][1],
            triangle[2][0], triangle[2][1]));
        static_cast<void>(profile.add_segment(triangle[2][0], triangle[2][1],
            triangle[0][0], triangle[0][1]));
        const auto first_segment = std::find_if(profile.segments.begin(),
            profile.segments.end(), [&](const auto& segment) {
                return segment.id == first;
            });
        if (first_segment == profile.segments.end() || profile.points.size() != 3) {
            throw std::logic_error("Internal opening profile construction failed");
        }
        const auto second_point = first_segment->second_point_id;
        const auto first_point = first_segment->first_point_id;
        const auto third_point = std::find_if(profile.points.begin(),
            profile.points.end(), [&](const auto& point) {
                return point.id != first_point && point.id != second_point;
            });
        const auto point_ids = std::array<std::string, 3>{
            first_point, second_point, third_point->id};
        const auto minimum_y = std::min({triangle[0][1], triangle[1][1],
            triangle[2][1]});
        const auto maximum_y = std::max({triangle[0][1], triangle[1][1],
            triangle[2][1]});
        const auto axis = profile.add_segment(0.0, minimum_y-1.0, 0.0,
            maximum_y+1.0, 1.0e-6, true);
        profile.set_segment_centerline(axis, true);
        return std::tuple{std::move(profile), point_ids, axis};
    };
    const double radius = container.hole.diameter * 0.5;
    auto [chamfer, chamfer_points, chamfer_axis] = axial_sketch("Skica sražení",
        {{{radius, 0.0}, {radius+1.0, 0.0}, {radius, 1.0}}});
    container.hole.chamfer_sketch_id = chamfer.id;
    container.hole.chamfer_sketch_serialized = chamfer.serialized();
    container.hole.chamfer_point_ids = std::move(chamfer_points);
    container.hole.chamfer_axis_segment_id = std::move(chamfer_axis);
    const double point_depth = radius/std::tan(
        container.hole.drill_point_angle_degrees*std::numbers::pi/360.0);
    auto [tip, tip_points, tip_axis] = axial_sketch("Skica špičky",
        {{{0.0, container.hole.bore_length},
          {radius, container.hole.bore_length},
          {0.0, container.hole.bore_length+point_depth}}});
    container.hole.tip_sketch_id = tip.id;
    container.hole.tip_sketch_serialized = tip.serialized();
    container.hole.tip_point_ids = std::move(tip_points);
    container.hole.tip_axis_segment_id = std::move(tip_axis);
    return container;
}

HistoryContainer PartDocument::create_thread_container() {
    auto container = create_hole_container();
    container.name = "Otvor";
    container.feature_kind = FeatureKind::Thread;
    container.thread.chamfer_enabled = true;
    container.hole.drill_point_enabled = true;
    return container;
}

HistoryContainer PartDocument::create_shaft_thread_container() {
    auto container=create_drill_point_container();
    container.name="Závit";container.feature_kind=FeatureKind::ShaftThread;
    container.combine_mode=CombineMode::Add;
    return container;
}

zima::kernel::ThreadSurfaceRequest PartDocument::shaft_thread_request(
        const HistoryContainer& container,const zima::kernel::ViewerReferenceGeometry* references) {
    const auto& p=container.shaft_thread;
    zima::kernel::ThreadSurfaceRequest request;
    request.modeled=p.modeled;request.left_hand=p.left_hand;request.pitch=p.pitch;
    request.profile=p.standard==ThreadStandard::Metric
        ?kernel::ThreadSurfaceRequest::Profile::Metric:kernel::ThreadSurfaceRequest::Profile::Whitworth;
    request.shaft_face=p.cylinder;request.shaft_start=p.start;
    request.shaft_chamfer=p.chamfer;
    request.shaft_end=p.end_condition==EndCondition::UpTo ? p.end : std::nullopt;
    request.shaft_through_all=p.end_condition==EndCondition::ThroughAll;
    request.shaft_runout=p.runout_enabled && p.end_condition==EndCondition::Length;
    if (p.end_condition==EndCondition::UpTo && !p.end)
        throw std::runtime_error("Pro Až k vyberte koncovou plochu závitu.");
    request.length=p.length;request.root_radius=p.root_diameter*0.5;
    request.nominal_radius=p.nominal_diameter*0.5;
    request.runout_end=p.pitch*p.runout_pitch_factor;
    request.side=zima::kernel::ThreadSurfaceRequest::Side::External;
    if (references) {
        const auto bind=[&](auto& face) {
            const auto found=std::ranges::find_if(references->triangle_references,
                [&](const auto& value) { return value==face && value.surface; });
            if (found!=references->triangle_references.end()) face.surface=found->surface;
            else if (!face.surface)
                throw std::runtime_error("Chybí uložená geometrie reference závitu. Regenerujte Part.");
        };
        bind(*request.shaft_face);bind(request.shaft_start);
        if (request.shaft_chamfer) bind(*request.shaft_chamfer);
        if (request.shaft_end) bind(*request.shaft_end);
    }
    return request;
}

HistoryContainer PartDocument::create_drill_point_container() {
    HistoryContainer container;
    container.id = make_id();
    container.feature_id = make_id();
    container.feature_parent_id = container.id;
    container.container_origin = create_container_origin(container.id);
    container.name = "Špička";
    container.feature_kind = FeatureKind::DrillPoint;
    container.combine_mode = CombineMode::Subtract;
    return container;
}

zima::kernel::Vec3 construction_direction_from_local_axis(
    const std::string& axis, const zima::kernel::Vec3& rotation) {
    const zima::kernel::Vec3 local = axis == "x" || axis == "yz"
        ? zima::kernel::Vec3{1, 0, 0}
        : axis == "y" || axis == "xz" ? zima::kernel::Vec3{0, 1, 0}
        : zima::kernel::Vec3{0, 0, 1};
    return rotated_vector(local, rotation);
}

namespace {
ConstructionObject create_construction_geometry(ConstructionKind kind) {
    ConstructionObject object;
    object.id = make_id();
    object.kind = kind;
    object.container_origin = create_container_origin(object.id);
    object.entity_id = kind == ConstructionKind::Point
        ? object.container_origin.id + ":point" : object.id + ":entity";
    object.entity_parent_id = kind == ConstructionKind::Point
        ? object.container_origin.id : object.id;
    object.name = kind == ConstructionKind::Point ? "Bod001"
        : kind == ConstructionKind::Curve3D ? "3D křivka001"
        : kind == ConstructionKind::Axis ? "Osa001" : "Rovina001";
    return object;
}

} // namespace

ConstructionObject PartDocument::create_construction(ConstructionKind kind) {
    return create_construction_geometry(kind);
}

ConstructionObject create_owned_point(const std::string& parent_id) {
    if(parent_id.empty())throw std::invalid_argument("Owned Point parent ID is required");
    auto point=create_construction_geometry(ConstructionKind::Point);
    point.parent_construction_id=parent_id;
    return point;
}

ContainerOrigin create_container_origin(const std::string& parent_id) {
    if (parent_id.empty()) {
        throw std::invalid_argument("Container Origin parent ID is required");
    }
    ContainerOrigin origin;
    origin.id = parent_id + ":origin";
    origin.parent_id = parent_id;
    const auto child = [&](const char* suffix, const char* name,
                           OriginChildKind kind, const char* key) {
        return OriginChild{origin.id + suffix, origin.id, name, kind, key, true};
    };
    origin.children = {
        child(":point", "Point 0,0,0", OriginChildKind::Point, "point"),
        child(":axis:x", "X Axis", OriginChildKind::Axis, "axis:x"),
        child(":axis:y", "Y Axis", OriginChildKind::Axis, "axis:y"),
        child(":axis:z", "Z Axis", OriginChildKind::Axis, "axis:z"),
        child(":plane:xy", "XY Plane", OriginChildKind::Plane, "plane:xy"),
        child(":plane:yz", "YZ Plane", OriginChildKind::Plane, "plane:yz"),
        child(":plane:xz", "XZ Plane", OriginChildKind::Plane, "plane:xz"),
    };
    return origin;
}

bool resolve_construction(ConstructionObject& object,
    const zima::kernel::ViewerReferenceGeometry& geometry) {
    if(std::ranges::any_of(object.references,[](const auto& reference){
            return reference.external_source&&!reference.external_source->available;})) {
        object.reference_valid=false;
        return false;
    }
    initialize_placement_solution_branch(object.references,geometry,object.origin);
    if (object.kind == ConstructionKind::Plane && object.base_plane_auto) {
        const auto first_plane = std::ranges::find_if(object.references, [](const auto& ref) {
            return !ref.orientation_only && ref.supports_offset && !ref.perpendicular_distance && !ref.owner_id.empty();
        });
        if (first_plane != object.references.end() &&
            !placement_references_use_whole_origin(object.references))
            object.base_plane = LocalDatumPlane::XZ;
    }
    // Resolution is transactional with respect to the object's last usable
    // geometric frame. Missing references change only the diagnostic state;
    // they must not erase, relocate or hide a previously calculated datum.
    const auto previous_origin = object.origin;
    const auto previous_entity_origin = object.entity_origin;
    const auto previous_rotation = object.rotation;
    const auto previous_rotation_base = object.rotation_base;
    const auto previous_absolute_rotation = object.absolute_rotation;
    const auto previous_direction = object.direction;
    const bool previous_inherited =
        object.orientation_inherited_from_reference;
    // One shared placement model for every container kind (Point, Axis,
    // Plane), matching Placement/resolve_placement() used by primitives and
    // Extrusion/Revolution: placement references (orientation_drives_rotation
    // == false) are solved generically for position, in any combination and
    // count -- no more per-kind "named" definition (TwoPointAxis/
    // AxisReference/ThreePointPlane/PlaneReference) requiring an exact
    // reference count/type. References marked orientation_drives_rotation
    // (front/top role) additionally compose the object's orientation, the
    // same way a Point already did. The classic "2 points define an axis"/
    // "3 points define a plane" shortcuts are still recognized, but only as
    // a fallback when no orientation-driving reference is present and every
    // placement reference resolves to a plain point.
    object.orientation_inherited_from_reference = false;
    const auto matches = [](const auto& reference,
                            const ConstructionReference& expected) {
        return reference.instance_path == expected.instance_path &&
            reference.owner_id == expected.owner_id &&
            reference.semantic_key == expected.semantic_key;
    };
    const auto point = [&](const ConstructionReference& reference)
        -> std::optional<zima::kernel::Vec3> {
        return placement_reference_point(reference,geometry);
    };
    const auto axis = [&](const ConstructionReference& reference, bool secondary_direction)
        -> std::optional<zima::kernel::ViewerAxis> {
        const auto found = std::find_if(geometry.axes.begin(), geometry.axes.end(),
            [&](const auto& candidate) { return matches(candidate.reference, reference); });
        if (found != geometry.axes.end()) return *found;
        if (const auto resolved = placement_reference_axis(reference, geometry,
                object.origin, secondary_direction)) {
            return zima::kernel::ViewerAxis{resolved->point, resolved->direction,
                object.display_size,
                {reference.owner_id, reference.semantic_key,
                 reference.instance_path}};
        }
        return std::nullopt;
    };
    const auto plane = [&](const ConstructionReference& reference)
        -> std::optional<PlacementReferencePlane> {
        return placement_contact_plane(reference, geometry, object.origin);
    };
    // Even an absolute construction with no references must continue
    // through the common frame calculation below. Plane in particular must
    // transform its selected local XY/YZ/XZ normal and apply its offset;
    // returning here used to leave every unreferenced Plane stuck on the
    // old hard-coded normal with a dead offset value.
    // An orientation-driving (front/top role) reference contributes ONLY
    // its direction to the frame below, never a position equation --
    // exactly matching resolve_placement()'s identical split (and Python's
    // `_solve_point_constraints()`, which skips every reference admitted as
    // `position_role == "orientation_only"`). A reference picked purely to
    // set FRONT/TOP is often a datum axis/plane whose own line/normal does
    // NOT pass through the container's actual placement point (e.g. the
    // document's own X axis picked only for direction, while a separate
    // offset plane reference already fixes the real position) -- feeding
    // it into the generic least-squares position solve as well would then
    // make the whole placement spuriously unresolved by a conflicting
    // extra equation, even though the reference implementation always
    // treats a "position" reference and an "orientation" reference as two
    // mutually exclusive admission outcomes for the very same pick.
    std::vector<std::reference_wrapper<const ConstructionReference>>
        position_references;
    std::vector<std::reference_wrapper<const ConstructionReference>>
        orientation_references;
    std::optional<zima::kernel::Vec3> front_direction;
    std::optional<zima::kernel::Vec3> top_direction;
    bool orientation_resolved = true;
    bool has_explicit_orientation_reference = false;
    for (const auto& reference : object.references) {
        // Only a genuine orientation-only entry (the separate mirrored
        // FRONT/TOP twin, or a standalone orientation-table pick) is
        // excluded from the position solve below -- matching Python's
        // `position_role == "orientation_only"` skip in
        // `_solve_point_constraints()`. A Point container's automatically
        // oriented position reference (orientation_drives_rotation == true
        // but orientation_only == false) still contributes its own
        // position equation; only its direction is additionally read here.
        if (reference.orientation_drives_rotation) {
            orientation_references.push_back(reference);
        }
        if (reference.orientation_only) has_explicit_orientation_reference = true;
        if (!reference.orientation_only) position_references.push_back(reference);
    }
    const bool origin_bulk_fill =
        construction_references_match_origin_plane_triad(position_references);
    if (origin_bulk_fill && !has_explicit_orientation_reference) {
        // Clicking the whole "Počátek" node bulk-fills all three origin
        // planes at once. That is a request for the global/document origin
        // frame itself, not an intentional choice of whichever one plane
        // happened to land in row 0/1 first as a FRONT/TOP anchor. Ignore
        // any automatically assigned front/top roles on that triad so the
        // resolved rotation stays the identity frame.
        front_direction.reset();
        top_direction.reset();
        orientation_resolved = true;
    }
    // Classic "2 points define an axis"/"3 points define a plane" shortcut:
    // only applies when no orientation-driving reference exists (it would
    // otherwise conflict with an explicit front/top pick) and every
    // placement reference is a plain point. This must be detected BEFORE
    // the generic least-squares position solve below: that solve treats
    // every point reference as an independent "origin equals this point"
    // constraint, which is correct for a single point (or a point plus an
    // offset plane/axis) but wrong here -- two (or three) *different*
    // points are never meant to coincide, they define a line/plane through
    // them. Feeding them all into the generic solve makes it average the
    // points and then reject that average as "inconsistent" (each point is
    // typically several mm away from the average), so a construction that
    // the reference-table/DOF preview already reports as fully determined
    // would otherwise fail to resolve at commit time. The shortcut instead
    // takes the origin directly from the first picked point, matching the
    // reference implementation's TwoPointAxis/ThreePointPlane semantics
    // (first entity fixes the origin, subsequent ones only fix direction).
    std::vector<zima::kernel::Vec3> shortcut_points;
    bool all_points = !position_references.empty() &&
        (orientation_references.empty() ||
         (origin_bulk_fill && !has_explicit_orientation_reference));
    if (all_points) {
        for (const auto& wrapped : position_references) {
            if (const auto resolved = point(wrapped.get())) {
                shortcut_points.push_back(*resolved);
            } else {
                all_points = false;
                break;
            }
        }
    }
    const bool axis_shortcut = all_points &&
        object.kind == ConstructionKind::Axis && shortcut_points.size() == 2;
    const bool plane_shortcut = all_points &&
        object.kind == ConstructionKind::Plane && shortcut_points.size() == 3;
    // Position: solve generically for any combination/count of point/axis/
    // plane placement references, falling back to the previously entered
    // origin (not zero) when unresolved -- same contract as
    // placement_solve_position()/resolve_placement(). The 2-point-axis/
    // 3-point-plane shortcut instead takes the origin from the first point.
    zima::kernel::Vec3 origin = object.origin;
    zima::kernel::Vec3 resolved_position = object.origin;
    bool position_resolved = false;
    // Axis + one/two planes is the construction "radius/axis and surface"
    // contract.  The line-like reference defines the mathematical axis;
    // the first plane locates it and an optional second plane bounds its
    // displayed from/to length.  Limiting planes are not simultaneous
    // position equations (a point cannot lie on two separated planes).
    std::optional<PlacementReferenceAxis> bounded_axis;
    std::vector<PlacementReferencePlane> axis_limits;
    if (object.kind == ConstructionKind::Axis &&
        !has_explicit_orientation_reference && std::ranges::none_of(position_references,
            [](const auto& r){return r.get().perpendicular_distance.has_value();})) {
        for (const auto& wrapped : position_references) {
            if (const auto resolved = placement_reference_axis(
                    wrapped.get(), geometry)) {
                if (!bounded_axis) bounded_axis = *resolved;
                else bounded_axis.reset();
            } else if (const auto resolved = placement_reference_plane(
                           wrapped.get(), geometry)) {
                axis_limits.push_back(*resolved);
            }
        }
        if (!bounded_axis || axis_limits.size() + 1 != position_references.size() ||
            axis_limits.size() > 2) {
            bounded_axis.reset();
            axis_limits.clear();
        }
    }
    if (bounded_axis) {
        object.direction = placement_vec_normalized(bounded_axis->direction);
        std::vector<double> limits;
        for (const auto& plane_limit : axis_limits) {
            const double denominator = placement_vec_dot(
                plane_limit.normal, object.direction);
            if (std::abs(denominator) <= 1.0e-9) {
                bounded_axis.reset();
                break;
            }
            limits.push_back(placement_vec_dot(plane_limit.normal,
                {plane_limit.point.x-bounded_axis->point.x,
                 plane_limit.point.y-bounded_axis->point.y,
                 plane_limit.point.z-bounded_axis->point.z}) / denominator);
        }
        if (bounded_axis) {
            const double parameter = limits.empty() ? 0.0
                : limits.size() == 1 ? limits.front()
                : (limits.front() + limits.back()) * 0.5;
            origin = {bounded_axis->point.x + object.direction.x * parameter,
                      bounded_axis->point.y + object.direction.y * parameter,
                      bounded_axis->point.z + object.direction.z * parameter};
            if (limits.size() == 2) {
                object.display_size = std::max(
                    1.0e-3, std::abs(limits.back() - limits.front()));
            }
            position_resolved = true;
            orientation_resolved = true;
        }
    }
    if (!position_resolved && (axis_shortcut || plane_shortcut)) {
        origin = shortcut_points.front();
        position_resolved = true;
    } else if (!position_resolved) {
        position_resolved =
            placement_solve_position(position_references, geometry, origin);
    }
    if (position_resolved) {
        resolved_position = origin;
        object.origin = origin;
    }
    // Direction points are relative to the resolved container origin. Do
    // not derive them from object.origin before solving the position rows:
    // that stale-preview ordering produced a frame which disagreed with the
    // reference table until another click happened to recalculate it.
    if (!(origin_bulk_fill && !has_explicit_orientation_reference)) {
        for (const auto& wrapped : orientation_references) {
            const auto& reference = wrapped.get();
            std::optional<zima::kernel::Vec3> direction;
            if (const auto resolved = axis(reference,
                    placement_uses_secondary_direction(reference,front_direction.has_value()))) {
                direction = resolved->direction;
            } else if (const auto resolved = plane(reference)) {
                direction = resolved->normal;
            } else if (reference.orientation_role == "direction") {
                if (const auto resolved = point(reference)) {
                    direction = zima::kernel::Vec3{
                        resolved->x - object.origin.x,
                        resolved->y - object.origin.y,
                        resolved->z - object.origin.z};
                }
            }
            if (!direction || placement_vec_is_zero(*direction)) {
                orientation_resolved = false;
                continue;
            }
            placement_assign_orientation_direction(reference, *direction,
                front_direction, top_direction);
        }
    }
    if(const auto angular=placement_axis_angle_directions(object.references,geometry)) {
        front_direction=angular->front;top_direction=angular->top;
        has_explicit_orientation_reference=true;
    }
    // Only one special case auto-inherits a Plane frame with no explicit
    // FRONT/TOP references: the FIRST placement reference resolves to a
    // real planar reference (a Plane container, a built-in Origin plane, or
    // a coplanar model face). That first pick is the user's "parallel to /
    // based on this plane" anchor, so the new Plane should follow the
    // referenced plane's full resolved frame (normal + in-plane axes), the
    // same way Sketch plane references do. Non-planar/linear/point first
    // references still position the Plane, but leave orientation manual.
    std::optional<PlacementReferencePlane> inherited_plane_frame;
    std::optional<zima::kernel::Vec3> three_point_plane_frame;
    const ConstructionReference* front_role_reference = nullptr;
    for (const auto& reference : object.references) {
        if (reference.orientation_drives_rotation &&
            reference.orientation_role == "front") {
            front_role_reference = &reference;
            break;
        }
    }
    // A caller that never marked an explicit FRONT role (e.g. a reference
    // list assembled by hand, or a legacy caller predating
    // assign_automatic_orientation_role()) still gets the same "first
    // position reference is FRONT" contract implicitly.
    if (front_role_reference == nullptr && !position_references.empty()) {
        const auto& first = position_references.front().get();
        if (first.orientation_role != placement_position_only_role)
            front_role_reference = &first;
    }
    // The whole-Origin bulk-fill (clicking the tree's "Počátek" node) is a
    // request for the global/document origin frame itself, not an
    // intentional "parallel to this one plane" pick -- whichever origin
    // datum plane happened to land in row 0 first is an accidental artifact
    // of click order, not user intent. Skip frame inheritance for that case
    // exactly like the front_direction/top_direction reset above, so a
    // Plane resolved from the bulk-filled triad always lands on the
    // identity frame regardless of pick order.
    if (object.kind == ConstructionKind::Plane && front_role_reference != nullptr &&
        !has_explicit_orientation_reference &&
        !(origin_bulk_fill && !has_explicit_orientation_reference) &&
        construction_reference_is_planar_face(*front_role_reference, geometry)) {
        if (const auto resolved = plane(*front_role_reference)) {
            inherited_plane_frame = *resolved;
        }
    }
    if (!front_direction && !top_direction && position_resolved) {
        const std::vector<zima::kernel::Vec3>& resolved_points = shortcut_points;
        if (axis_shortcut) {
            const zima::kernel::Vec3 direction{
                resolved_points[1].x - resolved_points[0].x,
                resolved_points[1].y - resolved_points[0].y,
                resolved_points[1].z - resolved_points[0].z};
            const double magnitude = std::hypot(
                std::hypot(direction.x, direction.y), direction.z);
            if (magnitude > 1.0e-12) {
                object.direction = {direction.x / magnitude,
                    direction.y / magnitude, direction.z / magnitude};
            }
        } else if (plane_shortcut) {
            const auto& a = resolved_points[0];
            const auto& b = resolved_points[1];
            const auto& c = resolved_points[2];
            const zima::kernel::Vec3 ab{b.x - a.x, b.y - a.y, b.z - a.z};
            const zima::kernel::Vec3 ac{c.x - a.x, c.y - a.y, c.z - a.z};
            zima::kernel::Vec3 normal{ab.y * ac.z - ab.z * ac.y,
                ab.z * ac.x - ab.x * ac.z, ab.x * ac.y - ab.y * ac.x};
            const double magnitude = std::hypot(
                std::hypot(normal.x, normal.y), normal.z);
            if (magnitude > 1.0e-12) {
                const auto plane_normal = zima::kernel::Vec3{
                    normal.x / magnitude, normal.y / magnitude,
                    normal.z / magnitude};
                const auto baseline = placement_vec_normalized(ab);
                const auto in_plane = placement_vec_normalized(
                    placement_vec_cross(plane_normal, baseline));
                if (!placement_vec_is_zero(baseline) &&
                    !placement_vec_is_zero(in_plane)) {
                    // P1-P2 is the common FRONT/TOP baseline. P3 selects
                    // its positive in-plane side; map that right-handed
                    // frame onto whichever local datum plane the Plane
                    // container exposes.
                    zima::kernel::Vec3 local_x;
                    zima::kernel::Vec3 local_y;
                    zima::kernel::Vec3 local_z;
                    if (object.base_plane == LocalDatumPlane::XY) {
                        local_x = baseline;
                        local_y = in_plane;
                        local_z = plane_normal;
                    } else if (object.base_plane == LocalDatumPlane::XZ) {
                        local_x = baseline;
                        local_y = plane_normal;
                        local_z = {-in_plane.x, -in_plane.y, -in_plane.z};
                    } else {
                        local_x = plane_normal;
                        local_y = baseline;
                        local_z = in_plane;
                    }
                    three_point_plane_frame =
                        placement_euler_degrees_from_rotation_matrix(
                            placement_rotation_matrix_from_columns(
                                local_x, local_y, local_z));
                    object.direction = plane_normal;
                }
            }
            if (!three_point_plane_frame) {
                position_resolved = false;
                orientation_resolved = false;
            }
        }
    }
    // Orientation: a single directional reference sets the object's own
    // direction vector directly (Axis: the picked line's direction; Plane:
    // the normal, taking a second "top" reference into account when
    // present, same as the FRONT/TOP frame construction below).
    if (front_direction || top_direction) {
        if (object.kind == ConstructionKind::Axis) {
            // The Axis's own local frame is deferred to the Rotation step
            // below: it composes the very same FRONT/TOP base frame used
            // here (X -> "left", Y -> base/front, Z -> "up"/top -- exactly
            // Plane's X=normal/Y=front/Z=top convention, see
            // placement_frame_base_rotation_degrees) with the manual
            // rotation_offset_* correction, then reads object.direction back
            // out of that *composed* rotation. Deriving direction from a
            // separate, correction-blind frame here (as before) made the
            // Korekce RX/RY/RZ fields silently have no visible effect on the
            // rendered axis line -- see the Rotation step for the actual
            // direction_axis -> local-unit-vector mapping and assignment.
        } else if (object.kind == ConstructionKind::Plane) {
            auto normal_front = front_direction;
            auto normal_top = top_direction;
            const auto perpendicular = [](const zima::kernel::Vec3& value) {
                const auto seed = std::abs(value.z) < 0.8
                    ? zima::kernel::Vec3{0.0, 0.0, 1.0}
                    : zima::kernel::Vec3{0.0, 1.0, 0.0};
                zima::kernel::Vec3 result{seed.y * value.z - seed.z * value.y,
                    seed.z * value.x - seed.x * value.z,
                    seed.x * value.y - seed.y * value.x};
                const double magnitude = std::hypot(
                    std::hypot(result.x, result.y), result.z);
                return zima::kernel::Vec3{result.x / magnitude,
                    result.y / magnitude, result.z / magnitude};
            };
            if (!normal_front) normal_front = perpendicular(*normal_top);
            if (!normal_top) normal_top = perpendicular(*normal_front);
            zima::kernel::Vec3 normal{
                normal_front->y * normal_top->z - normal_front->z * normal_top->y,
                normal_front->z * normal_top->x - normal_front->x * normal_top->z,
                normal_front->x * normal_top->y - normal_front->y * normal_top->x};
            const double magnitude = std::hypot(
                std::hypot(normal.x, normal.y), normal.z);
            if (magnitude > 1.0e-9) {
                object.direction = {normal.x / magnitude, normal.y / magnitude,
                    normal.z / magnitude};
            }
        }
    }
    // Rotation: compose the FRONT/TOP base frame (when present) with the
    // manual rotation_offset_* correction, uniformly for every kind -- same
    // as Placement's rotation_x/y/z derivation in resolve_placement(). When
    // no orientation-driving reference exists this leaves `object.rotation`
    // untouched (the manually entered/last-known value), matching the
    // "remembers last computed values" contract for a lost reference.
    if (object.kind == ConstructionKind::Plane && three_point_plane_frame) {
        object.rotation_base = *three_point_plane_frame;
    } else if (object.kind == ConstructionKind::Plane && inherited_plane_frame) {
        // Row 0 (FRONT) resolved to a genuine plane-like reference (a Plane
        // container, an Origin datum plane, or a coplanar model face): the
        // new Plane is a parallel copy of that referenced plane, offset
        // along its own normal, so it must inherit the referenced plane's
        // full resolved frame (normal + in-plane front/top axes) directly --
        // NOT the generic cross(front, top) composition below, which would
        // instead orient the new Plane's normal perpendicular to the
        // referenced plane (treating its normal as a mere "front" direction
        // vector). This takes priority over any TOP role also present on
        // row 1: a plane-like FRONT reference already fully determines
        // orientation on its own, matching the "1st reference decides what
        // the new Plane is offset from" contract.
        const std::optional front = inherited_plane_frame->front;
        const std::optional top = inherited_plane_frame->top;
        object.rotation_base = placement_frame_base_rotation_degrees(
            front, top).value_or(zima::kernel::Vec3{});
        object.orientation_inherited_from_reference = true;
    } else if (front_direction || top_direction) {
        object.rotation_base = placement_frame_base_rotation_degrees(
            front_direction, top_direction).value_or(zima::kernel::Vec3{});
    } else if (origin_bulk_fill) {
        // The whole-Origin bulk-fill is a deliberate request for the global
        // identity frame. Even if the preview object carried a stale
        // intermediate rotation from an earlier single-plane step while the
        // bulk-fill was being entered incrementally, the completed origin
        // triad must overwrite it here so both the resolved data and the
        // editing-origin preview axes land back on +X/+Y/+Z.
        object.rotation_base = {};
    } else {
        object.rotation_base = {};
    }
    const bool orientation_from_reference = front_direction || top_direction ||
        origin_bulk_fill || object.orientation_inherited_from_reference ||
        three_point_plane_frame.has_value();
    if (orientation_from_reference) {
        auto rotation_state = orientation_constraint_state(
            object.references, geometry, true, object.origin);
        if (origin_bulk_fill || object.orientation_inherited_from_reference ||
            three_point_plane_frame.has_value()) {
            rotation_state.remaining_dof = 0;
            rotation_state.constrained_axes = {true, true, true};
        }
        const std::array resolved_base{object.rotation_base.x,
            object.rotation_base.y, object.rotation_base.z};
        std::array absolute{object.absolute_rotation.x,
            object.absolute_rotation.y, object.absolute_rotation.z};
        for (std::size_t index = 0; index < absolute.size(); ++index) {
            if (rotation_state.constrained_axes[index])
                absolute[index] = resolved_base[index];
        }
        object.absolute_rotation = {absolute[0], absolute[1], absolute[2]};
    }
    const auto absolute_base = object.absolute_rotation;
    const auto final_base = orientation_from_reference
        ? object.rotation_base : absolute_base;
    const zima::kernel::Vec3 correction_rotation{object.rotation_offset_x,
        object.rotation_offset_y, object.rotation_offset_z};
    const bool full_reference_frame = origin_bulk_fill ||
        object.orientation_inherited_from_reference ||
        three_point_plane_frame.has_value();
    const auto manual_rotation = orientation_from_reference
        ? placement_reference_manual_rotation_degrees(
              full_reference_frame, front_direction, top_direction,
              object.absolute_rotation, correction_rotation)
        : zima::kernel::Vec3{};
    object.rotation = placement_apply_view_orientation_degrees(
        final_base, object.orientation_back, object.orientation_quarter_turns,
        manual_rotation,
        object.kind == ConstructionKind::Plane &&
                object.base_plane == LocalDatumPlane::YZ
            ? 1 : 0);
    if (object.kind == ConstructionKind::Axis &&
        orientation_from_reference && !axis_shortcut) {
        // Read the Axis direction from the same final frame that is rendered.
        // In the one-FRONT state, absolute RY rotates around the referenced
        // local Y direction and therefore does not move that axis; RX/RZ are
        // the only available corrections.
        const auto matrix = placement_rotation_matrix_from_euler_degrees(
            object.rotation);
        const zima::kernel::Vec3 local = object.direction_axis == "x"
            ? zima::kernel::Vec3{1.0, 0.0, 0.0}
            : object.direction_axis == "z"
                ? zima::kernel::Vec3{0.0, 0.0, 1.0}
                : zima::kernel::Vec3{0.0, 1.0, 0.0};
        object.direction = placement_transform_direction(matrix, local);
    }
    if (object.kind == ConstructionKind::Plane) {
        const zima::kernel::Vec3 local_normal =
            object.base_plane == LocalDatumPlane::XY
                ? zima::kernel::Vec3{0.0, 0.0, 1.0}
            : object.base_plane == LocalDatumPlane::XZ
                ? zima::kernel::Vec3{0.0, 1.0, 0.0}
                : zima::kernel::Vec3{1.0, 0.0, 0.0};
        const auto resolved_normal = rotated_vector(local_normal, object.rotation);
        if (!placement_vec_is_zero(resolved_normal)) {
            object.direction = placement_vec_normalized(resolved_normal);
        }
        // The Plane's own work-plane offset only moves the rendered plane
        // ENTITY, never the container itself: `object.origin` stays exactly
        // at the resolved reference position (so the Container Origin
        // preview axes/planes never move), while `entity_origin` is that
        // same position translated along the resolved normal -- matching
        // Python's `entity.coordinate_system.origin =
        // self._plane_local_offset(plane, plane_offset)` being local to,
        // and distinct from, `obj.coordinate_system.origin`.
        object.entity_origin = object.origin;
        if (position_resolved && std::abs(object.offset) > 1.0e-12) {
            object.entity_origin = {
                resolved_position.x + object.direction.x * object.offset,
                resolved_position.y + object.direction.y * object.offset,
                resolved_position.z + object.direction.z * object.offset};
        }
    }
    object.reference_valid = position_resolved && orientation_resolved;
    if (!object.reference_valid) {
        object.origin = previous_origin;
        object.entity_origin = previous_entity_origin;
        object.rotation = previous_rotation;
        object.rotation_base = previous_rotation_base;
        object.absolute_rotation = previous_absolute_rotation;
        object.direction = previous_direction;
        object.orientation_inherited_from_reference = previous_inherited;
    }
    if(object.reference_valid)placement_refresh_distance_sides(object.references,geometry,object.origin);
    return object.reference_valid;
}

std::vector<std::optional<double>> point_circle_plane_offsets(
    const std::vector<ConstructionReference>& references, const kernel::ViewerReferenceGeometry& geometry) {
    std::vector<std::optional<double>> result(references.size());
    const auto first=std::ranges::find_if(references,[](const auto& ref) {
        return !ref.orientation_only && (!ref.owner_id.empty() || !ref.semantic_key.empty());
    });
    if(first==references.end() || first->use_axis || first->perpendicular_distance || first->offset!=0)return result;
    const auto edge=std::ranges::find_if(geometry.edges,[&](const auto& e) {
        return e.exact_spline && placement_reference_matches(e.reference,*first);
    });
    if(edge==geometry.edges.end())return result;
    const auto conic=placement_circle(*edge->exact_spline);
    if(!conic)return result;
    const auto& [center,a,b,scale]=*conic;
    const double ra=std::hypot(a.x,a.y,a.z),rb=std::hypot(b.x,b.y,b.z);
    if(std::abs(ra-rb)>1e-10*scale || std::abs(placement_vec_dot(a,b))>1e-10*ra*rb)return result;
    for(std::size_t i=static_cast<std::size_t>(first-references.begin())+1;i<references.size();++i) {
        const auto& ref=references[i];
        if(ref.orientation_only || !construction_reference_is_planar_face(ref,geometry))continue;
        const auto plane=placement_reference_plane(ref,geometry);
        if(!plane || std::hypot(placement_vec_dot(plane->normal,a),placement_vec_dot(plane->normal,b))>=1e-12*scale)continue;
        const double distance=placement_vec_dot(plane->normal,placement_vec_sub(center,plane->point));
        result[i]=distance==0 ? std::copysign(0.,ref.offset) : distance;
    }
    return result;
}

namespace {
bool is_external_curve_point_reference(
        const ConstructionObject& curve, const ConstructionReference& reference) {
    if (reference.owner_id.empty()) return false;
    if (!reference.instance_path.empty()) return true;
    const auto owns_reference = [&](const ConstructionObject& object) {
        return reference.owner_id == object.id || reference.owner_id == object.entity_id ||
            reference.owner_id == object.container_origin.id;
    };
    return !owns_reference(curve) && !std::ranges::any_of(curve.curve_points, owns_reference);
}
}

bool curve_has_external_point_references(const ConstructionObject& curve) {
    return std::ranges::any_of(curve.curve_points, [&](const auto& point) {
        return std::ranges::any_of(point.references, [&](const auto& reference) {
            return is_external_curve_point_reference(curve, reference);
        });
    });
}

bool release_curve_point_references(ConstructionObject& curve) {
    if (!curve_has_external_point_references(curve)) return false;
    auto released = curve;
    std::optional<kernel::ViewerReferenceGeometry> local_geometry;
    for (auto& point : released.curve_points) {
        if (!std::erase_if(point.references, [&](const auto& reference) {
                return is_external_curve_point_reference(curve, reference);
            })) continue;
        for (auto& reference : point.references) {
            reference.solution_branch = 0;
            reference.branch_sources.clear();
        }
        const auto origin = point.origin;
        const auto rotation = point.rotation;
        point.definition = ConstructionDefinition::Absolute;
        point.absolute_rotation = rotation;
        point.orientation_back = false;
        point.orientation_quarter_turns = 0;
        point.rotation_offset_x = point.rotation_offset_y = point.rotation_offset_z = 0;
        if (std::ranges::all_of(point.references, [](const auto& ref) {return ref.owner_id.empty();})) {
            point.references.clear();
            point.rotation_base = {};
            point.reference_valid = true;
            continue;
        }

        // Evaluate the remaining dependencies in the original route-local
        // frame, including the stored frames of preceding points.
        if (!local_geometry) {
            PartDocument carrier;
            carrier.constructions.push_back(curve);
            local_geometry = carrier.construction_reference_geometry_for(point.id, {});
        }
        if (!resolve_construction(point, *local_geometry))
            throw std::runtime_error("The remaining point references cannot preserve the trajectory.");
        const auto target = placement_rotation_matrix_from_euler_degrees(rotation);
        if (std::ranges::any_of(point.references, [](const auto& ref) {return ref.orientation_drives_rotation;})) {
            const auto base = placement_rotation_matrix_from_euler_degrees(point.rotation_base);
            const auto correction = placement_euler_degrees_from_rotation_matrix(
                placement_rotation_matrix_multiply(placement_rotation_matrix_transpose(base), target));
            point.absolute_rotation = correction;
            point.rotation_offset_x = correction.x;
            point.rotation_offset_y = correction.y;
            point.rotation_offset_z = correction.z;
        }
        if (!resolve_construction(point, *local_geometry) ||
            std::hypot(point.origin.x - origin.x, point.origin.y - origin.y, point.origin.z - origin.z) > 1e-7 ||
            !placement_rotation_matrices_equal(target, placement_rotation_matrix_from_euler_degrees(point.rotation)))
            throw std::runtime_error("The remaining point references cannot preserve the trajectory.");
        point.origin = origin;
        point.rotation = rotation;
    }
    curve.curve_points = std::move(released.curve_points);
    return true;
}

std::optional<kernel::Vec3> project_placement_origin_drag(const Placement& baseline,
    const kernel::ViewerReferenceGeometry& geometry,kernel::Vec3 target,bool point_circle_policy) {
    if(!std::isfinite(target.x)||!std::isfinite(target.y)||!std::isfinite(target.z))return {};
    auto original=baseline;
    const auto resolve=point_circle_policy?resolve_point_placement:resolve_placement;
    if(!resolve(original,geometry,nullptr,nullptr))return {};
    const kernel::Vec3 start{original.x,original.y,original.z};
    auto refs=original.references;
    if(point_circle_policy) {
        const auto derived=point_circle_plane_offsets(refs,geometry);
        for(std::size_t i=0;i<refs.size();++i)if(derived[i])refs[i].offset=*derived[i];
    }
    if(point_constraint_state(refs,geometry,start).remaining_dof==0)return start;
    std::optional<kernel::ViewerReferenceGeometry> locked_geometry;
    const std::array values{start.x,start.y,start.z};
    for(std::size_t i=0;i<3;++i)if(baseline.value_locks.contains(i==0?"x":i==1?"y":"z")) {
        if(!locked_geometry)locked_geometry=geometry;
        auto plane=std::make_shared<kernel::SurfaceGeometry>();plane->kind=kernel::SurfaceGeometry::Kind::Plane;
        plane->origin=start;plane->axis={i==0?1.:0.,i==1?1.:0.,i==2?1.:0.};
        kernel::FaceReference tag{"transient-origin-drag-lock",std::to_string(i),{}};tag.surface=std::move(plane);
        locked_geometry->triangle_references.push_back(tag);
        refs.push_back({{},tag.owner_id,tag.semantic_key});
    }
    const auto& supports=locked_geometry?*locked_geometry:geometry;
    if(point_constraint_state(refs,supports,start).remaining_dof==0)return start;
    std::vector<std::reference_wrapper<const ConstructionReference>> positions;
    for(const auto& ref:refs)if(!ref.orientation_only)positions.push_back(std::cref(ref));
    // Mouse motion chooses the nearest exact curve point. Numeric placement
    // retains its established free-coordinate correction; seed that solver
    // on the curve so a mouse target is not treated as a typed X/Y/Z value.
    for(const auto& wrapped:positions) {
        const auto& ref=wrapped.get();if(ref.use_axis||ref.use_angle||ref.perpendicular_distance)continue;
        const auto curve=std::ranges::find_if(supports.edges,[&](const auto& edge) {
            return edge.exact_spline&&placement_reference_matches(edge.reference,ref);
        });
        if(curve!=supports.edges.end()) {
            target=kernel::project_bspline(*curve->exact_spline,target).point;
            break;
        }
    }
    if(!placement_solve_position(positions,supports,target))return {};
    // Re-evaluate the unmodified authored definition to prevent a temporary
    // coordinate lock from selecting another persisted intersection branch.
    auto check=original;check.x=target.x;check.y=target.y;check.z=target.z;
    if(!resolve(check,geometry,nullptr,nullptr)||
       std::hypot(check.x-target.x,check.y-target.y,check.z-target.z)>1e-7)return {};
    const std::array solved{check.x,check.y,check.z};
    for(std::size_t i=0;i<3;++i)if(baseline.value_locks.contains(i==0?"x":i==1?"y":"z")&&std::abs(solved[i]-values[i])>1e-7)return {};
    return kernel::Vec3{check.x,check.y,check.z};
}

bool resolve_point_placement(Placement& placement,const kernel::ViewerReferenceGeometry& geometry,
    kernel::Vec3* base_rotation,bool* orientation_from_reference) {
    const auto derived=point_circle_plane_offsets(placement.references,geometry);
    auto effective=placement;
    for(std::size_t i=0;i<derived.size();++i)if(derived[i])effective.references[i].offset=*derived[i];
    // A selected intersection branch is temporarily inactive when the plane
    // contains the whole circle. Keep it for a later tilt, like the offset.
    const bool suspend_branch=std::ranges::any_of(derived,[](const auto& d){return d.has_value();}) &&
        point_constraint_state(effective.references,geometry,{effective.x,effective.y,effective.z}).remaining_dof>0;
    if(suspend_branch)for(auto& ref:effective.references){ref.solution_branch=0;ref.branch_sources.clear();}
    const bool valid=resolve_placement(effective,geometry,base_rotation,orientation_from_reference);
    for(std::size_t i=0;i<derived.size();++i)if(derived[i])effective.references[i].offset=placement.references[i].offset;
    if(suspend_branch)for(std::size_t i=0;i<effective.references.size();++i) {
        effective.references[i].solution_branch=placement.references[i].solution_branch;
        effective.references[i].branch_sources=placement.references[i].branch_sources;
    }
    placement=std::move(effective);
    return valid;
}

bool resolve_placement(
    Placement& placement, const zima::kernel::ViewerReferenceGeometry& geometry,
    zima::kernel::Vec3* base_rotation,
    bool* orientation_from_reference) {
    if(std::ranges::any_of(placement.references,[](const auto& reference){
            return reference.external_source&&!reference.external_source->available;})) {
        placement.reference_valid=false;
        return false;
    }
    initialize_placement_solution_branch(placement.references,geometry,{placement.x,placement.y,placement.z});
    // Resolution is transactional. A missing persisted reference is a
    // diagnostic state, not permission to replace the last calculated frame
    // with a partial/default solution.
    const zima::kernel::Vec3 previous_position{
        placement.x, placement.y, placement.z};
    const zima::kernel::Vec3 previous_rotation{
        placement.rotation_x, placement.rotation_y, placement.rotation_z};
    const zima::kernel::Vec3 previous_absolute_rotation{
        placement.absolute_rotation_x, placement.absolute_rotation_y,
        placement.absolute_rotation_z};
    std::vector<std::reference_wrapper<const ConstructionReference>> position_references;
    std::vector<std::reference_wrapper<const ConstructionReference>> orientation_references;
    std::optional<zima::kernel::Vec3> front_direction;
    std::optional<zima::kernel::Vec3> top_direction;
    bool orientation_resolved = true;
    bool has_orientation_reference = std::any_of(
        placement.references.begin(), placement.references.end(),
        [](const auto& reference) { return reference.orientation_drives_rotation; });
    for (const auto& reference : placement.references) {
        if (reference.orientation_drives_rotation) {
            orientation_references.push_back(reference);
        }
        if (!reference.orientation_only) position_references.push_back(reference);
    }
    zima::kernel::Vec3 origin{placement.x, placement.y, placement.z};
    bool position_resolved = placement_solve_position(
        position_references, geometry, origin);
    if (position_resolved) {
        placement.x = origin.x;
        placement.y = origin.y;
        placement.z = origin.z;
    }
    std::optional<zima::kernel::Vec3> three_point_base;
    const auto ordered_three_point_references =
        placement_ordered_three_point_references(placement.references, geometry);
    if (!ordered_three_point_references.empty()) {
        if (const auto frame = placement_ordered_three_point_frame(
                placement.references, geometry)) {
            // Ordered three-point placement is a frame definition, not three
            // contradictory requests to place the origin on all three points.
            // P1 is the origin, P1->P2 is local +X and P3 chooses local +Y.
            placement.x = frame->origin.x;
            placement.y = frame->origin.y;
            placement.z = frame->origin.z;
            position_resolved = true;
            three_point_base = placement_euler_degrees_from_rotation_matrix(
                placement_rotation_matrix_from_columns(
                    frame->x_axis, frame->y_axis, frame->z_axis));
            has_orientation_reference = true;
        } else {
            // Coincident or collinear points do not define a complete frame,
            // even though P1 alone still supplies a numerical position.
            orientation_resolved = false;
        }
    }
    // Resolve point-based directions only after the position equations and
    // the ordered-three-point shortcut have established the real container
    // origin. Using placement.x/y/z from the previous preview here made a
    // valid Point + Plane/Axis sequence briefly (and sometimes persistently)
    // produce a direction for the wrong origin.
    const auto directions = placement_resolve_directions(placement.references, geometry,
        {placement.x, placement.y, placement.z}, true);
    front_direction = directions.front;
    top_direction = directions.top;
    has_orientation_reference=has_orientation_reference || directions.axis_angle;
    orientation_resolved = orientation_resolved && directions.valid;
    if (orientation_from_reference) {
        *orientation_from_reference = has_orientation_reference;
    }
    if (has_orientation_reference) {
        const zima::kernel::Vec3 correction_rotation{placement.rotation_offset_x,
            placement.rotation_offset_y, placement.rotation_offset_z};
        const auto reference_base = placement_frame_base_rotation_degrees(
            front_direction, top_direction);
        if (!three_point_base && !reference_base) orientation_resolved = false;
        const auto resolved_base = three_point_base.value_or(
            reference_base.value_or(zima::kernel::Vec3{}));
        auto rotation_state = orientation_constraint_state(
            placement.references, geometry, true,
            {placement.x, placement.y, placement.z});
        if (three_point_base) {
            rotation_state.remaining_dof = 0;
            rotation_state.constrained_axes = {true, true, true};
        }
        std::array absolute{placement.absolute_rotation_x,
            placement.absolute_rotation_y, placement.absolute_rotation_z};
        const std::array reference_angles{
            resolved_base.x, resolved_base.y, resolved_base.z};
        for (std::size_t index = 0; index < absolute.size(); ++index) {
            if (rotation_state.constrained_axes[index])
                absolute[index] = reference_angles[index];
        }
        placement.absolute_rotation_x = absolute[0];
        placement.absolute_rotation_y = absolute[1];
        placement.absolute_rotation_z = absolute[2];
        const zima::kernel::Vec3 stored_absolute_rotation{
            absolute[0], absolute[1], absolute[2]};
        const auto manual_rotation =
            placement_reference_manual_rotation_degrees(
                three_point_base.has_value(), front_direction, top_direction,
                stored_absolute_rotation, correction_rotation);
        if (base_rotation) *base_rotation = resolved_base;
        const auto composed = placement_apply_view_orientation_degrees(
            resolved_base, placement.orientation_back,
            placement.orientation_quarter_turns, manual_rotation);
        placement.rotation_x = composed.x;
        placement.rotation_y = composed.y;
        placement.rotation_z = composed.z;
    } else {
        const zima::kernel::Vec3 resolved_base{
            placement.absolute_rotation_x, placement.absolute_rotation_y,
            placement.absolute_rotation_z};
        if (base_rotation) *base_rotation = resolved_base;
        const auto composed = placement_apply_view_orientation_degrees(
            resolved_base, placement.orientation_back,
            placement.orientation_quarter_turns, {});
        placement.rotation_x = composed.x;
        placement.rotation_y = composed.y;
        placement.rotation_z = composed.z;
    }
    placement.reference_valid = position_resolved && orientation_resolved;
    if (!placement.reference_valid) {
        placement.x = previous_position.x;
        placement.y = previous_position.y;
        placement.z = previous_position.z;
        placement.rotation_x = previous_rotation.x;
        placement.rotation_y = previous_rotation.y;
        placement.rotation_z = previous_rotation.z;
        placement.absolute_rotation_x = previous_absolute_rotation.x;
        placement.absolute_rotation_y = previous_absolute_rotation.y;
        placement.absolute_rotation_z = previous_absolute_rotation.z;
        if (base_rotation) *base_rotation = previous_absolute_rotation;
    }
    if(placement.reference_valid)placement_refresh_distance_sides(placement.references,geometry,{placement.x,placement.y,placement.z});
    return placement.reference_valid;
}

bool reparameterize_single_orientation_placement(
        Placement& placement,
        const zima::kernel::ViewerReferenceGeometry& geometry) {
    const auto directions = placement_resolve_directions(
        placement.references, geometry,
        {placement.x, placement.y, placement.z}, true);
    if (!directions.valid || directions.front.has_value() ==
            directions.top.has_value()) return false;
    const auto base = placement_frame_base_rotation_degrees(
        directions.front, directions.top);
    if (!base) return false;

    const zima::kernel::Vec3 previous_degrees{
        placement.rotation_x, placement.rotation_y, placement.rotation_z};
    const auto previous = placement_rotation_matrix_from_euler_degrees(
        previous_degrees);
    const auto prefix_degrees = placement_apply_view_orientation_degrees(
        *base, placement.orientation_back,
        placement.orientation_quarter_turns, {});
    const auto prefix = placement_rotation_matrix_from_euler_degrees(
        prefix_degrees);
    const auto local = placement_rotation_matrix_multiply(
        placement_rotation_matrix_transpose(prefix), previous);
    constexpr double degrees_per_radian = 180.0 / std::numbers::pi;

    auto candidate = placement;
    if (directions.front) {
        const auto without_z = placement_rotation_matrix_multiply(
            placement_rotation_matrix_from_euler_degrees(
                {0.0, 0.0, -placement.rotation_offset_z}), local);
        const auto free_rotation = placement_rotation_matrix_multiply(
            without_z, placement_rotation_matrix_from_euler_degrees(
                {-placement.rotation_offset_x, 0.0, 0.0}));
        candidate.absolute_rotation_x = base->x;
        candidate.absolute_rotation_y = std::atan2(
            free_rotation[0][2], free_rotation[0][0]) *
            degrees_per_radian;
        candidate.absolute_rotation_z = base->z;
    } else {
        const auto known = placement_rotation_matrix_from_euler_degrees({
            placement.rotation_offset_x, placement.rotation_offset_y, 0.0});
        const auto free_rotation = placement_rotation_matrix_multiply(
            local, placement_rotation_matrix_transpose(known));
        candidate.absolute_rotation_x = base->x;
        candidate.absolute_rotation_y = base->y;
        candidate.absolute_rotation_z = std::atan2(
            free_rotation[1][0], free_rotation[0][0]) *
            degrees_per_radian;
    }
    const bool resolved = resolve_placement(candidate, geometry);
    const auto candidate_matrix = placement_rotation_matrix_from_euler_degrees({
        candidate.rotation_x, candidate.rotation_y, candidate.rotation_z});
    if (!resolved ||
            std::abs(candidate.x - placement.x) > 1.0e-9 ||
            std::abs(candidate.y - placement.y) > 1.0e-9 ||
            std::abs(candidate.z - placement.z) > 1.0e-9 ||
            !placement_rotation_matrices_equal(previous,
                candidate_matrix)) return false;
    // Only the parameterization changes. Preserve the exact authored final
    // Euler values, position, references, branch choices and validity flag;
    // the following ordinary resolve must reproduce that same frame.
    placement.absolute_rotation_x = candidate.absolute_rotation_x;
    placement.absolute_rotation_y = candidate.absolute_rotation_y;
    placement.absolute_rotation_z = candidate.absolute_rotation_z;
    return true;
}

PointConstraintState point_constraint_state(
    const std::vector<ConstructionReference>& references,
    const zima::kernel::ViewerReferenceGeometry& geometry,
    const zima::kernel::Vec3& origin) {
    const auto matches = [](const auto& actual, const auto& expected) {
        return actual.instance_path == expected.instance_path &&
            actual.owner_id == expected.owner_id &&
            actual.semantic_key == expected.semantic_key;
    };
    std::vector<zima::kernel::Vec3> rows;
    std::vector<std::reference_wrapper<const ConstructionReference>> positional;
    for(const auto& reference:references)if(!reference.orientation_only)positional.push_back(reference);
    const auto station=placement_point_station(positional,geometry);
    const auto append_axis_rows = [&](zima::kernel::Vec3 direction) {
        const double magnitude = std::hypot(
            std::hypot(direction.x, direction.y), direction.z);
        if (magnitude <= 1.0e-12) return;
        direction = {direction.x / magnitude, direction.y / magnitude,
            direction.z / magnitude};
        const auto seed = std::abs(direction.x) < 0.8
            ? zima::kernel::Vec3{1.0, 0.0, 0.0}
            : zima::kernel::Vec3{0.0, 1.0, 0.0};
        zima::kernel::Vec3 first{
            direction.y * seed.z - direction.z * seed.y,
            direction.z * seed.x - direction.x * seed.z,
            direction.x * seed.y - direction.y * seed.x};
        const double length = std::hypot(std::hypot(first.x, first.y), first.z);
        first = {first.x / length, first.y / length, first.z / length};
        rows.push_back(first);
        rows.push_back({direction.y * first.z - direction.z * first.y,
            direction.z * first.x - direction.x * first.z,
            direction.x * first.y - direction.y * first.x});
    };
    for (const auto& reference : references) {
        // A reference also marked orientation-driving (front/top role)
        // still constrains position (e.g. a plane's distance-from-origin
        // equation) exactly like any other placement reference -- being
        // used for orientation must not drop it from the position rank
        // count, matching the equivalent fix in resolve_construction().
        if (reference.orientation_only) continue;
        if(reference.perpendicular_distance) {
            PlacementEquations equations;
            if(placement_distance_equations(reference,positional,geometry,origin,equations))
                for(const auto& [normal,value]:equations)rows.push_back(normal);
            continue;
        }
        if (reference.use_angle) {
            if (const auto frame=cylindrical_angle_frame(reference,references,geometry);frame && !frame->on_axis)
                rows.push_back(placement_vec_cross(frame->axis,frame->radial));
            continue;
        }
        if (reference.semantic_key.starts_with(kernel::placement_route_prefix)) {
            const auto route=kernel::placement_route_pieces(geometry.edges,reference.owner_id,
                reference.semantic_key,reference.instance_path);
            auto nearest=std::numeric_limits<double>::infinity();
            kernel::Vec3 tangent{};
            for (const auto& piece:route) {
                const auto projection=piece.project(origin);
                if (projection.squared_distance<nearest) {
                    nearest=projection.squared_distance;
                    tangent=projection.tangent;
                }
            }
            append_axis_rows(tangent);
            continue;
        }
        if(reference.use_axis) {
            if(const auto axis=placement_reference_axis(reference,geometry,origin))
                append_axis_rows(axis->direction);
            continue;
        }
        if(placement_surface(reference,geometry) || placement_exact::is_surface(reference,geometry)) {
            if(const auto plane=placement_contact_plane(reference,geometry,origin))
                rows.push_back(plane->normal);
            continue;
        }
        if (placement_reference_point(reference,geometry)) {
            if(station && station->reference==&reference) {
                rows.push_back(station->direction);
                continue;
            }
            rows.insert(rows.end(), {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}});
            continue;
        }
        const auto axis = std::find_if(geometry.axes.begin(), geometry.axes.end(),
            [&](const auto& item) { return matches(item.reference, reference); });
        if (axis != geometry.axes.end()) {
            append_axis_rows(axis->direction);
            continue;
        }
        const auto edge = std::find_if(geometry.edges.begin(), geometry.edges.end(),
            [&](const auto& item) { return matches(item.reference, reference); });
        if (edge != geometry.edges.end() && edge->exact_spline) {
            const auto projected=zima::kernel::project_bspline(*edge->exact_spline,origin);
            append_axis_rows(projected.tangent);
            continue;
        }
        if (edge != geometry.edges.end() && edge->points.size() >= 2) {
            const auto& first = edge->points.front();
            const auto& last = edge->points.back();
            zima::kernel::Vec3 direction{
                last.x - first.x, last.y - first.y, last.z - first.z};
            const double length = std::hypot(
                std::hypot(direction.x, direction.y), direction.z);
            // A closed polygon loop (e.g. an Origin/construction plane's
            // boundary, which is also represented as a 4/5-point "edge" for
            // wireframe display) is not a straight line, so it must NOT be
            // treated as a linear reference here.  Previously this fell
            // through to `continue`, silently dropping the reference
            // (contributing zero constraint rows) instead of falling
            // through to the triangle-based plane-normal check below --
            // making 2+ plane references never fully constrain X/Y/Z.
            const bool straight = length > 1.0e-12 && std::all_of(
                edge->points.begin(), edge->points.end(),
                [&](const auto& point) {
                    const zima::kernel::Vec3 delta{point.x - first.x,
                        point.y - first.y, point.z - first.z};
                    const zima::kernel::Vec3 normalized_direction{
                        direction.x / length, direction.y / length,
                        direction.z / length};
                    const zima::kernel::Vec3 deviation{
                        delta.y * normalized_direction.z -
                            delta.z * normalized_direction.y,
                        delta.z * normalized_direction.x -
                            delta.x * normalized_direction.z,
                        delta.x * normalized_direction.y -
                            delta.y * normalized_direction.x};
                    return std::hypot(std::hypot(deviation.x, deviation.y),
                        deviation.z) <= 1.0e-7;
                });
            if (straight) {
                append_axis_rows({direction.x / length, direction.y / length,
                    direction.z / length});
                continue;
            }
        }
        for (std::size_t index = 0;
             index < geometry.triangle_references.size(); ++index) {
            if (!matches(geometry.triangle_references[index], reference) ||
                index * 3 + 2 >= geometry.triangles.size()) continue;
            const auto& a = geometry.vertices[geometry.triangles[index * 3]];
            const auto& b = geometry.vertices[geometry.triangles[index * 3 + 1]];
            const auto& c = geometry.vertices[geometry.triangles[index * 3 + 2]];
            rows.push_back({(b.y-a.y)*(c.z-a.z)-(b.z-a.z)*(c.y-a.y),
                (b.z-a.z)*(c.x-a.x)-(b.x-a.x)*(c.z-a.z),
                (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x)});
            break;
        }
    }
    int rank = 0;
    std::array<bool, 3> pivot_columns{};
    for (int column = 0; column < 3 && rank < static_cast<int>(rows.size()); ++column) {
        int pivot = rank;
        for (int row = rank + 1; row < static_cast<int>(rows.size()); ++row) {
            const double value = column == 0 ? rows[row].x
                : column == 1 ? rows[row].y : rows[row].z;
            const double pivot_value = column == 0 ? rows[pivot].x
                : column == 1 ? rows[pivot].y : rows[pivot].z;
            if (std::abs(value) > std::abs(pivot_value)) pivot = row;
        }
        double divisor = column == 0 ? rows[pivot].x
            : column == 1 ? rows[pivot].y : rows[pivot].z;
        if (std::abs(divisor) <= 1.0e-9) continue;
        std::swap(rows[rank], rows[pivot]);
        divisor = column == 0 ? rows[rank].x
            : column == 1 ? rows[rank].y : rows[rank].z;
        rows[rank] = {rows[rank].x/divisor, rows[rank].y/divisor,
            rows[rank].z/divisor};
        for (int row = 0; row < static_cast<int>(rows.size()); ++row) {
            if (row == rank) continue;
            const double factor = column == 0 ? rows[row].x
                : column == 1 ? rows[row].y : rows[row].z;
            rows[row] = {rows[row].x-factor*rows[rank].x,
                rows[row].y-factor*rows[rank].y,
                rows[row].z-factor*rows[rank].z};
        }
        pivot_columns[static_cast<std::size_t>(column)] = true;
        ++rank;
    }
    PointConstraintState state;
    state.third_point_is_station=station.has_value();
    state.remaining_dof = 3 - std::min(rank, 3);
    // Python exposes the pivot columns of its reduced equation matrix as the
    // constrained X/Y/Z controls. Keep the UI contract identical, including
    // oblique planes where one pivot coordinate is solved from free fallbacks.
    state.constrained_axes = pivot_columns;
    return state;
}

std::vector<zima::kernel::ViewerDimension> construction_point_dimensions(
    const ConstructionObject& object,
    const zima::kernel::ViewerReferenceGeometry& geometry) {
    std::vector<zima::kernel::ViewerDimension> result;
    if (object.kind != ConstructionKind::Point) return result;

    const auto state = point_constraint_state(object.references, geometry, object.origin);
    const auto append = [&](std::string semantic,
            zima::kernel::Vec3 witness_first,
            zima::kernel::Vec3 witness_second,
            zima::kernel::Vec3 line_offset, double value,
            zima::kernel::Vec3 dimension_direction,
            std::vector<std::string> participants = {}) {
        result.push_back({witness_first, witness_second,
            {witness_first.x + line_offset.x,
             witness_first.y + line_offset.y,
             witness_first.z + line_offset.z},
            {witness_second.x + line_offset.x,
             witness_second.y + line_offset.y,
             witness_second.z + line_offset.z},
            value, {object.id, std::move(semantic), {}}, {},
            "mm", std::move(participants)});
        // The presentation plane contains the measured span and the witness
        // offset. A measurement axis is not a plane normal: using it here
        // collapses the purple-grip drag basis. Preserve the witness side for
        // negative values as well; a zero span only needs a stable plane.
        auto span = zima::kernel::Vec3{
            witness_second.x - witness_first.x,
            witness_second.y - witness_first.y,
            witness_second.z - witness_first.z};
        if (placement_vec_is_zero(span)) span = dimension_direction;
        result.back().plane_normal = placement_vec_normalized(
            placement_vec_cross(span, line_offset));
    };

    if (!state.constrained_axes[0]) {
        append("parameter:x", {}, {object.origin.x, 0.0, 0.0},
            {0.0, -8.0, 0.0}, object.origin.x, {1.0, 0.0, 0.0});
    }
    if (!state.constrained_axes[1]) {
        append("parameter:y", {object.origin.x, 0.0, 0.0},
            {object.origin.x, object.origin.y, 0.0},
            {8.0, 0.0, 0.0}, object.origin.y, {0.0, 1.0, 0.0});
    }
    if (!state.constrained_axes[2]) {
        append("parameter:z",
            {object.origin.x, object.origin.y, 0.0}, object.origin,
            {8.0, 0.0, 0.0}, object.origin.z, {0.0, 0.0, 1.0});
    }

    // Multiple plane references define a natural local frame around the
    // constrained point. Their normals are better witnesses for one another
    // than each face's independently persisted FRONT axis: pairing two
    // constraint normals keeps the dimension in a principal plane of the
    // actual definition (not on an arbitrary plane floating through space).
    std::vector<zima::kernel::Vec3> constraint_normals;
    for (const auto& reference : object.references) {
        if (reference.orientation_only || reference.use_angle ||
            (reference.owner_id.empty() && reference.semantic_key.empty())) {
            continue;
        }
        if (const auto plane = placement_contact_plane(reference, geometry, object.origin)) {
            constraint_normals.push_back(plane->normal);
        }
        if (constraint_normals.size() == 3) break;
    }

    std::size_t position_index{};
    for (const auto& reference : object.references) {
        if (reference.orientation_only ||
            (reference.owner_id.empty() && reference.semantic_key.empty())) {
            continue;
        }
        const std::size_t current_index = position_index++;
        if (reference.use_angle && current_index<3) {
            const auto frame=cylindrical_angle_frame(reference,object.references,geometry);
            if (!frame) continue;
            const auto center=placement_vec_add(frame->axis_origin,placement_vec_scale(frame->axis,
                placement_vec_dot(placement_vec_sub(object.origin,frame->axis_origin),frame->axis)));
            const double station=placement_vec_dot(placement_vec_sub(object.origin,frame->axis_origin),frame->axis);
            const double radius=frame->radius+frame->slope*station+8.;
            const auto plane_zero=placement_vec_cross(frame->axis,frame->zero);
            const double displayed=placement_reference_display_value(reference);
            result.push_back({center,center,placement_vec_add(center,placement_vec_scale(plane_zero,radius)),
                placement_vec_add(center,placement_vec_scale(frame->radial,radius)),displayed,
                {object.id,"parameter:reference_offset:"+std::to_string(current_index),{}},{}," °"});
            auto& dimension=result.back();
            dimension.kind=kernel::ViewerDimensionKind::Angular;
            dimension.plane_normal=frame->axis;
            dimension.sweep_degrees=displayed;
            dimension.value_lock_key="reference_offset:"+std::to_string(current_index);
            continue;
        }
        if (current_index >= 3 || !reference.supports_offset ||
            std::abs(reference.offset) <= 1.0e-12) continue;
        const auto plane = placement_contact_plane(reference, geometry, object.origin);
        if (!plane) continue;

        const auto normal = plane->normal;
        const zima::kernel::Vec3 plane_point{
            object.origin.x - normal.x * reference.offset,
            object.origin.y - normal.y * reference.offset,
            object.origin.z - normal.z * reference.offset};
        // Keep the complete offset dimension in a natural plane of its
        // reference: measurement follows the plane normal and both witness
        // lines follow the persisted in-plane FRONT direction. A global
        // X/Y fallback made dimensions of oblique planes appear suspended
        // arbitrarily in 3D space.
        auto front = placement_vec_normalized(plane->front);
        const auto dot = [](const zima::kernel::Vec3& left,
                            const zima::kernel::Vec3& right) {
            return left.x * right.x + left.y * right.y + left.z * right.z;
        };
        // Prefer the next independent constraint normal projected into this
        // reference plane. Try all peers so parallel/repeated planes still
        // fall back cleanly to the persisted FRONT direction.
        for (std::size_t step = 1; step < constraint_normals.size(); ++step) {
            const auto& peer = constraint_normals[
                (current_index + step) % constraint_normals.size()];
            const double parallel = dot(peer, normal);
            zima::kernel::Vec3 candidate{
                peer.x - normal.x * parallel,
                peer.y - normal.y * parallel,
                peer.z - normal.z * parallel};
            const double length = std::sqrt(dot(candidate, candidate));
            if (length <= 1.0e-9) continue;
            front = {candidate.x / length, candidate.y / length,
                     candidate.z / length};
            break;
        }
        const zima::kernel::Vec3 line_offset{
            front.x * 8.0, front.y * 8.0, front.z * 8.0};
        append("parameter:reference_offset:" +
                std::to_string(current_index),
            plane_point, object.origin, line_offset,
            reference.offset, normal, {reference.semantic_key});
    }
    return result;
}

std::vector<zima::kernel::ViewerDimension> container_placement_dimensions(
    const std::string& owner_id, const Placement& placement,
    const zima::kernel::ViewerReferenceGeometry& geometry) {
    ConstructionObject point;
    point.id = owner_id;
    point.kind = ConstructionKind::Point;
    point.origin = {placement.x, placement.y, placement.z};
    point.references = placement.references;
    auto result = construction_point_dimensions(point, geometry);
    for (auto& dimension : result) {
        constexpr std::string_view parameter_prefix{"parameter:"};
        if (dimension.reference.semantic_key.starts_with(parameter_prefix)) {
            dimension.reference.semantic_key = "parameter:placement:" +
                dimension.reference.semantic_key.substr(parameter_prefix.size());
        }
        if (dimension.value_lock_key.starts_with("reference_offset:"))
            dimension.value_lock_key="placement:"+dimension.value_lock_key;
    }
    const bool orientation_from_reference = std::any_of(
        placement.references.begin(), placement.references.end(),
        [](const auto& reference) {
            return reference.orientation_drives_rotation;
        });
    const zima::kernel::Vec3 origin{
        placement.x, placement.y, placement.z};
    const auto orientation_state = orientation_constraint_state(
        placement.references, geometry, true, origin);
    const std::array absolute_angles{placement.absolute_rotation_x,
        placement.absolute_rotation_y, placement.absolute_rotation_z};
    const std::array correction_angles{placement.rotation_offset_x,
        placement.rotation_offset_y, placement.rotation_offset_z};
    std::array<double, 3> angles{};
    for (std::size_t index = 0; index < angles.size(); ++index) {
        angles[index] = orientation_from_reference &&
                orientation_state.constrained_axes[index]
            ? correction_angles[index] : absolute_angles[index];
    }
    const std::array canonical_axes{
        zima::kernel::Vec3{1.0, 0.0, 0.0},
        zima::kernel::Vec3{0.0, 1.0, 0.0},
        zima::kernel::Vec3{0.0, 0.0, 1.0}};
    const std::array canonical_first_rays{
        zima::kernel::Vec3{0.0, 1.0, 0.0},
        zima::kernel::Vec3{0.0, 0.0, 1.0},
        zima::kernel::Vec3{1.0, 0.0, 0.0}};
    // Correction values are rotations in the container's local frame after
    // FRONT/BACK and the in-plane quarter turn. Their dimension arcs must
    // follow that same frame; drawing them around the fixed world XYZ axes
    // made the indicated plane disagree with the actual correction after
    // either orientation control was used.
    const auto correction_frame = placement_rotation_matrix_from_euler_degrees(
        placement_apply_view_orientation_degrees(
            {placement.absolute_rotation_x, placement.absolute_rotation_y,
             placement.absolute_rotation_z},
            placement.orientation_back, placement.orientation_quarter_turns,
            {}));
    // Linear placement dimensions use an 8 mm witness offset. Put RX/RY/RZ
    // in visibly separate, nested angular bands so a degree value cannot be
    // mistaken for an adjacent length and the three arcs do not paint over
    // one another.
    constexpr std::array radii{18.0, 22.0, 26.0};
    constexpr std::array keys{
        "parameter:placement:rotation_x",
        "parameter:placement:rotation_y",
        "parameter:placement:rotation_z"};
    constexpr std::array labels{"RX = ", "RY = ", "RZ = "};
    for (std::size_t index = 0; index < angles.size(); ++index) {
        const double degrees = angles[index];
        if (std::abs(degrees) <= 1.0e-9) continue;
        const double radians = degrees * std::numbers::pi / 180.0;
        const bool correction_dimension = orientation_from_reference &&
            orientation_state.constrained_axes[index];
        // The orientation uses Rz * Ry * Rx. Each angular band follows
        // the rotations outside its own factor: RX follows Rz*Ry, RY
        // follows Rz, and RZ keeps the parent frame. This is also true
        // inside the local correction frame.
        const auto& parameters = correction_dimension ? correction_angles : absolute_angles;
        const auto outer_rotation = placement_rotation_matrix_from_euler_degrees({
            0.0, index == 0 ? parameters[1] : 0.0,
            index < 2 ? parameters[2] : 0.0});
        const auto dimension_frame = correction_dimension
            ? placement_rotation_matrix_multiply(correction_frame, outer_rotation)
            : outer_rotation;
        const auto axis = placement_transform_direction(dimension_frame, canonical_axes[index]);
        const auto first = placement_transform_direction(dimension_frame, canonical_first_rays[index]);
        const zima::kernel::Vec3 cross{
            axis.y*first.z-axis.z*first.y,
            axis.z*first.x-axis.x*first.z,
            axis.x*first.y-axis.y*first.x};
        const zima::kernel::Vec3 rotated{
            first.x*std::cos(radians) + cross.x*std::sin(radians),
            first.y*std::cos(radians) + cross.y*std::sin(radians),
            first.z*std::cos(radians) + cross.z*std::sin(radians)};
        const zima::kernel::Vec3 first_tip{
            origin.x + first.x*radii[index],
            origin.y + first.y*radii[index],
            origin.z + first.z*radii[index]};
        const zima::kernel::Vec3 second_tip{
            origin.x + rotated.x*radii[index],
            origin.y + rotated.y*radii[index],
            origin.z + rotated.z*radii[index]};
        result.push_back({origin, origin, first_tip, second_tip, degrees,
            {owner_id, keys[index], {}}, labels[index], " °"});
        auto& dimension = result.back();
        dimension.kind = zima::kernel::ViewerDimensionKind::Angular;
        dimension.plane_normal = axis;
        dimension.sweep_degrees = degrees;
        dimension.value_lock_key=std::string("placement:")+(correction_dimension?"rotation_offset_":"rotation_")+
            (index==0?"x":index==1?"y":"z");
    }
    return result;
}

int point_constraint_remaining_dof(
    const std::vector<ConstructionReference>& references,
    const zima::kernel::ViewerReferenceGeometry& geometry,
    const zima::kernel::Vec3& origin) {
    return point_constraint_state(references, geometry, origin).remaining_dof;
}

bool construction_reference_is_point(
    const ConstructionReference& reference,
    const zima::kernel::ViewerReferenceGeometry& geometry) {
    return placement_reference_point(reference,geometry).has_value();
}

OrientationConstraintState orientation_constraint_state(
    const std::vector<ConstructionReference>& references,
    const zima::kernel::ViewerReferenceGeometry& geometry,
    bool marked_only, const zima::kernel::Vec3& orientation_origin) {
    std::vector<const ConstructionReference*> positional;
    for (const auto& ref : references) if (!ref.orientation_only) positional.push_back(&ref);
    if (positional.size() >= 3) {
        const auto a=placement_reference_point(*positional[0],geometry);
        const auto b=placement_reference_point(*positional[1],geometry);
        const auto c=placement_reference_point(*positional[2],geometry);
        if (a && b && c && placement_directions_independent(placement_vec_sub(*b,*a),placement_vec_sub(*c,*a)))
            return {0,{true,true,true}};
    }
    const auto directions = placement_resolve_directions(references, geometry, orientation_origin, marked_only);
    OrientationConstraintState state;
    if (!directions.front && !directions.top) return state;
    state.remaining_dof = directions.front && directions.top ? 0 : 1;
    state.constrained_axes = {true, true, true};
    if (state.remaining_dof) state.constrained_axes[directions.front ? 1 : 2] = false;
    return state;
}

int orientation_constraint_remaining_dof(
    const std::vector<ConstructionReference>& references,
    const zima::kernel::ViewerReferenceGeometry& geometry,
    bool marked_only, const zima::kernel::Vec3& orientation_origin) {
    return orientation_constraint_state(
        references, geometry, marked_only, orientation_origin).remaining_dof;
}

zima::kernel::ViewerMesh PartDocument::place_body_mesh(zima::kernel::ViewerMesh mesh, const std::string& body_id) const {
    const auto* body = body_history.find(body_id);
    if (!body) throw std::invalid_argument("Body does not exist");
    return body_placed_mesh(std::move(mesh), body->scope);
}

const BodyHistory* PartDocument::body_owner_for_object(const std::string& id) const {
    if (const auto* body = body_history.owner(id)) return body;
    for(const auto& row:body_properties)
        if(id==row.id||id==row.id+":origin")return body_history.find(row.body_id);
    for (const auto& body : body_history.bodies()) {
        if (id == body.scope.id || id == body.origin().id) return &body;
    }
    const auto owns_construction = [&](const auto& self, const ConstructionObject& object) -> bool {
        if (id == object.id || id == object.entity_id || id == object.container_origin.id) return true;
        return std::ranges::any_of(object.curve_points, [&](const auto& child) { return self(self, child); });
    };
    for (const auto& object : constructions)
        if (owns_construction(owns_construction, object)) return body_history.owner(object.id);
    for (const auto& container : history)
        if (id == container.id || id == container.feature_id || id == container.container_origin.id ||
            (container.feature_kind == FeatureKind::SheetTransition && id==container.sheet_transition.end_origin_id) ||
            (container.feature_kind == FeatureKind::Sweep3D && owns_construction(owns_construction, container.sweep3d.path)))
            return body_history.owner(container.id);
    for (const auto& sketch : sketches)
        if (id == sketch.id) return body_history.owner(sketch.owner_container_id.empty() ? sketch.id : sketch.owner_container_id);
    for(const auto& container:history)if(container.feature_kind==FeatureKind::GeneralSurface||container.feature_kind==FeatureKind::Loft) {
        for(const auto& boundary:container.feature_kind==FeatureKind::Loft?container.loft.sketches:container.general_surface.boundaries) {
            if(boundary.curve&&owns_construction(owns_construction,*boundary.curve))return body_history.owner(container.id);
            if(!boundary.sketch_serialized.empty()&&sketcher::Sketch::from_serialized(boundary.sketch_serialized).id==id)return body_history.owner(container.id);
            if(boundary.sketch_feature) {
                const auto& owned=*boundary.sketch_feature;
                if(id==owned.id||id==owned.feature_id||id==owned.container_origin.id||
                    std::ranges::any_of(owned.container_origin.children,[&](const auto& child){return child.id==id;}))return body_history.owner(container.id);
            }
        }
    }
    for(const auto& container:history)if(container.feature_kind==FeatureKind::Bend)
        for(const auto& data:container.bend.auxiliary_sketches)
            if(!data.empty()&&zima::sketcher::Sketch::from_serialized(data).id==id)return body_history.owner(container.id);
    for(const auto& container:history)if(container.feature_kind==FeatureKind::DerivedCopy&&
            !container.derived_copy.path_sketch.empty()&&
            zima::sketcher::Sketch::from_serialized(container.derived_copy.path_sketch).id==id)
        return body_history.owner(container.id);
    return nullptr;
}

zima::kernel::ViewerReferenceGeometry PartDocument::sketch_reference_geometry_for(
    const zima::sketcher::Sketch& sketch, zima::kernel::ViewerReferenceGeometry geometry) const {
    const auto* body = body_owner_for_object(sketch.owner_container_id.empty()
        ? sketch.id : sketch.owner_container_id);
    if (!body) return geometry;
    return transform_reference_geometry(std::move(geometry),
        body->scope.translation(), body->scope.rotation_degrees());
}

PartDocument PartDocument::body_document(const std::string& body_id) const {
    const auto* body = body_history.find(body_id);
    if (!body) throw std::invalid_argument("Body does not exist");
    auto result = *this;
    result.body_history = {};
    // Document annotations are already in document coordinates. A temporary
    // body carrier must not duplicate or transform them as body-local data.
    result.symbol_annotations.clear();
    // This temporary calculation carrier owns no Part-level motion authoring.
    result.flexibility.clear();
    // Analysis frames belong to a history boundary. A transient Body carrier
    // keeps only its own records, expressed in its local coordinate frame.
    std::erase_if(result.body_properties,[&](const auto& row){return row.body_id!=body_id;});
    if(!result.body_properties.empty()) {
        const auto body_rotation=placement_rotation_matrix_from_euler_degrees(body->scope.rotation_degrees());
        auto inverse_rotation=body_rotation;
        for(int i=0;i<3;++i)for(int j=0;j<3;++j)inverse_rotation[i][j]=body_rotation[j][i];
        for(auto& row:result.body_properties) {
            row.body_id.clear();
            if(row.integrals)row.integrals->centroid=placement_inverse_transform_point(body_rotation,body->scope.translation(),row.integrals->centroid);
            if(row.surface_centroid)*row.surface_centroid=placement_inverse_transform_point(body_rotation,body->scope.translation(),*row.surface_centroid);
            row.rotation_degrees=placement_euler_degrees_from_rotation_matrix(placement_rotation_matrix_multiply(
                inverse_rotation,placement_rotation_matrix_from_euler_degrees(row.rotation_degrees)));
        }
    }
    result.document_id = body_id;
    result.name = body->name;
    result.history_order = body->entries;
    result.history_cursor = body->cursor;
    std::map<std::string, std::size_t> order;
    for (std::size_t index = 0; index < body->entries.size(); ++index) order.emplace(body->entries[index].id, index);
    std::erase_if(result.history, [&](const auto& feature) { return !order.contains(feature.id); });
    std::erase_if(result.constructions, [&](const auto& object) { return !order.contains(object.id); });
    std::erase_if(result.sketches, [&](const auto& sketch) {
        return !order.contains(sketch.owner_container_id.empty() ? sketch.id : sketch.owner_container_id);
    });
    std::ranges::sort(result.history, [&](const auto& a, const auto& b) { return order.at(a.id) < order.at(b.id); });
    std::ranges::sort(result.constructions, [&](const auto& a, const auto& b) { return order.at(a.id) < order.at(b.id); });
    return result;
}

zima::kernel::ViewerReferenceGeometry PartDocument::body_origin_reference_geometry() const {
    zima::kernel::ViewerReferenceGeometry result;
    for (const auto& body : body_history.bodies()) {
        if(body.kind()!=BodyKind::Material)continue;
        PartDocument carrier;
        carrier.document_id = body.scope.id;
        auto origin = transform_reference_geometry(carrier.origin_viewer_mesh().original_references,
            body.scope.translation(), body.scope.rotation_degrees(), false);
        append_reference_geometry(result, origin);
    }
    return result;
}

ConstructionObject* PartDocument::find_construction(const std::string& id) {
    for (auto& object : constructions) {
        if (object.id == id) return &object;
        const auto child = std::find_if(object.curve_points.begin(),
            object.curve_points.end(),
            [&](const auto& point) { return point.id == id; });
        if (child != object.curve_points.end()) return &*child;
    }
    return nullptr;
}

const ConstructionObject* PartDocument::find_construction(
    const std::string& id) const {
    for (const auto& object : constructions) {
        if (object.id == id) return &object;
        const auto child = std::find_if(object.curve_points.begin(),
            object.curve_points.end(),
            [&](const auto& point) { return point.id == id; });
        if (child != object.curve_points.end()) return &*child;
    }
    return nullptr;
}

zima::kernel::ViewerReferenceGeometry
PartDocument::construction_reference_geometry_for(
    const std::string& object_id,
    zima::kernel::ViewerReferenceGeometry source_geometry) const {
    append_cached_external_placement_geometry(*this,source_geometry);
    if (const auto* body = body_owner_for_object(object_id)) {
        append_reference_geometry(source_geometry, body_origin_reference_geometry());
        source_geometry = transform_reference_geometry(std::move(source_geometry),
            body->scope.translation(), body->scope.rotation_degrees());
    }
    for (const auto& object : constructions) {
        const auto child = std::find_if(object.curve_points.begin(),
            object.curve_points.end(),
            [&](const auto& point) { return point.id == object_id; });
        if (child == object.curve_points.end()) continue;
        // A child Point may explicitly use its owning Curve's local Origin.
        // Publish that editing frame into the same reference universe before
        // converting every candidate into Curve-local coordinates.
        PartDocument carrier;
        carrier.constructions.push_back(object);
        const auto local_origin_mesh =
            carrier.construction_viewer_mesh(object.id).original_references;
        const auto append = [](auto& target, const auto& source) {
            const auto base = static_cast<std::uint32_t>(target.vertices.size());
            target.vertices.insert(target.vertices.end(),
                source.vertices.begin(), source.vertices.end());
            for (const auto index : source.triangles)
                target.triangles.push_back(base + index);
            target.triangle_references.insert(target.triangle_references.end(),
                source.triangle_references.begin(),
                source.triangle_references.end());
            target.edges.insert(target.edges.end(),
                source.edges.begin(), source.edges.end());
            target.points.insert(target.points.end(),
                source.points.begin(), source.points.end());
            target.axes.insert(target.axes.end(),
                source.axes.begin(), source.axes.end());
        };
        append(source_geometry, local_origin_mesh);
        return transform_reference_geometry(
            std::move(source_geometry), object.origin, object.rotation);
    }
    return source_geometry;
}

zima::kernel::ViewerMesh PartDocument::origin_viewer_mesh(
    double reference_scene_size) const {
    zima::kernel::ViewerMesh mesh;
    const auto normalized = [](zima::kernel::Vec3 value) {
        const double length = std::sqrt(value.x * value.x + value.y * value.y +
                                        value.z * value.z);
        return zima::kernel::Vec3{value.x / length, value.y / length,
                                  value.z / length};
    };
    const auto cross = [](const auto& a, const auto& b) {
        return zima::kernel::Vec3{a.y * b.z - a.z * b.y,
                                  a.z * b.x - a.x * b.z,
                                  a.x * b.y - a.y * b.x};
    };
    const std::string origin_id = document_id + ":origin";
    const zima::kernel::Vec3 zero{};
    mesh.points.push_back({zero, {origin_id, "origin:point", {}},
                           name + " · Origin"});
    mesh.original_references.points.push_back(
        {zero, {origin_id, "origin:point", {}}});
    // Origin's on-screen size must never change with the model/scene size
    // or camera zoom -- see kDocumentOriginPlaneSize's comment.
    // `reference_scene_size` is intentionally unused here.
    (void)reference_scene_size;
    const double origin_plane_size = kDocumentOriginPlaneSize;
    const double origin_axis_length = origin_plane_size * 0.5;
    for (const auto& [key, direction] : std::array{
             std::pair{"x", zima::kernel::Vec3{1.0, 0.0, 0.0}},
             std::pair{"y", zima::kernel::Vec3{0.0, 1.0, 0.0}},
             std::pair{"z", zima::kernel::Vec3{0.0, 0.0, 1.0}}}) {
        zima::kernel::ViewerAxis axis{
            zero, direction, origin_axis_length,
            {origin_id, std::string("origin:axis:") + key, {}}};
        axis.label = key;
        mesh.axes.push_back(axis);
        mesh.original_references.axes.push_back(std::move(axis));
    }
    const auto append_origin_plane = [&](const char* key,
            zima::kernel::Vec3 first, zima::kernel::Vec3 second) {
        // Matches Python's datum_plane_mesh: half = size * 0.5.
        const double half = origin_plane_size * 0.5;
        const std::array corners{
            zima::kernel::Vec3{-half * first.x - half * second.x,
                               -half * first.y - half * second.y,
                               -half * first.z - half * second.z},
            zima::kernel::Vec3{ half * first.x - half * second.x,
                                half * first.y - half * second.y,
                                half * first.z - half * second.z},
            zima::kernel::Vec3{ half * first.x + half * second.x,
                                half * first.y + half * second.y,
                                half * first.z + half * second.z},
            zima::kernel::Vec3{-half * first.x + half * second.x,
                               -half * first.y + half * second.y,
                               -half * first.z + half * second.z}};
        const std::string semantic = std::string("origin:plane:") + key;
        mesh.edges.push_back({{corners[0], corners[1], corners[2], corners[3],
                               corners[0]}, {origin_id, semantic, {}}, false, true});
        auto& references = mesh.original_references;
        const auto offset = static_cast<std::uint32_t>(references.vertices.size());
        references.vertices.insert(
            references.vertices.end(), corners.begin(), corners.end());
        references.triangles.insert(references.triangles.end(),
            {offset, offset + 1, offset + 2, offset, offset + 2, offset + 3});
        kernel::FaceReference reference{origin_id,semantic,{}};
        auto plane=std::make_shared<kernel::SurfaceGeometry>();
        plane->kind=kernel::SurfaceGeometry::Kind::Plane;
        plane->axis=placement_vec_cross(first,second);plane->radial=first;
        // Exact datum metadata for Assembly mates; preserve the existing
        // shared container-placement capabilities and frame contract.
        reference.contour_surface=std::move(plane);
        references.triangle_references.insert(references.triangle_references.end(),2,reference);
    };
    append_origin_plane("xy", {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0});
    append_origin_plane("yz", {0.0, 1.0, 0.0}, {0.0, 0.0, 1.0});
    append_origin_plane("xz", {1.0, 0.0, 0.0}, {0.0, 0.0, -1.0});
    return mesh;
}

zima::kernel::ViewerReferenceGeometry
PartDocument::history_origin_reference_geometry_before(
        const std::string& container_id, double reference_scene_size) const {
    zima::kernel::ViewerReferenceGeometry result;
    const auto local_origin = [&](const HistoryContainer& container) {
        PartDocument carrier;
        carrier.document_id = container.id;
        carrier.name = container.name;
        return transform_reference_geometry(
            carrier.origin_viewer_mesh(reference_scene_size).original_references,
            {container.placement.x, container.placement.y, container.placement.z},
            {container.placement.rotation_x, container.placement.rotation_y,
             container.placement.rotation_z}, false);
    };
    // A derived solid owns the transformed source Origins of its actual
    // generated occurrences.  Its separate, ordinary container Origin remains
    // the definition frame for Pattern/Mirror itself.  Keeping those two roles
    // distinct also prevents a nested Pattern from copying the definition
    // frame as if it were source geometry.
    std::unordered_map<std::string,zima::kernel::ViewerReferenceGeometry>
        generated_origin_cache;
    std::unordered_set<std::string> resolving_origins;
    const auto generated_origins = [&](const auto& self,
            const HistoryContainer& container)
            -> zima::kernel::ViewerReferenceGeometry {
        if (const auto found = generated_origin_cache.find(container.id);
            found != generated_origin_cache.end()) return found->second;
        zima::kernel::ViewerReferenceGeometry generated;
        if (container.suppressed || !container.placement.reference_valid ||
            !resolving_origins.insert(container.id).second) return generated;
        if (container.feature_kind != FeatureKind::DerivedCopy) {
            generated = local_origin(container);
        } else if (container.derived_copy.reference_valid) {
            try {
                for (const auto& source_id : container.derived_copy.source_ids) {
                    const auto* source = find_container(source_id);
                    if (!source) continue;
                    const auto source_origins = self(self, *source);
                    if (container.derived_copy.pattern) {
                        const auto pattern = zima::kernel::validated_pattern(
                            *container.derived_copy.pattern);
                        for (unsigned index = 1; index < pattern.count; ++index) {
                            if(!zima::kernel::pattern_copy_enabled(pattern,index))continue;
                            zima::kernel::ViewerMesh packet;
                            packet.original_references = source_origins;
                            append_reference_geometry(generated,
                                zima::kernel::pattern_copy_mesh(std::move(packet),
                                    pattern, index, container.container_origin.id)
                                    .original_references);
                        }
                    } else {
                        zima::kernel::ViewerMesh packet;
                        packet.original_references = source_origins;
                        append_reference_geometry(generated,
                            zima::kernel::mirrored_viewer_mesh(std::move(packet),
                                container.derived_copy.resolved_plane,
                                container.container_origin.id)
                                .original_references);
                    }
                }
            } catch (const std::invalid_argument&) {
                // An invalid pending copy keeps its own editable Origin but
                // must not publish references for occurrences it cannot make.
                generated = {};
            }
        }
        resolving_origins.erase(container.id);
        generated_origin_cache.emplace(container.id, generated);
        return generated;
    };
    for (const auto& container : history) {
        if (!container_id.empty() && container.id == container_id) break;
        if (!container.placement.reference_valid || container.suppressed) continue;
        auto origin = local_origin(container);
        auto copied_origins = container.feature_kind == FeatureKind::DerivedCopy
            ? generated_origins(generated_origins, container)
            : zima::kernel::ViewerReferenceGeometry{};
        if (const auto* body = body_history.owner(container.id)) {
            origin = transform_reference_geometry(std::move(origin),
                body->scope.translation(), body->scope.rotation_degrees(), false);
            copied_origins = transform_reference_geometry(std::move(copied_origins),
                body->scope.translation(), body->scope.rotation_degrees(), false);
        }
        append_reference_geometry(result, std::move(origin));
        append_reference_geometry(result, std::move(copied_origins));
        if(container.feature_kind==FeatureKind::SheetTransition){
            auto end=sheet_transition_end_references(container);
            if(const auto* body=body_history.owner(container.id))end=transform_reference_geometry(std::move(end),body->scope.translation(),body->scope.rotation_degrees(),false);
            append_reference_geometry(result,std::move(end));
        }
        if(container.feature_kind==FeatureKind::SheetFromBody&&
                !container.sheet_from_body.boundary_graph.empty()) {
            auto boundary=load_viewer_reference_geometry(
                nlohmann::json::parse(container.sheet_from_body.boundary_graph));
            if(const auto* body=body_history.owner(container.id))
                boundary=transform_reference_geometry(std::move(boundary),
                    body->scope.translation(),body->scope.rotation_degrees(),false);
            append_reference_geometry(result,std::move(boundary));
        }

    }
    append_reference_geometry(result,body_properties_reference_geometry(*this,container_id));
    return result;
}

zima::kernel::ViewerReferenceGeometry PartDocument::sketch_placement_reference_geometry(
        const std::string& before) const {
    zima::kernel::ViewerReferenceGeometry result;
    const auto boundary=std::ranges::find(history_order,before,&PartHistoryEntry::id);
    const auto limit=before.empty()?history_order.size():boundary==history_order.end()
        ?effective_history_cursor():static_cast<std::size_t>(boundary-history_order.begin());
    const auto append_sketch=[&](const zima::sketcher::Sketch& sketch,const std::string& owner) {
        if(sketch.suppressed)return;
        if(owner==before)return;
        const auto entry=std::ranges::find(history_order,owner,&PartHistoryEntry::id);
        if(!before.empty() && (entry==history_order.end() || static_cast<std::size_t>(entry-history_order.begin())>=limit))return;
        const auto* feature=find_container(owner);
        if(feature&&feature->suppressed)return;
        auto geometry=pattern_sketch_reference_geometry(sketch);
        if(feature&&feature->feature_kind==FeatureKind::Sweep2D)
            for(auto& edge:geometry.edges)edge.display_owner_id=owner;
        if(const auto* body=body_owner_for_object(owner))geometry=transform_reference_geometry(
            std::move(geometry),body->scope.translation(),body->scope.rotation_degrees(),false);
        append_reference_geometry(result,geometry);
    };
    for(const auto& sketch:sketches)append_sketch(sketch,sketch.owner_container_id.empty()?sketch.id:sketch.owner_container_id);
    // Opening profiles are generated parameter diagrams in feature-local
    // coordinates, not independently placed user Sketches.
    for(const auto& container:history)if(container.feature_kind!=FeatureKind::Hole &&
            container.feature_kind!=FeatureKind::Thread) {
        if(container.feature_kind==FeatureKind::GeneralSurface||container.feature_kind==FeatureKind::Loft) {
            const auto parent=container.feature_kind==FeatureKind::Loft?loft_sketch_editor_carrier(container):container;
            for(const auto& boundary:parent.general_surface.boundaries)
                if(boundary.sketch_feature)append_sketch(general_surface_display_sketch(parent,boundary),container.id);
        }else visit_feature_sketches(container,[&](const auto& data,std::size_t) {
            append_sketch(zima::sketcher::Sketch::from_serialized(data),container.id);
        });
    }
    return result;
}

double viewer_mesh_bounds_diagonal(const zima::kernel::ViewerMesh& mesh) {
    bool has_bounds = false;
    zima::kernel::Vec3 min_point{};
    zima::kernel::Vec3 max_point{};
    const auto include = [&](const zima::kernel::Vec3& point) {
        if (!has_bounds) {
            min_point = max_point = point;
            has_bounds = true;
            return;
        }
        min_point.x = std::min(min_point.x, point.x);
        min_point.y = std::min(min_point.y, point.y);
        min_point.z = std::min(min_point.z, point.z);
        max_point.x = std::max(max_point.x, point.x);
        max_point.y = std::max(max_point.y, point.y);
        max_point.z = std::max(max_point.z, point.z);
    };
    for (const auto& vertex : mesh.vertices) include(vertex);
    for (const auto& edge : mesh.edges) {
        if (edge.reference.semantic_key.starts_with("origin:")) continue;
        for (const auto& point : edge.points) include(point);
    }
    for (const auto& point : mesh.points) {
        if (point.reference.semantic_key.starts_with("origin:")) continue;
        include(point.position);
    }
    for (const auto& axis : mesh.axes) {
        if (axis.reference.semantic_key.starts_with("origin:")) continue;
        include(axis.point);
        include({axis.point.x + axis.direction.x * axis.display_length,
                 axis.point.y + axis.direction.y * axis.display_length,
                 axis.point.z + axis.direction.z * axis.display_length});
    }
    if (!has_bounds) return 0.0;
    return std::sqrt(
        (max_point.x - min_point.x) * (max_point.x - min_point.x) +
        (max_point.y - min_point.y) * (max_point.y - min_point.y) +
        (max_point.z - min_point.z) * (max_point.z - min_point.z));
}

zima::kernel::ViewerMesh PartDocument::construction_viewer_mesh(
    const std::string& editing_object_id, double reference_scene_size,
    bool show_sweep_stations, const std::set<std::string>& excluded_features) const {
    if (!body_history.bodies().empty()) {
        zima::kernel::ViewerMesh result;
        for (const auto& body : body_history.bodies()) {
            if(body.kind()!=BodyKind::Material)continue;
            auto carrier = body_document(body.scope.id);
            append_body_mesh(result, body_placed_mesh(
                carrier.construction_viewer_mesh(editing_object_id, reference_scene_size, show_sweep_stations, excluded_features), body.scope));
        }
        for(const auto& annotation:symbol_annotations)append_body_mesh(result,annotation.viewer_mesh());
        return result;
    }
    // Origin sizing no longer depends on scene size (see
    // kDocumentOriginPlaneSize's comment); this parameter is kept only for
    // source compatibility with existing call sites.
    (void)reference_scene_size;
    zima::kernel::ViewerMesh mesh;
    const auto normalized = [](zima::kernel::Vec3 value) {
        const double length = std::sqrt(value.x * value.x + value.y * value.y +
                                        value.z * value.z);
        return zima::kernel::Vec3{value.x / length, value.y / length,
                                  value.z / length};
    };
    const auto cross = [](const auto& a, const auto& b) {
        return zima::kernel::Vec3{a.y * b.z - a.z * b.y,
                                  a.z * b.x - a.x * b.z,
                                  a.x * b.y - a.y * b.x};
    };
    const auto rotated = [](zima::kernel::Vec3 value,
                            const zima::kernel::Vec3& rotation) {
        constexpr double radians = std::numbers::pi / 180.0;
        const double cx = std::cos(rotation.x * radians);
        const double sx = std::sin(rotation.x * radians);
        const double cy = std::cos(rotation.y * radians);
        const double sy = std::sin(rotation.y * radians);
        const double cz = std::cos(rotation.z * radians);
        const double sz = std::sin(rotation.z * radians);
        value = {value.x, cx * value.y - sx * value.z,
            sx * value.y + cx * value.z};
        value = {cy * value.x + sy * value.z, value.y,
            -sy * value.x + cy * value.z};
        return zima::kernel::Vec3{cz * value.x - sz * value.y,
            sz * value.x + cz * value.y, value.z};
    };
    for (const auto& object : constructions) {
        const bool editing = editing_object_id == object.id;
        if (!editing && removed_reference_states.contains(object.id)) continue;
        // A container that is not yet fully referenced (still being defined)
        // must keep its editing-mode Origin visible for every reference the
        // user has already entered, exactly like Python's origin/plane
        // exposure which is independent of the placement's resolved state.
        // Only fully-invalid *non-editing* containers, or explicitly
        // suppressed ones, are skipped entirely.
        if (object.suppressed) continue;
        // Every container's own editing-mode Origin (axes + FRONT/TOP/...
        // planes) is sized from kContainerOriginPlaneSize, the same for every
        // ConstructionKind and completely independent of the scene/model size
        // or camera zoom -- exactly like the document's own Origin, just a
        // distinct size so the two are visually told apart. The axes use the
        // plane half-extent, keeping every arrow tip on the rectangle edge.
        // Deriving
        // either from `reference_scene_size` made both grow/shrink every
        // time the camera's fit-to-view radius changed for an unrelated
        // reason (new body, a construction reference resolving to real
        // feature geometry, etc.), which was the long-running reported bug.
        // Arrowheads remain screen-space renderer geometry. Python shows
        // this preview for *every* container kind while it is the one being
        // edited (see `_append_object_origins`'s
        // `obj.entity_id == editing_object_id` branch), independent of
        // whether the container's own feature geometry has been resolved
        // yet -- an Axis/Plane container that has no reference at all must
        // still show this preview instead of nothing.
        const auto append_editing_origin_frame = [&] {
            const std::string& origin_id = object.container_origin.id;
            const double axis_extent = kContainerOriginPlaneSize * 0.5;
            // `datum_plane_mesh()`'s `size` parameter is the FULL edge
            // length; callers halve it to get corner half-widths (see
            // `origin_viewer_mesh`'s `origin_plane_size * 0.5`).
            const double plane_extent = kContainerOriginPlaneSize * 0.5;
            for (const auto& [key, local_direction] : std::array{
                     std::pair{"x", zima::kernel::Vec3{1.0, 0.0, 0.0}},
                     std::pair{"y", zima::kernel::Vec3{0.0, 1.0, 0.0}},
                     std::pair{"z", zima::kernel::Vec3{0.0, 0.0, 1.0}}}) {
                zima::kernel::ViewerAxis axis{object.origin,
                    rotated(local_direction, object.rotation), axis_extent,
                    {origin_id, std::string("origin:axis:") + key, {}}};
                axis.label = key;
                mesh.axes.push_back(axis);
                mesh.original_references.axes.push_back(std::move(axis));
            }
            const auto append_plane = [&](const char* key,
                    zima::kernel::Vec3 local_first,
                    zima::kernel::Vec3 local_second) {
                const auto first = rotated(local_first, object.rotation);
                const auto second = rotated(local_second, object.rotation);
                const std::array corners{
                    zima::kernel::Vec3{object.origin.x - plane_extent * first.x - plane_extent * second.x,
                        object.origin.y - plane_extent * first.y - plane_extent * second.y,
                        object.origin.z - plane_extent * first.z - plane_extent * second.z},
                    zima::kernel::Vec3{object.origin.x + plane_extent * first.x - plane_extent * second.x,
                        object.origin.y + plane_extent * first.y - plane_extent * second.y,
                        object.origin.z + plane_extent * first.z - plane_extent * second.z},
                    zima::kernel::Vec3{object.origin.x + plane_extent * first.x + plane_extent * second.x,
                        object.origin.y + plane_extent * first.y + plane_extent * second.y,
                        object.origin.z + plane_extent * first.z + plane_extent * second.z},
                    zima::kernel::Vec3{object.origin.x - plane_extent * first.x + plane_extent * second.x,
                        object.origin.y - plane_extent * first.y + plane_extent * second.y,
                        object.origin.z - plane_extent * first.z + plane_extent * second.z}};
                const std::string semantic = std::string("origin:plane:") + key;
                mesh.edges.push_back({{corners[0], corners[1], corners[2], corners[3],
                    corners[0]}, {origin_id, semantic, {}}, false, true});
                auto& references = mesh.original_references;
                const auto offset = static_cast<std::uint32_t>(references.vertices.size());
                references.vertices.insert(
                    references.vertices.end(), corners.begin(), corners.end());
                references.triangles.insert(references.triangles.end(),
                    {offset, offset + 1, offset + 2,
                     offset, offset + 2, offset + 3});
                kernel::FaceReference reference{origin_id,semantic,{}};
                auto plane=std::make_shared<kernel::SurfaceGeometry>();
                plane->kind=kernel::SurfaceGeometry::Kind::Plane;plane->origin=object.origin;
                plane->axis=placement_vec_cross(first,second);plane->radial=first;
                reference.contour_surface=std::move(plane);
                references.triangle_references.insert(references.triangle_references.end(),2,reference);
            };
            append_plane("xy", {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0});
            append_plane("yz", {0.0, 1.0, 0.0}, {0.0, 0.0, 1.0});
            // Canonical signed datum normals are XY=+Z, YZ=+X and XZ=+Y.
            // X cross (-Z) is +Y; using +Z here used to make XZ the lone
            // left-handed exception and forced UI-side flip compensation.
            append_plane("xz", {1.0, 0.0, 0.0}, {0.0, 0.0, -1.0});
            // The editing-preview origin frame also needs its own point
            // marker at the container's origin, exactly like the real
            // document Origin's marker -- otherwise an Axis/Plane under
            // construction shows its three datum axes/planes but no dot at
            // the point they all meet, unlike the main "Počátek dílu" frame.
            // always_visible=true: this must render immediately while the
            // dialog is open, not only when hovered/selected/referenced.
            // A Point container's entity already is this exact marker with
            // the same persisted owner/key. Adding another one here would
            // duplicate both its display geometry and picker candidate.
            if (object.kind != ConstructionKind::Point) {
                mesh.points.push_back(
                    {object.origin, {origin_id, "point", {}}, {}, true});
                mesh.original_references.points.push_back(
                    {object.origin, {origin_id, "point", {}}, {}, true});
            }
        };
        if (object.kind == ConstructionKind::Point) {
            const std::string& origin_id = object.container_origin.id;
            // Point is the intentional container/geometry exception: its one
            // visible marker always represents the Point container itself.
            // Editing may expose the container's auxiliary Origin axes and
            // planes, but must not rename the marker to a nested origin point.
            constexpr std::string_view point_semantic{"point"};
            mesh.points.push_back(
                {object.origin, {origin_id, std::string(point_semantic), {}}, object.name});
            mesh.original_references.points.push_back(
                {object.origin, {origin_id, std::string(point_semantic), {}}});
            if (editing) append_editing_origin_frame();
            continue;
        }
        if (object.kind == ConstructionKind::Curve3D) {
            const bool editing_curve_geometry = editing ||
                std::any_of(object.curve_points.begin(),
                    object.curve_points.end(), [&](const auto& point) {
                        return point.id == editing_object_id;
                    });
            // A child Point is entered in the Curve's local coordinate
            // system.  Keep the parent Curve Origin visible and pickable for
            // the whole child-edit session, alongside the child's own local
            // Origin.  Previously only the child frame was appended, so a
            // newly created Point had no visible indication of the frame its
            // coordinates are actually relative to.
            if (editing_curve_geometry) append_editing_origin_frame();
            const auto parent_rotation =
                placement_rotation_matrix_from_euler_degrees(object.rotation);
            const auto world_point = [&](const zima::kernel::Vec3& local) {
                return placement_transform_point(
                    parent_rotation, object.origin, local);
            };
            const auto append_mesh = [&](const zima::kernel::ViewerMesh& source) {
                const auto vertex_base =
                    static_cast<std::uint32_t>(mesh.vertices.size());
                mesh.vertices.insert(mesh.vertices.end(),
                    source.vertices.begin(), source.vertices.end());
                for (const auto index : source.triangles)
                    mesh.triangles.push_back(vertex_base + index);
                mesh.triangle_references.insert(mesh.triangle_references.end(),
                    source.triangle_references.begin(),
                    source.triangle_references.end());
                mesh.edges.insert(mesh.edges.end(),
                    source.edges.begin(), source.edges.end());
                mesh.points.insert(mesh.points.end(),
                    source.points.begin(), source.points.end());
                mesh.axes.insert(mesh.axes.end(),
                    source.axes.begin(), source.axes.end());
                const auto reference_base = static_cast<std::uint32_t>(
                    mesh.original_references.vertices.size());
                const auto& references = source.original_references;
                mesh.original_references.vertices.insert(
                    mesh.original_references.vertices.end(),
                    references.vertices.begin(), references.vertices.end());
                for (const auto index : references.triangles)
                    mesh.original_references.triangles.push_back(
                        reference_base + index);
                mesh.original_references.triangle_references.insert(
                    mesh.original_references.triangle_references.end(),
                    references.triangle_references.begin(),
                    references.triangle_references.end());
                mesh.original_references.edges.insert(
                    mesh.original_references.edges.end(),
                    references.edges.begin(), references.edges.end());
                mesh.original_references.points.insert(
                    mesh.original_references.points.end(),
                    references.points.begin(), references.points.end());
                mesh.original_references.axes.insert(
                    mesh.original_references.axes.end(),
                    references.axes.begin(), references.axes.end());
            };
            std::vector<zima::kernel::Vec3> local_points;
            local_points.reserve(object.curve_points.size());
            for (const auto& child : object.curve_points) {
                local_points.push_back(child.origin);
                const auto world = world_point(child.origin);
                if (!editing_curve_geometry) {
                    zima::kernel::ViewerPoint point{world,
                        {child.container_origin.id, "point", {}}, {}, true};
                    point.display_owner_id = object.id;
                    mesh.points.push_back(point);
                    mesh.original_references.points.push_back(std::move(point));
                }
                if (editing_curve_geometry) {
                    // Every child Point owns a real local Origin.  The
                    // complete set must remain visible while its parent
                    // Curve is created or edited: connection directions and
                    // future Sweep profiles refer to these per-point axes
                    // and planes.  Rendering only the currently edited Point
                    // made the other persisted frames impossible to inspect
                    // or pick while defining the trajectory.
                    auto displayed_child = child;
                    displayed_child.name=std::to_string(local_points.size());
                    displayed_child.parent_construction_id.clear();
                    displayed_child.origin = world;
                    displayed_child.rotation =
                        placement_euler_degrees_from_rotation_matrix(
                            placement_rotation_matrix_multiply(
                                parent_rotation,
                                placement_rotation_matrix_from_euler_degrees(
                                    child.rotation)));
                    PartDocument carrier;
                    carrier.constructions.push_back(std::move(displayed_child));
                    auto child_mesh = carrier.construction_viewer_mesh(child.id);
                    if (show_sweep_stations) child_mesh.points.clear();
                    append_mesh(child_mesh);
                }
            }

            if (local_points.size() >= 2) {
                Curve3DRoute route;
                try {
                    route = curve3d_route(object);
                } catch (const std::runtime_error&) {
                    // A pending child Point can coincide with its neighbor
                    // before the user enters its offset. Keep the point/origin
                    // references above available to placement and the viewer;
                    // only the unfinished route has no drawable geometry.
                    // Confirmation and body calculation validate it separately.
                    continue;
                }
                if (editing_curve_geometry) {
                    const auto radii = curve3d_radius_dimensions(object);
                    mesh.dimensions.insert(mesh.dimensions.end(), radii.begin(), radii.end());
                }
                for(const auto& segment:route.segments){
                    std::vector<zima::kernel::Vec3> samples;
                    std::optional<zima::kernel::BSplineGeometry> exact;
                    if(segment.arc_midpoint&&object.curve_type==Curve3DType::Arc) {
                        const auto index=static_cast<std::size_t>(&segment-route.segments.data());
                        zima::kernel::BSplineGeometry curve;
                        samples=sample_arc_from_start(segment.start,route.stations.at(index).tangent,segment.end,&curve);
                        for(auto& pole:curve.poles)pole=world_point(pole);
                        exact=std::move(curve);
                    }else if(segment.arc_midpoint){
                        const auto station=std::ranges::find_if(route.stations,[&](const auto& value){
                            return value.incoming && segment.source_id=="curve:rounding:"+value.point_id;
                        });
                        samples=sample_arc_from_start(segment.start,station->tangent,segment.end);
                        const auto midpoint = *segment.arc_midpoint;
                        const auto half_chord = trajectory_scale(trajectory_add(segment.start, segment.end), 0.5);
                        const auto sagitta = trajectory_length(trajectory_subtract(midpoint, half_chord));
                        const auto half_span = trajectory_length(trajectory_subtract(segment.end, half_chord));
                        const double weight = (half_span * half_span - sagitta * sagitta) /
                            (half_span * half_span + sagitta * sagitta);
                        if (weight > 0.0) {
                            const auto control = trajectory_add(midpoint,
                                trajectory_scale(trajectory_subtract(midpoint, half_chord), 1.0 / weight));
                            exact = zima::kernel::BSplineGeometry{2,
                                {world_point(segment.start), world_point(control), world_point(segment.end)},
                                {0,0,0,1,1,1}, {1,weight,1}};
                        }
                    }else if(!segment.bezier_control_points.empty()){
                        const auto& p=segment.bezier_control_points;
                        exact = zima::kernel::BSplineGeometry{3,
                            {world_point(p[0]), world_point(p[1]), world_point(p[2]), world_point(p[3])},
                            {0,0,0,0,1,1,1,1}, {1,1,1,1}};
                        for(int i=0;i<=24;++i){const double t=i/24.0,u=1-t;
                            samples.push_back({u*u*u*p[0].x+3*u*u*t*p[1].x+3*u*t*t*p[2].x+t*t*t*p[3].x,
                                u*u*u*p[0].y+3*u*u*t*p[1].y+3*u*t*t*p[2].y+t*t*t*p[3].y,
                                u*u*u*p[0].z+3*u*u*t*p[1].z+3*u*t*t*p[2].z+t*t*t*p[3].z});}
                    }else {
                        samples={segment.start,segment.end};
                        // Straight authored route segments have an exact line
                        // independent of their display samples, just as native
                        // Sketch segments do. Midpoint references consume it.
                        exact=zima::kernel::BSplineGeometry{1,
                            {world_point(segment.start),world_point(segment.end)},
                            {0,0,1,1},{1,1}};
                    }
                    zima::kernel::ViewerEdge edge;
                    edge.exact_spline = std::move(exact);
                    for(const auto& point:samples)edge.points.push_back(world_point(point));
                    edge.reference={object.entity_id,segment.source_id,{}};
                    edge.display_owner_id=object.id;edge.overlay=true;
                    mesh.edges.push_back(edge);mesh.original_references.edges.push_back(std::move(edge));
                }
                if(editing_curve_geometry)for(const auto& station:route.stations){
                    if(!station.active)continue;
                    if(!show_sweep_stations) {
                        const auto point=std::ranges::find_if(object.curve_points,[&](const auto& p){return p.id==station.point_id;});
                        if(point!=object.curve_points.end()&&point->origin==station.origin)continue;
                    }
                    const auto semantic="station:"+station.point_id+(station.incoming?":in":":out");
                    mesh.points.push_back({world_point(station.origin),{object.entity_id,semantic,{}},station.label});
                }
            }
            continue;
        }
        const auto normal = normalized(object.direction);
        if (object.kind == ConstructionKind::Axis) {
            if (editing) append_editing_origin_frame();
            const auto [first, last] = object.axis_limits();
            const auto center = object.axis_point((first + last) * 0.5);
            mesh.axes.push_back({center, normal, last - first,
                                 {object.entity_id, "axis", {}}});
            mesh.original_references.axes.push_back(
                {object.origin, normal, object.display_size,
                 {object.entity_id, "axis", {}}});
            {
                for (const auto& [role, distance] :
                        {std::pair{"start", first}, std::pair{"end", last}}) {
                    zima::kernel::ViewerPoint point{object.axis_point(distance),
                        {object.entity_id, std::string("axis:point:") + role, {}}, {}, true};
                    mesh.points.push_back(point);
                    mesh.original_references.points.push_back(std::move(point));
                }
            }
            // An Axis container's own defining point must stay a pickable
            // reference and labelled with the container's name, exactly
            // like the Point container's marker below -- otherwise the Axis
            // line renders with neither a marker at its origin nor any text,
            // unlike every other container kind. It only actually paints
            // when hovered/confirmed/referenced (always_visible=false):
            // in the normal state the Axis itself is enough, without a
            // permanent black dot.
            {
                const std::string& origin_id = object.container_origin.id;
                mesh.points.push_back(
                        {object.origin, {origin_id, "point", {}}, object.name, false});
                mesh.original_references.points.push_back(
                    {object.origin, {origin_id, "point", {}}, {}, false});
            }
            continue;
        }
        if (editing) append_editing_origin_frame();
        // The Plane's local frame maps X to the plane normal, Y to FRONT and
        // Z to TOP (see placement_frame_base_rotation_degrees), matching the
        // rotation composed by resolve_constructions(). Deriving the display
        // quad's in-plane axes from object.rotation via the same `rotated()`
        // helper used for the Point-kind origin planes above keeps the quad
        // consistent with that rotation instead of an independent, ad-hoc
        // normal-derived frame that could drift out of sync with it.
        // The quad itself is centered on `entity_origin` (the container's
        // origin translated by the work-plane offset), NOT `object.origin`
        // (the container's own, un-offset position) -- so the offset only
        // moves the rendered plane entity, matching the editing-origin
        // preview frame above staying anchored to the container.
        const zima::kernel::Vec3 local_first =
            object.base_plane == LocalDatumPlane::XY
                ? zima::kernel::Vec3{1.0, 0.0, 0.0}
                : object.base_plane == LocalDatumPlane::XZ
                    ? zima::kernel::Vec3{1.0, 0.0, 0.0}
                    : zima::kernel::Vec3{0.0, 1.0, 0.0};
        const zima::kernel::Vec3 local_second =
            object.base_plane == LocalDatumPlane::XY
                ? zima::kernel::Vec3{0.0, 1.0, 0.0}
                : object.base_plane == LocalDatumPlane::XZ
                    ? zima::kernel::Vec3{0.0, 0.0, -1.0}
                    : zima::kernel::Vec3{0.0, 0.0, 1.0};
        const auto first = rotated(local_first, object.rotation);
        const auto second = rotated(local_second, object.rotation);
        // A work plane is the offset/oriented counterpart of the container's
        // local datum planes, so use the same nominal rectangle. MeshView
        // keeps both screen-constant; `display_size` remains relevant to Axis
        // constructions but no longer makes Plane containers visually huge.
        const double half = kContainerOriginPlaneSize * 0.5;
        std::array<zima::kernel::Vec3, 4> corners;
        for (std::size_t index = 0; index < corners.size(); ++index) {
            const double a = index == 0 || index == 3 ? -half : half;
            const double b = index < 2 ? -half : half;
            corners[index] = {object.entity_origin.x + a * first.x + b * second.x,
                              object.entity_origin.y + a * first.y + b * second.y,
                              object.entity_origin.z + a * first.z + b * second.z};
        }
        mesh.edges.push_back({{corners[0], corners[1], corners[2], corners[3],
                               corners[0]}, {object.entity_id, "border", {}}, false, true});
        auto& references = mesh.original_references;
        const auto offset = static_cast<std::uint32_t>(references.vertices.size());
        references.vertices.insert(references.vertices.end(), corners.begin(), corners.end());
        references.triangles.insert(references.triangles.end(),
            {offset, offset + 1, offset + 2, offset, offset + 2, offset + 3});
        kernel::FaceReference reference{object.entity_id,"plane",{}};
        auto plane=std::make_shared<kernel::SurfaceGeometry>();
        plane->kind=kernel::SurfaceGeometry::Kind::Plane;plane->origin=object.entity_origin;
        plane->axis=placement_vec_cross(first,second);plane->radial=first;
        reference.contour_surface=std::move(plane);
        references.triangle_references.insert(references.triangle_references.end(),2,reference);
        // Editing-only cyan visual marker at the actual, offset work plane.
        // It is deliberately display-only: the persisted selectable point
        // below keeps its stable ZIMA identity, while this marker explains
        // the distance between the Container Origin and the live work plane.
        if (editing) {
            mesh.points.push_back({object.entity_origin,
                {object.entity_id, "preview:plane-offset-point", {}}, {}, true});
        }
        // A Plane container also gets a defining-point marker at its own
        // entity origin, exactly like the Axis case above: it stays hidden
        // in the normal state (always_visible=false) and only paints when
        // the Plane is hovered, confirmed, or referenced elsewhere.
        {
            const std::string& origin_id = object.container_origin.id;
            mesh.points.push_back(
                {object.entity_origin, {origin_id, "point", {}}, object.name, false});
            mesh.original_references.points.push_back(
                {object.entity_origin, {origin_id, "point", {}}, {}, false});
        }
    }
    // Basic solid containers expose their persisted placement origin as a
    // viewer marker.  It stays hidden while idle and is presented together
    // with the solid's wire when the whole history container is hovered or
    // selected.  This is ZIMA viewer data; no OCCT topology is inspected.
    for (const auto& container : history) {
        if(container.feature_kind==FeatureKind::MechGear&&!excluded_features.contains(container.id))
            append_body_mesh(mesh,gear_pitch_centerline(container));
        if(container.feature_kind==FeatureKind::MechVPulley&&!excluded_features.contains(container.id)&&
                !reference_errors.contains(container.id))
            append_body_mesh(mesh,v_pulley_pitch_centerlines(container));
        if(container.feature_kind==FeatureKind::Sweep3D&&container.sweep3d.path.reference_valid&&
                !container.suppressed&&!excluded_features.contains(container.id)) {
            // Point reference entry keeps using the authored trajectory after
            // conversion. Its material centerline has a different owner; expose
            // the owned Curve's exact references without drawing a second wire.
            PartDocument carrier;carrier.constructions.push_back(container.sweep3d.path);
            carrier.constructions.front().parent_construction_id.clear();
            auto path=body_placed_mesh(carrier.construction_viewer_mesh(),BodyPlacement{{},container.placement});
            for(auto& edge:path.original_references.edges)edge.display_owner_id=container.id;
            for(auto& point:path.original_references.points)point.display_owner_id=container.id;
            append_reference_geometry(mesh.original_references,path.original_references);
        }
        if (container.feature_kind==FeatureKind::HelicalSweep && container.helical.reference_valid &&
            !container.suppressed && !excluded_features.contains(container.id)) {
            try { append_body_mesh(mesh,helical_curve_geometry(container)); }
            catch (const std::runtime_error&) { /* Incomplete drafts have no path to display. */ }
        }
        if((container.feature_kind==FeatureKind::GeneralSurface||container.feature_kind==FeatureKind::Loft)&&!container.suppressed&&!excluded_features.contains(container.id)) {
            for(const auto& boundary:container.feature_kind==FeatureKind::Loft?container.loft.sketches:container.general_surface.boundaries)if(boundary.sketch_feature) {
                PartDocument carrier;carrier.sketches={general_surface_display_sketch(container,boundary)};
                append_body_mesh(mesh,carrier.feature_result_mesh(*boundary.sketch_feature));
            }
        }
        if(container.feature_kind==FeatureKind::Feature) {
            if(!excluded_features.contains(container.id))append_body_mesh(mesh,feature_result_mesh(container));
            continue;
        }
        const bool basic_solid = has_origin_display_controls(container.feature_kind);
        const bool profile_feature =
            container.feature_kind == FeatureKind::Feature ||
            container.feature_kind == FeatureKind::Flat || container.feature_kind == FeatureKind::Bend ||
            container.feature_kind == FeatureKind::LineBend ||
            container.feature_kind == FeatureKind::Holes ||
            container.feature_kind == FeatureKind::Extrusion ||
            container.feature_kind == FeatureKind::Revolution;
        if ((!basic_solid && !profile_feature) || container.suppressed || excluded_features.contains(container.id)) continue;
        const bool established_marker=container.feature_kind==FeatureKind::TwistedSheet ||
            container.feature_kind==FeatureKind::Extrusion || container.feature_kind==FeatureKind::Revolution;
        if(container.feature_kind==FeatureKind::SheetForm &&
           !stored_sheet_form_definition(container.sheet_form).corner()) {
            const auto& p=container.placement;
            const auto normal=construction_direction_from_local_axis("y",{p.rotation_x,p.rotation_y,p.rotation_z});
            const zima::kernel::ViewerAxis axis{{p.x,p.y,p.z},normal,10.,{container.id,"axis",{}}};
            mesh.axes.push_back(axis);mesh.original_references.axes.push_back(axis);
        }
        if(container.feature_kind==FeatureKind::SheetTransition)
            append_reference_geometry(mesh.original_references,sheet_transition_profile_plane(container));
        if(!established_marker && !container.origin_point_visible && !container.origin_text_visible &&
           editing_object_id!=container.id)continue;
        if(container.feature_kind==FeatureKind::SheetTransition) {
            const auto points=sheet_transition_axis_points(container,editing_object_id==container.id);
            mesh.points.insert(mesh.points.end(),points.begin(),points.end());
            continue;
        }
        zima::kernel::Vec3 marker{container.placement.x, container.placement.y,
                                 container.placement.z};
        if (profile_feature) {
            const auto sketch_id = container.feature_kind == FeatureKind::Flat ? container.flat.sketch_id :
                container.feature_kind == FeatureKind::Bend ? container.bend.sketch_id :
                container.feature_kind == FeatureKind::LineBend ? container.line_bend.sketch_id :
                container.feature_kind == FeatureKind::Holes ? container.holes.sketch_id :
                container.feature_kind == FeatureKind::Feature ? container.feature.sketch_id : container.feature_kind == FeatureKind::Extrusion
                ? container.extrusion.sketch_id : container.revolution.sketch_id;
            const auto sketch = std::find_if(sketches.begin(), sketches.end(),
                [&](const auto& value) { return value.id == sketch_id; });
            if (sketch != sketches.end()) {
                const auto sketch_mesh = sketch->viewer_mesh();
                const auto origin = std::find_if(
                    sketch_mesh.points.begin(), sketch_mesh.points.end(),
                    [&](const auto& point) {
                        return point.reference.owner_id == sketch->id &&
                            point.reference.semantic_key == "sketch:origin-marker";
                    });
                if (origin != sketch_mesh.points.end()) marker = origin->position;
            }
        }
        auto point=container_origin_marker(container,editing_object_id==container.id);
        point.position=marker;
        mesh.points.push_back(std::move(point));
    }
    for(const auto& sketch:sketches) {
        const auto* owner=find_container(sketch.owner_container_id);
        if(sketch.suppressed||!owner||owner->suppressed||excluded_features.contains(owner->id)||
           owner->feature_kind==FeatureKind::Sketch)continue;
        if(owner->feature_kind==FeatureKind::Feature && owner->feature.sketch_only())continue;
        const auto visible_construction=[](const auto& values) {
            return std::ranges::any_of(values,[](const auto& value){return value.centerline&&value.visible_in_3d;});
        };
        if(!visible_construction(sketch.points)&&!visible_construction(sketch.segments)&&
           !visible_construction(sketch.circles)&&!visible_construction(sketch.arcs)&&
           !visible_construction(sketch.ellipses)&&!visible_construction(sketch.elliptical_arcs)&&
           !visible_construction(sketch.bsplines))continue;
        // A hidden rotation axis remains an authored Sketch support, but must
        // not reappear through the separate construction-wire presentation.
        std::optional<sketcher::Sketch> display_sketch;
        if(owner->feature_kind==FeatureKind::Feature&&!owner->feature.rotation_axis_visible&&
           std::ranges::any_of(sketch.segments,[&](const auto& segment) {
               return segment.id==owner->feature.axis_segment_id;
           })) {
            display_sketch=sketch;
            display_sketch->set_geometry_visible_in_3d(owner->feature.axis_segment_id,false);
        }
        const auto& displayed=display_sketch?*display_sketch:sketch;
        auto reference_wire=displayed.viewer_mesh();displayed.filter_hidden_3d_geometry(reference_wire,true);
        reference_wire.axes.clear();reference_wire.dimensions.clear();reference_wire.constraint_markers.clear();
        reference_wire.original_references={};
        for(auto& edge:reference_wire.edges)edge.display_owner_id=owner->id;
        append_body_mesh(mesh,reference_wire);
    }
    for(const auto& annotation:symbol_annotations)append_body_mesh(mesh,annotation.viewer_mesh());
    return mesh;
}

namespace {
// A freshly resolved datum replaces its previous packet. Keeping both frames
// makes one persisted plane identity describe two different planes after a
// source edit. Match the complete identity and geometry kind so unrelated
// material faces and repeated external occurrences retain their inputs.
void remove_republished_references(kernel::ViewerReferenceGeometry& geometry,
        const kernel::ViewerReferenceGeometry& published) {
    using Key=std::tuple<std::string_view,std::string_view,std::string_view>;
    const auto key=[](const auto& reference) {
        return Key{reference.owner_id,reference.semantic_key,reference.instance_path};
    };
    const auto remove=[&](auto& values,const auto& replacements) {
        if(values.empty()||replacements.empty())return;
        std::set<Key> identities;
        for(const auto& item:replacements)identities.insert(key(item.reference));
        std::erase_if(values,[&](const auto& item){return identities.contains(key(item.reference));});
    };
    remove(geometry.edges,published.edges);
    remove(geometry.points,published.points);
    remove(geometry.axes,published.axes);
    if(published.triangle_references.empty())return;
    std::set<Key> faces;
    for(const auto& reference:published.triangle_references)faces.insert(key(reference));
    std::size_t kept{};
    for(std::size_t i=0;i<geometry.triangle_references.size();++i) {
        if(faces.contains(key(geometry.triangle_references[i])))continue;
        if(i!=kept) {
            geometry.triangle_references[kept]=std::move(geometry.triangle_references[i]);
            for(std::size_t c=0;c<3;++c)geometry.triangles[kept*3+c]=geometry.triangles[i*3+c];
        }
        ++kept;
    }
    if(kept==geometry.triangle_references.size())return;
    geometry.triangle_references.resize(kept);geometry.triangles.resize(kept*3);
    std::vector<std::uint32_t> remap(geometry.vertices.size(),std::numeric_limits<std::uint32_t>::max());
    std::vector<kernel::Vec3> vertices;vertices.reserve(std::min(geometry.vertices.size(),geometry.triangles.size()));
    for(auto& index:geometry.triangles) {
        auto& target=remap.at(index);
        if(target==std::numeric_limits<std::uint32_t>::max()) {
            target=static_cast<std::uint32_t>(vertices.size());vertices.push_back(geometry.vertices.at(index));
        }
        index=target;
    }
    geometry.vertices=std::move(vertices);
}
// Re-solving the same persisted references can round a derived Euler angle
// differently even with the exact saved input packet. Keep the prior frame
// within floating-point roundoff, only with independently proven unchanged
// inputs, so a no-op does not invalidate downstream history fingerprints.
// This applies only at history resolution, never to
// authored offsets, correction angles, side choices or the placement solver.
void retain_unchanged_reference_frame(Placement& resolved,const Placement& previous) {
    if(!previous.reference_valid||!resolved.reference_valid||previous.references.empty()||
       resolved.references!=previous.references||
       resolved.orientation_back!=previous.orientation_back||
       resolved.orientation_quarter_turns!=previous.orientation_quarter_turns||
       resolved.rotation_offset_x!=previous.rotation_offset_x||
       resolved.rotation_offset_y!=previous.rotation_offset_y||
       resolved.rotation_offset_z!=previous.rotation_offset_z)return;
    constexpr double roundoff=256*std::numeric_limits<double>::epsilon();
    const auto close=[&](double a,double b,double scale) {
        return std::isfinite(a)&&std::isfinite(b)&&std::abs(a-b)<=roundoff*scale;
    };
    const double scale=std::max({1.,std::abs(previous.x),std::abs(previous.y),
        std::abs(previous.z),std::abs(resolved.x),std::abs(resolved.y),std::abs(resolved.z)});
    if(!close(resolved.x,previous.x,scale)||!close(resolved.y,previous.y,scale)||
       !close(resolved.z,previous.z,scale)||
       !close(resolved.rotation_x,previous.rotation_x,180.)||
       !close(resolved.rotation_y,previous.rotation_y,180.)||
       !close(resolved.rotation_z,previous.rotation_z,180.)||
       !close(resolved.absolute_rotation_x,previous.absolute_rotation_x,180.)||
       !close(resolved.absolute_rotation_y,previous.absolute_rotation_y,180.)||
       !close(resolved.absolute_rotation_z,previous.absolute_rotation_z,180.))return;
    resolved.x=previous.x;resolved.y=previous.y;resolved.z=previous.z;
    resolved.rotation_x=previous.rotation_x;resolved.rotation_y=previous.rotation_y;
    resolved.rotation_z=previous.rotation_z;
    resolved.absolute_rotation_x=previous.absolute_rotation_x;
    resolved.absolute_rotation_y=previous.absolute_rotation_y;
    resolved.absolute_rotation_z=previous.absolute_rotation_z;
}
}

void PartDocument::resolve_feature_rotation_axes(HistoryContainer& feature,
        const kernel::ViewerReferenceGeometry& geometry,double tolerance) {
    if(feature.feature_kind!=FeatureKind::Feature)return;
    const auto& placement=feature.placement;
    const auto rotation=placement_rotation_matrix_from_euler_degrees({placement.rotation_x,placement.rotation_y,placement.rotation_z});
    const kernel::Vec3 translation{placement.x,placement.y,placement.z};
    for(auto& side:feature.feature.sides)if(side.rotation_axis) {
        auto& axis=*side.rotation_axis;const auto& source=axis.reference;
        if(source.instance_path.empty()&&(source.owner_id==feature.id||source.owner_id==feature.feature_id||source.owner_id==feature.feature.sketch_id)) {
            axis.available=false;continue;
        }
        const auto resolved=feature_rotation_axis_source(source,geometry,tolerance);
        axis.available=resolved.has_value();
        if(!resolved)continue;
        axis.point=placement_inverse_transform_point(rotation,translation,resolved->point);
        axis.direction=placement_inverse_transform_direction(rotation,resolved->direction);
    }
}

void PartDocument::resolve_constructions(
    zima::kernel::ViewerReferenceGeometry source_geometry) {
    resolve_constructions(std::move(source_geometry),{});
}

void PartDocument::resolve_constructions(
    zima::kernel::ViewerReferenceGeometry source_geometry,const HistoryReferenceViews& boundary_views) {
    append_cached_external_placement_geometry(*this,source_geometry);
    // Never accept a stale or future centroid supplied by a display packet.
    // Publish eligible frames again at their own history boundary below.
    remove_body_properties_references(*this,source_geometry);
    const HistoryReferenceResolver boundary_references(source_geometry,boundary_views);
    const auto unchanged_placement_input=[&](const std::string& owner) {
        const auto view=boundary_views.find(owner);
        return view!=boundary_views.end()&&view->second.unchanged_placement_input;
    };
    if (!body_history.bodies().empty()) {
        validate_body_ownership();
        auto next = *this;
        append_reference_geometry(source_geometry, origin_viewer_mesh().original_references);
        append_reference_geometry(source_geometry, body_origin_reference_geometry());
        const bool analysis_frames=std::ranges::any_of(body_history.bodies(),[](const auto& body) {
            return (body.fem&&!body.fem->conditions.empty())||
                (body.render&&!body.render->objects.empty())||body.cam.has_value();
        });
        const auto final_material_body=std::find_if(body_history.bodies().rbegin(),body_history.bodies().rend(),
            [](const auto& candidate){return candidate.kind()==BodyKind::Material;});
        for (const auto& original_body : body_history.bodies()) {
            if(original_body.kind()!=BodyKind::Material)continue;
            const bool final_body = original_body.scope.id ==
                final_material_body->scope.id;
            auto body = *next.body_history.find(original_body.scope.id);
            boundary_references.enter(body.scope.id,source_geometry);
            auto carrier = next.body_document(body.scope.id);
            append_reference_geometry(source_geometry,body_properties_reference_geometry(next,body.scope.id));
            const auto dependency = [&](const ConstructionReference& reference) {
                if (!reference.instance_path.empty()) return;
                for(const auto& row:next.body_properties)if(row.body_id.empty()&&reference.owner_id==row.id+":origin") {
                    const auto& order=next.body_history.order();
                    const auto anchor=std::ranges::find(order,row.after_object_id);
                    if(anchor!=order.end())for(const auto& input:next.body_history.available_before(static_cast<std::size_t>(anchor-order.begin())+1))
                        if(input!=body.scope.id&&std::ranges::find(body.dependencies,input)==body.dependencies.end())body.dependencies.push_back(input);
                }
                const auto* target = next.body_owner_for_object(reference.owner_id);
                if (target && target->scope.id != body.scope.id &&
                    std::ranges::find(body.dependencies, target->scope.id) == body.dependencies.end())
                    body.dependencies.push_back(target->scope.id);
            };
            for (const auto& reference : body.scope.placement.references) {
                if (const auto* owner = next.body_owner_for_object(reference.owner_id); owner && owner->scope.id == body.scope.id)
                    throw std::invalid_argument("Těleso nemůže odkazovat na vlastní geometrii.");
                dependency(reference);
            }
            // Body placement uses the same reference lookup as its dialog.
            // The source is fixed for this solve; later branches rebuild the
            // lookup after their own source packet has been published.
            if (removed_reference_states.contains(body.scope.id)) {
                body.scope.placement.reference_valid = false;
            } else {
                const auto placement_geometry=body.scope.placement.references.empty()
                    ? kernel::ViewerReferenceGeometry{}
                    : PlacementReferenceGeometryIndex(source_geometry).select(body.scope.placement.references);
                if (!resolve_placement(body.scope.placement, placement_geometry))
                    throw std::invalid_argument("Reference umístění tělesa není dostupná.");
            }
            if(body.derived_copy) {
                dependency(body.derived_copy->reference);
                if(body.derived_copy->pattern&&body.derived_copy->pattern->path) {
                    if(body.derived_copy->path_plane)dependency(*body.derived_copy->path_plane);
                    if(!body.derived_copy->path_sketch.empty())for(const auto& ref:zima::sketcher::Sketch::from_serialized(body.derived_copy->path_sketch).external_references)
                        dependency(ConstructionReference{ref.source_instance_path,ref.source_owner_id,ref.source_semantic_key});
                }
                for(const auto& id:body.derived_copy->source_ids) {
                    const auto* source_owner=next.body_history.owner(id);
                    const auto source=source_owner?source_owner->scope.id:id;
                    if(std::ranges::find(body.dependencies,source)==
                            body.dependencies.end())
                        body.dependencies.push_back(source);
                }
                try {
                    resolve_copy_reference(*body.derived_copy,body.scope.id,
                        body.scope.placement,source_geometry);
                } catch(const std::exception&) {
                    // Keep the last calculated copy frame for display and
                    // repair. The explicit body calculation still rejects the
                    // invalid reference through reference_valid below.
                    body.derived_copy->reference_valid=false;
                }
            }
            const auto construction_dependencies = [&](const auto& self, const ConstructionObject& object) -> void {
                for (const auto& reference : object.references) dependency(reference);
                for (std::size_t side=0;side<(object.axis_extent_mode==AxisExtentMode::TwoSides?2u:1u);++side)
                    if (object.axis_ends[side].up_to) dependency(object.axis_ends[side].target);
                for (const auto& point : object.curve_points) self(self, point);
            };
            for (const auto& feature : carrier.history) {
                for (const auto& reference : feature.placement.references) dependency(reference);
                if(feature.feature_kind==FeatureKind::Feature)
                    for(const auto& side:feature.feature.sides)if(side.rotation_axis)dependency(side.rotation_axis->reference);
                if(feature.feature_kind==FeatureKind::DerivedCopy) {
                    dependency(feature.derived_copy.reference);
                    if(feature.derived_copy.pattern&&feature.derived_copy.pattern->path&&feature.derived_copy.path_plane)
                        dependency(*feature.derived_copy.path_plane);
                }
                if (feature.feature_kind == FeatureKind::Sweep3D)
                    construction_dependencies(construction_dependencies, feature.sweep3d.path);
                if(feature.feature_kind==FeatureKind::GeneralSurface||feature.feature_kind==FeatureKind::Loft)
                    for(const auto& boundary:feature.feature_kind==FeatureKind::Loft?feature.loft.sketches:feature.general_surface.boundaries) {
                        if(boundary.curve)construction_dependencies(construction_dependencies,*boundary.curve);
                        else for(const auto& reference:boundary.sketch_feature->placement.references)dependency(reference);
                    }
            }
            for (const auto& construction : carrier.constructions)
                construction_dependencies(construction_dependencies, construction);
            const auto sketch_dependencies = [&](const zima::sketcher::Sketch& sketch) {
                for (const auto& reference : sketch.external_references) {
                    if (reference.source_document_id != next.document_id ||
                        !reference.source_instance_path.empty()) continue;
                    dependency({{}, reference.source_owner_id, reference.source_semantic_key});
                }
            };
            for (const auto& sketch : carrier.sketches) sketch_dependencies(sketch);
            for(const auto& feature:carrier.history)if(feature.feature_kind==FeatureKind::GeneralSurface||feature.feature_kind==FeatureKind::Loft)
                visit_feature_sketches(feature,[&](const auto& data,std::size_t){sketch_dependencies(sketcher::Sketch::from_serialized(data));});
            for (const auto& feature : carrier.history)
                if(feature.feature_kind==FeatureKind::Shell&&!feature.shell.source_body.empty()) {
                    const auto& source=feature.shell.source_body;
                    if(source==body.scope.id||feature.shell.thickness!=0.||!next.body_history.find(source))
                        throw std::invalid_argument("Invalid Shell parameters");
                    if(std::ranges::find(body.dependencies,source)==body.dependencies.end())body.dependencies.push_back(source);
                }
            for (const auto& feature : carrier.history)
                if (feature.feature_kind == FeatureKind::Sweep2D) {
                    if(feature.sweep2d.path_plane)dependency(*feature.sweep2d.path_plane);
                    for (const auto& data : feature.sweep2d.sketches())
                        sketch_dependencies(zima::sketcher::Sketch::from_serialized(data));
                }
            next.body_history.update_body(body);
            auto local_origin=carrier.origin_viewer_mesh().original_references;
            HistoryReferenceViews local_views;
            const bool independent_imports = carrier.constructions.empty() && carrier.sketches.empty() &&
                carrier.sections.empty() && !carrier.history.empty() &&
                std::ranges::all_of(carrier.history,[](const auto& feature) {
                    return feature.feature_kind==FeatureKind::ImportedStep && feature.placement.references.empty();
                });
            // These imports consume only their numeric local placement. Keep
            // the full source packet for Body placement and later branches,
            // but do not transform/copy it into a carrier with no consumers.
            if (!independent_imports) {
                // Analysis frames still consume this world-space packet after
                // the last material carrier. Moving it here emptied valid FEM
                // face references before their placement could be resolved.
                auto local_geometry = transform_reference_geometry(
                    final_body&&!analysis_frames ? std::move(source_geometry) : source_geometry,
                    body.scope.translation(), body.scope.rotation_degrees());
                append_reference_geometry(local_origin,std::move(local_geometry));
                local_views=boundary_views;
                for(auto& [entry,view]:local_views)view.geometry=transform_reference_geometry(
                    std::move(view.geometry),body.scope.translation(),body.scope.rotation_degrees());
            }
            carrier.resolve_constructions(std::move(local_origin),local_views);
            for (auto& feature : carrier.history) *next.find_container(feature.id) = std::move(feature);
            for (auto& construction : carrier.constructions)
                *next.find_construction(construction.id) = std::move(construction);
            for (auto& sketch : carrier.sketches) {
                if(const auto* owner=next.find_container(sketch.owner_container_id);
                    owner&&((owner->feature_kind==FeatureKind::Bend&&owner->bend.sheet_attachment)||
                        (owner->feature_kind==FeatureKind::Flat&&owner->flat.sheet_attachment)||
                        (owner->feature_kind==FeatureKind::Revolution&&owner->revolution.sheet_attachment))) {
                    // A Body-local calculation carrier is not a source file.
                    // Attachment endpoints belong to the containing Part.
                    for(auto& reference:sketch.external_references)
                        if(reference.id.starts_with(sketch.id+":attachment:")||reference.id.starts_with(sketch.id+":flat-attachment:"))
                            reference.source_document_id=next.document_id;
                }
                const auto target = std::ranges::find_if(next.sketches, [&](const auto& value) { return value.id == sketch.id; });
                *target = std::move(sketch);
            }
            // The final branch needs no additional published datum packet. Its
            // resolved definitions are already stored in next; do not assemble
            // an unused full reference packet solely to discard it on return.
            if(final_body)continue;
            // Publish freshly resolved datum frames for the next branch,
            // replacing older snapshots of exactly those reference identities.
            auto resolved = next.body_document(body.scope.id);
            auto published = resolved.origin_viewer_mesh().original_references;
            append_reference_geometry(published,resolved.history_origin_reference_geometry_before({}));
            append_reference_geometry(published, resolved.construction_viewer_mesh().original_references);
            append_reference_geometry(published, resolved.sketch_placement_reference_geometry());
            published = transform_reference_geometry(std::move(published),
                body.scope.translation(), body.scope.rotation_degrees(), false);
            remove_republished_references(source_geometry,published);
            append_reference_geometry(published, source_geometry);
            source_geometry = std::move(published);
        }
        // Analysis frames consume the current resolved material references.
        // A failed solve retains the authored frame for display and repair.
        if(analysis_frames) {
          auto fem_geometry=next.body_origin_reference_geometry();
          append_reference_geometry(fem_geometry,source_geometry);
          const PlacementReferenceGeometryIndex fem_index(fem_geometry);
          for(const auto& original:body_history.bodies())if(original.fem||original.render||original.cam) {
            auto body=*next.body_history.find(original.scope.id);
            if(body.fem)for(auto& condition:body.fem->conditions) {
                if(condition.kind==FemConditionKind::MeasurementDistance)continue;
                auto resolved=condition.placement;
                const auto references=fem_index.select(resolved.references);
                if(resolve_placement(resolved,references)) {
                    condition.placement=std::move(resolved);
                    resolve_fem_condition_sketch_plane(condition,references);
                }
                else condition.placement.reference_valid=false;
            }
            if(body.render)for(auto& object:body.render->objects) {
                auto resolved=object.placement;
                if(resolve_placement(resolved,fem_index.select(resolved.references)))
                    object.placement=std::move(resolved);
                else object.placement.reference_valid=false;
            }
            if(body.cam) {
                auto resolved=body.cam->work_frame;
                if(resolve_placement(resolved,fem_index.select(resolved.references)))
                    body.cam->work_frame=std::move(resolved);
                else body.cam->work_frame.reference_valid=false;
            }
            next.body_history.update_body(std::move(body));
          }
        }
        *this = std::move(next);
        return;
    }
    const auto append = [](auto& target, const auto& source) {
        const auto vertex_offset = static_cast<std::uint32_t>(target.vertices.size());
        target.vertices.insert(target.vertices.end(),
            source.vertices.begin(), source.vertices.end());
        for (const auto index : source.triangles) {
            target.triangles.push_back(vertex_offset + index);
        }
        target.triangle_references.insert(target.triangle_references.end(),
            source.triangle_references.begin(), source.triangle_references.end());
        target.edges.insert(target.edges.end(), source.edges.begin(), source.edges.end());
        target.points.insert(target.points.end(), source.points.begin(), source.points.end());
        target.axes.insert(target.axes.end(), source.axes.begin(), source.axes.end());
    };
    const auto resolve_curve_children = [&](ConstructionObject& curve,
            zima::kernel::ViewerReferenceGeometry geometry) {
        // The editing packet includes every child's previous frame. None is
        // an input to this calculation until that point has been resolved.
        // Preserve references to other occurrences of the same source object.
        std::unordered_set<std::string> child_owners;
        for (const auto& point : curve.curve_points) {
            child_owners.insert(point.id);
            child_owners.insert(point.entity_id);
            child_owners.insert(point.container_origin.id);
        }
        child_owners.erase(std::string{});
        const auto stale = [&](const auto& reference) {
            return reference.instance_path.empty() &&
                child_owners.contains(reference.owner_id);
        };
        std::erase_if(geometry.points, [&](const auto& value) { return stale(value.reference); });
        std::erase_if(geometry.axes, [&](const auto& value) { return stale(value.reference); });
        std::erase_if(geometry.edges, [&](const auto& value) { return stale(value.reference); });
        std::size_t kept = 0;
        for (std::size_t index = 0; index < geometry.triangle_references.size(); ++index) {
            if (stale(geometry.triangle_references[index])) continue;
            if (kept != index) {
                geometry.triangle_references[kept] = std::move(geometry.triangle_references[index]);
                for (std::size_t corner = 0; corner < 3; ++corner)
                    geometry.triangles[3 * kept + corner] = geometry.triangles[3 * index + corner];
            }
            ++kept;
        }
        geometry.triangle_references.resize(kept);
        geometry.triangles.resize(3 * kept);

        bool valid = true;
        for (auto& point : curve.curve_points) {
            static_cast<void>(resolve_construction(point, geometry));
            valid = valid && point.reference_valid;
            if(&point==&curve.curve_points.front()&&curve.curve_type==Curve3DType::Arc&&point.reference_valid) {
                auto normal=rotated_vector({0,0,1},point.rotation);
                for(const auto& ref:point.references) {
                    if(ref.owner_id.empty()||ref.orientation_only||ref.use_axis||
                            !construction_reference_is_planar_face(ref,geometry))continue;
                    if(const auto plane=placement_reference_plane(ref,geometry,point.origin)) {
                        normal=placement_vec_scale(plane->normal,ref.flip?-1.:1.);break;
                    }
                }
                curve.curve_start_normal=placement_vec_normalized(normal);
            }
            // Publish the complete freshly calculated local datum frame,
            // including its point, axes and planes, for following children.
            // A missing source retains the point's last valid stored frame.
            auto local_point = point;
            local_point.parent_construction_id.clear();
            PartDocument carrier;
            carrier.constructions.push_back(std::move(local_point));
            append(geometry, carrier.construction_viewer_mesh(point.id).original_references);
        }
        return valid;
    };
    zima::kernel::ViewerMesh existing_reference_mesh;
    existing_reference_mesh.vertices = source_geometry.vertices;
    existing_reference_mesh.edges = source_geometry.edges;
    existing_reference_mesh.points = source_geometry.points;
    existing_reference_mesh.axes = source_geometry.axes;
    const double scene_size = viewer_mesh_bounds_diagonal(existing_reference_mesh);
    append(source_geometry, origin_viewer_mesh(scene_size).original_references);
    const auto reframe_owned_sketches = [&](const std::string& only) {
        // An owned Sketch derives its work plane strictly from its container's
        // local origin. Offset therefore moves the plane along the selected
        // local normal and the complete frame follows the container placement.
        for (auto& sketch : sketches) {
            if (!only.empty() && sketch.owner_container_id != only) continue;
            if (sketch.owner_container_id.empty()) continue;
            const auto owner = std::find_if(history.begin(), history.end(),
                [&](const auto& container) {
                    return container.id == sketch.owner_container_id;
                });
            if (owner == history.end() || owner->suppressed ||
                    !owner->placement.reference_valid ||
                    removed_reference_states.contains(owner->id)) continue;
            boundary_references.enter(owner->id,source_geometry);
            const bool sheet_rotation=owner->feature_kind==FeatureKind::Revolution&&owner->revolution.sheet_metal;
            const std::array previous_sketch_frame{sketch.resolved_origin,sketch.resolved_x_axis,sketch.resolved_y_axis,sketch.resolved_normal};
            const bool sheet_section=owner->feature_kind==FeatureKind::Bend||sheet_rotation;
            const bool sheet_profile_attachment=
                owner->feature_kind==FeatureKind::SheetProfile&&
                owner->sheet_profile.sheet_attachment;
            if(sheet_rotation&&!owner->revolution.sheet_attachment&&!owner->revolution.thickness_override)
                owner->revolution.thin_thickness=sheet_metal_defaults(*this).thickness_mm.value_or(1);
            if(owner->feature_kind==FeatureKind::Flat&&owner->flat.sheet_attachment) {
                update_flat_sheet_attachment(*owner,sketch,source_geometry,document_id);
                continue;
            }
            // Bend consumes the shared placement without redefining FRONT or
            // TOP: its start section lies in the narrow attachment face, with
            // the outer generatrix along the picked edge.
            if(sheet_section) {
                sketch.plane_auto=true;sketch.plane_offset=0;sketch.plane=zima::sketcher::SketchPlane::XY;
            }
            if(sheet_profile_attachment) {
                sketch.plane_auto=true;sketch.plane_offset=0;
                sketch.plane=zima::sketcher::SketchPlane::XZ;
            }
            const auto bend_attachment = sheet_section &&
                (sketch.plane_auto || sketch.plane == zima::sketcher::SketchPlane::XY)
                ? bend_attachment_profile_direction(owner->placement.references, source_geometry)
                : std::nullopt;
            const auto profile_attachment_direction=sheet_profile_attachment
                ?bend_attachment_profile_direction(
                    owner->placement.references,source_geometry)
                :std::nullopt;
            // Automatic work planes follow FRONT, including a tangent assigned
            // after an anchor point. FRONT is local Y; its normal plane is XZ.
            // A persisted manual choice only changes the work plane within that
            // container frame; resolving references must never overwrite it.
            if (bend_attachment) {
                sketch.plane = zima::sketcher::SketchPlane::XY;
            } else if (sheet_profile_attachment) {
                // An attached Sheet Profile is the cross-section normal to
                // its supporting boundary edge.  Keep its established local
                // XZ route plane; the generic Edge/Plane/Point placement
                // frame describes the container as local XY, not this
                // command-owned profile section.
                sketch.plane = zima::sketcher::SketchPlane::XZ;
            } else apply_automatic_sketch_work_plane(sketch,
                owner->placement.references, source_geometry);
            zima::kernel::Vec3 local_origin;
            zima::kernel::Vec3 local_x;
            zima::kernel::Vec3 local_y;
            zima::kernel::Vec3 local_normal;
            if (sketch.plane == zima::sketcher::SketchPlane::XY) {
                local_origin = {0.0, 0.0, sketch.plane_offset};
                local_x = {1.0, 0.0, 0.0}; local_y = {0.0, 1.0, 0.0};
                local_normal = {0.0, 0.0, 1.0};
            } else if (sketch.plane == zima::sketcher::SketchPlane::XZ) {
                local_origin = {0.0, sketch.plane_offset, 0.0};
                local_x = {1.0, 0.0, 0.0}; local_y = {0.0, 0.0, -1.0};
                local_normal = {0.0, 1.0, 0.0};
            } else {
                local_origin = {sketch.plane_offset, 0.0, 0.0};
                local_x = {0.0, 1.0, 0.0}; local_y = {0.0, 0.0, 1.0};
                local_normal = {1.0, 0.0, 0.0};
            }
            if (bend_attachment) {
                local_x = {0.0, *bend_attachment, 0.0};
                local_y = {-*bend_attachment, 0.0, 0.0};
            }
            if(profile_attachment_direction) {
                // Reuse the established Bend trajectory frame.  In the
                // ordinary edge placement local Y follows the boundary and
                // local Z is the joining-face normal.  A Bend trajectory uses
                // +Z as its first tangent, the material-inward direction as
                // its second axis, and the selected edge as its plane normal.
                // Keeping this exact cyclic mapping makes an attached Profile
                // start at the same point and in the same direction as Bend.
                local_x={0,0,1};
                local_y={-*profile_attachment_direction,0,0};
                local_normal={0,-*profile_attachment_direction,0};
            }
            // The Sketch is rigidly attached to the final container frame.
            // FRONT/BACK and quarter turns therefore rotate its actual wire and
            // every feature preview consuming it; they never alter its local 2D
            // coordinates or the operation's own Forward/Reverse parameter.
            auto geometric_placement = owner->placement;
            zima::kernel::Vec3 geometric_base_rotation;
            static_cast<void>(resolve_placement(geometric_placement, source_geometry,
                &geometric_base_rotation));
            if(unchanged_placement_input(owner->id))
                retain_unchanged_reference_frame(geometric_placement,owner->placement);
            zima::kernel::Vec3 rotation{geometric_placement.rotation_x,
                geometric_placement.rotation_y, geometric_placement.rotation_z};
            const bool has_position_top = orientation_constraint_remaining_dof(
                geometric_placement.references, source_geometry, true,
                {geometric_placement.x, geometric_placement.y, geometric_placement.z}) == 0;
            if (!bend_attachment && (sketch_placement_uses_front_plane(
                    owner->placement.references, source_geometry) ||
                (sketch.plane == zima::sketcher::SketchPlane::XZ &&
                 placement_references_use_whole_origin(owner->placement.references)))) {
                // Owned profiles use local XZ with local +Y as FRONT. Recompose
                // the SAME generic reference-derived base used by Box and every
                // other container, changing only ROTATE's local axis to the
                // profile normal.  A former second pass inherited `front` from
                // the first tessellation triangle of the selected Face; that
                // made Extrusion/Revolution Origins start at an arbitrary
                // in-plane diagonal while Box stayed deterministic.
                const zima::kernel::Vec3 manual_rotation = has_position_top
                    ? zima::kernel::Vec3{
                        owner->placement.rotation_offset_x,
                        owner->placement.rotation_offset_y,
                        owner->placement.rotation_offset_z}
                    // One FRONT leaves local Y as the real absolute roll DOF.
                    // Constrained local X/Z continue to expose corrections.
                    : zima::kernel::Vec3{
                        owner->placement.rotation_offset_x,
                        geometric_placement.absolute_rotation_y,
                        owner->placement.rotation_offset_z};
                rotation = placement_apply_view_orientation_degrees(
                    geometric_base_rotation,
                    owner->placement.orientation_back,
                    owner->placement.orientation_quarter_turns,
                    manual_rotation,
                    /*back_rotation_axis=*/0,
                    /*quarter_rotation_axis=*/1);
            }
            const auto shifted = rotated_vector(local_origin, rotation);
            sketch.resolved_origin = {geometric_placement.x + shifted.x,
                geometric_placement.y + shifted.y, geometric_placement.z + shifted.z};
            sketch.resolved_x_axis = rotated_vector(local_x, rotation);
            sketch.resolved_y_axis = rotated_vector(local_y, rotation);
            sketch.resolved_normal = rotated_vector(local_normal, rotation);
            if(owner->feature_kind==FeatureKind::Bend)
                update_bend_sheet_profile(*owner,sketch,source_geometry,document_id);
            if(sheet_rotation&&owner->revolution.sheet_attachment) {
                const bool anchor_reframed=preserve_sheet_revolution_anchor_geometry(sketch,previous_sketch_frame,owner->placement,source_geometry);
                const auto first=std::ranges::find(sketch.dimensions,sketch.id+":position:first",&sketcher::SketchDimension::id);
                if(first!=sketch.dimensions.end()) {
                    const bool middle=sheet_attachment_at_midpoint(owner->placement.references);
                    if(middle&&first->first_point_id!="sketch_origin")center_sheet_attachment_profile(sketch,false,anchor_reframed);
                    else if(!middle&&first->first_point_id=="sketch_origin"&&
                        std::ranges::any_of(sketch.external_references,[&](const auto& reference){return reference.id==sketch.id+":attachment:first";}))
                        restore_sheet_endpoint_profile(sketch,false,anchor_reframed);
                }
                update_sheet_edge_profile(owner->placement,owner->revolution.thin_thickness,sketch,source_geometry,document_id,true);
                owner->revolution.thin_mode=ThinMode::OneSide;
            }
        }
    };
    const auto resolve_datum_inputs = [&](ConstructionObject& object) {
        static_cast<void>(resolve_construction(object, source_geometry));
        bool end_history_valid=true;
        if(object.kind==ConstructionKind::Axis) {
            const auto current=std::ranges::find(history_order,object.id,&PartHistoryEntry::id);
            if(current!=history_order.end())for(std::size_t side=0;side<(object.axis_extent_mode==AxisExtentMode::TwoSides?2u:1u);++side) {
                const auto& end=object.axis_ends[side];if(!end.up_to||!end.target.instance_path.empty())continue;
                for(auto it=current;it!=history_order.end();++it)if(const auto* feature=find_container(it->id))
                    if(end.target.owner_id==feature->id||end.target.owner_id==feature->feature_id||end.target.owner_id==feature->container_origin.id)end_history_valid=false;
            }
        }
        object.reference_valid = object.reference_valid && end_history_valid && resolve_axis_extents(object, source_geometry);
        if ((object.kind == ConstructionKind::Curve3D) &&
            !object.curve_points.empty()) {
            auto local_geometry = construction_reference_geometry_for(
                object.curve_points.front().id, source_geometry);
            const bool children_valid =
                resolve_curve_children(object, std::move(local_geometry));
            object.reference_valid = object.reference_valid && children_valid;
        }
    };
    const auto resolve_datum = [&](ConstructionObject& object) {
        if (removed_reference_states.contains(object.id)) object.reference_valid = false;
        else resolve_datum_inputs(object);
        // Even a datum with a newly missing reference keeps publishing its
        // last valid persisted frame. Downstream containers can therefore
        // remain geometrically usable while the broken-link status is
        // reported separately instead of losing their construction chain.
        PartDocument carrier;
        carrier.constructions.push_back(object);
        append(source_geometry,
            carrier.construction_viewer_mesh({}, scene_size).original_references);
    };
    // Resolve history containers in order. After each container is solved,
    // publish its persisted local Origin into the reference universe for
    // later containers. This is the history equivalent of the construction
    // loop above: a later feature may be assembled onto an earlier feature's
    // Origin, while self-, forward- and cyclic references remain unavailable
    // by construction. Existing document/body references are unchanged.
    const auto reframe_embedded_sketches = [&](HistoryContainer& container) {
        if(container.feature_kind==FeatureKind::Bend) {
            const auto source=std::ranges::find(sketches,container.bend.sketch_id,&sketcher::Sketch::id);
            if(source==sketches.end())throw std::runtime_error("Bend start profile is missing.");
            prepare_bend_sketches(container,*source,sheet_metal_defaults(*this));
        }
        // Sweep-derived Sketch planes are feature-local; they consume
        // the original reference packet without changing container placement.
        if(container.feature_kind==FeatureKind::Sweep2D){
            try {resolve_sweep2d_planes(container,source_geometry);container.sweep2d.reference_valid=true;}
            catch(const std::exception&) {container.sweep2d.reference_valid=false;}
        }
        if(container.feature_kind==FeatureKind::SheetTransition)reframe_sheet_transition(container);
        if(container.feature_kind==FeatureKind::Loft)resolve_loft_sketches(container,source_geometry);
        if(container.feature_kind==FeatureKind::GeneralSurface) {
            reframe_general_surface(container);
            for(std::size_t i=0;i<container.general_surface.boundaries.size();++i) {
                auto parent_geometry=general_surface_boundary_reference_geometry(container,i,source_geometry);
                auto& boundary=container.general_surface.boundaries[i];
                if(!boundary.curve) {
                    resolve_general_surface_sketch(boundary,parent_geometry);
                    continue;
                }
                auto curve=*boundary.curve;curve.parent_construction_id.clear();
                static_cast<void>(resolve_construction(curve,parent_geometry));
                PartDocument carrier;carrier.constructions.push_back(curve);
                auto point_geometry=carrier.construction_reference_geometry_for(
                    curve.curve_points.empty()?curve.id:curve.curve_points.front().id,parent_geometry);
                const bool children_valid=resolve_curve_children(curve,std::move(point_geometry));
                curve.reference_valid=curve.reference_valid&&children_valid;
                carrier.constructions.front()=curve;
                append(parent_geometry,carrier.construction_viewer_mesh().original_references);
                curve.parent_construction_id=container.id;*boundary.curve=std::move(curve);
            }
        }
        if(container.feature_kind==FeatureKind::HelicalSweep){
            try {
                reframe_helical_sketches(container);
                const auto path=helical_curve_geometry(container);
                append(source_geometry,path.original_references);
                container.helical.reference_valid=true;
            } catch(const std::exception&) {container.helical.reference_valid=false;}
        }
        // A Sweep owns an ordinary Curve3D, but that curve is deliberately not a
        // second top-level Construction object.  Resolve its child Points in the
        // already-resolved container frame so their persisted coordinates remain
        // local while references may point at ordinary world/document geometry.
        // This is pure ZIMA placement solving; OCCT is still called only by the
        // explicit body calculation that consumes kernel_operations().
        if (container.feature_kind == FeatureKind::Sweep3D) {
            auto carrier_path = container.sweep3d.path;
            carrier_path.parent_construction_id.clear();
            carrier_path.origin = {container.placement.x,
                container.placement.y, container.placement.z};
            carrier_path.entity_origin = carrier_path.origin;
            carrier_path.rotation = {container.placement.rotation_x,
                container.placement.rotation_y, container.placement.rotation_z};
            carrier_path.absolute_rotation = carrier_path.rotation;
            carrier_path.rotation_offset_x = 0.0;
            carrier_path.rotation_offset_y = 0.0;
            carrier_path.rotation_offset_z = 0.0;
            carrier_path.orientation_back = false;
            carrier_path.orientation_quarter_turns = 0;
            carrier_path.references.clear();
            carrier_path.definition = ConstructionDefinition::Absolute;
            static_cast<void>(resolve_construction(carrier_path, source_geometry));

            PartDocument carrier;
            carrier.constructions.push_back(carrier_path);
            auto local_geometry = carrier.construction_reference_geometry_for(
                carrier_path.curve_points.empty()
                    ? carrier_path.id : carrier_path.curve_points.front().id,
                source_geometry);
            const bool children_valid =
                resolve_curve_children(carrier_path, std::move(local_geometry));
            // The trajectory remains a source of references after it moves
            // under a Sweep. Expose its original identities at this boundary.
            std::swap(carrier.constructions.front(), carrier_path);
            append(source_geometry,
                carrier.construction_viewer_mesh({}, scene_size).original_references);
            container.sweep3d.path.curve_points =
                std::move(carrier.constructions.front().curve_points);
            container.sweep3d.path.reference_valid = children_valid;
            for (std::size_t profile = 0;
                 profile < container.sweep3d.profiles.size(); ++profile) {
                static_cast<void>(reframe_sweep3d_profile(container, profile));
            }
        }
    };
    const auto resolve_feature = [&](HistoryContainer& container) {
        if (container.suppressed) return;
        const auto retained_bend_placement=container.feature_kind==FeatureKind::Bend
            ?std::optional{container.placement}:std::nullopt;
        // A reference deletion leaves an invalid definition, not a new
        // placement problem with fewer constraints. Keep the last frame
        // until a replacement changes its recorded dependency signature.
        if (removed_reference_states.contains(container.id)) {
            container.placement.reference_valid = false;
            return;
        }
        const auto previous_placement=unchanged_placement_input(container.id)
            ?std::optional{container.placement}:std::nullopt;
        if(container.feature_kind==FeatureKind::Feature && container.feature.type==FeatureType::Point)
            static_cast<void>(resolve_point_placement(container.placement, source_geometry));
        else if(container.feature_kind==FeatureKind::SheetForm)
            static_cast<void>(resolve_sheet_form_feature_placement(container.sheet_form,container.placement,source_geometry));
        else static_cast<void>(resolve_placement(container.placement, source_geometry));
        if(previous_placement)
            retain_unchanged_reference_frame(container.placement,*previous_placement);
        if (!container.placement.reference_valid) return;
        resolve_feature_rotation_axes(container,source_geometry);
        if(container.feature_kind==FeatureKind::DerivedCopy) {
            try {
                resolve_copy_reference(container.derived_copy,container.id,
                    container.placement,source_geometry);
            } catch(const std::exception&) {
                // Preserve the last valid resolved plane/axis, but do not let
                // a later material calculation consume a broken reference.
                container.derived_copy.reference_valid=false;
                return;
            }
        }
        if(container.feature_kind==FeatureKind::SheetForm) {
            // FORM consumes the current native support metadata at its input
            // boundary. The copied library surface is independent; its inward
            // offset follows the owning sheet's current thickness.
            const auto& old=container.sheet_form.support;
            const auto face=std::ranges::find_if(source_geometry.triangle_references,[&](const auto& candidate) {
                return candidate.owner_id==old.owner_id&&candidate.semantic_key==old.semantic_key&&
                    candidate.instance_path==old.instance_path&&candidate.surface&&
                    candidate.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&
                    (candidate.sheet_role==kernel::SheetFaceRole::SideA||candidate.sheet_role==kernel::SheetFaceRole::SideB)&&
                    candidate.sheet_thickness>0;
            });
            if(face==source_geometry.triangle_references.end())container.placement.reference_valid=false;
            else {container.sheet_form.support=*face;container.sheet_form.thickness=face->sheet_thickness;}
            if(!container.placement.reference_valid)return;
        }
        if(container.feature_kind==FeatureKind::TwistedSheet&&
            container.twisted_sheet.sheet_attachment) {
            if(container.placement.references.size()!=3)
                throw std::invalid_argument("Incomplete Twisted Sheet attachment.");
            const auto& source=container.placement.references.front();
            const auto* edge=current_sheet_attachment_edge(
                container.placement.references,source_geometry);
            if(!edge)
                throw std::invalid_argument("Missing Twisted Sheet attachment edge.");
            auto& anchor=container.placement.references[2];
            const auto expected=bend_sheet_references(*edge,
                {anchor.owner_id,anchor.semantic_key,anchor.instance_path});
            const auto& last=edge->edge_treatment_endpoint_references.back();
            // Endpoint identity, rather than a stale UI flag, is the source
            // of truth for which direction the strip spans along the edge.
            anchor.flip=anchor.owner_id==last.owner_id&&
                anchor.semantic_key==last.semantic_key&&
                anchor.instance_path==last.instance_path;
            const auto& face=container.placement.references[1];
            if(face.owner_id!=expected[1].owner_id||
                face.semantic_key!=expected[1].semantic_key||
                face.instance_path!=expected[1].instance_path||face.offset!=0||
                face.flip!=expected[1].flip||source.offset!=0||source.flip||
                container.placement.orientation_back||
                container.placement.orientation_quarter_turns||
                container.placement.rotation_offset_x!=0||
                container.placement.rotation_offset_y!=0||
                container.placement.rotation_offset_z!=0)
                throw std::invalid_argument(
                    "Twisted Sheet attachment orientation is derived from its sheet edge.");
            container.twisted_sheet.width=edge->measured_length.value_or(
                std::hypot(std::hypot(edge->points.back().x-edge->points.front().x,
                    edge->points.back().y-edge->points.front().y),
                    edge->points.back().z-edge->points.front().z));
            container.twisted_sheet.thickness=
                edge->edge_treatment_side_references.front().sheet_thickness;
            container.twisted_sheet.thickness_override=false;
            const auto side=bend_attachment_profile_direction(
                container.placement.references,source_geometry);
            if(!side)throw std::invalid_argument("Missing Twisted Sheet joining material side.");
            container.twisted_sheet.attachment_material_side=static_cast<int>(*side);
        }

        PartDocument origin_carrier;
        origin_carrier.document_id = container.id;
        origin_carrier.name = container.name;
        auto local_origin = origin_carrier.origin_viewer_mesh(
            scene_size).original_references;
        const auto rotation = placement_rotation_matrix_from_euler_degrees({
            container.placement.rotation_x,
            container.placement.rotation_y,
            container.placement.rotation_z});
        const zima::kernel::Vec3 translation{
            container.placement.x,
            container.placement.y,
            container.placement.z};
        for (auto& point : local_origin.vertices) {
            point = placement_transform_point(rotation, translation, point);
        }
        for (auto& edge : local_origin.edges) {
            for (auto& point : edge.points) {
                point = placement_transform_point(rotation, translation, point);
            }
        }
        for (auto& point : local_origin.points) {
            point.position = placement_transform_point(
                rotation, translation, point.position);
        }
        for (auto& axis : local_origin.axes) {
            axis.point = placement_transform_point(
                rotation, translation, axis.point);
            axis.direction = placement_transform_direction(
                rotation, axis.direction);
        }
        append(source_geometry, local_origin);
        if(container.feature_kind==FeatureKind::SheetFromBody&&
                !container.sheet_from_body.boundary_graph.empty())
            append(source_geometry,load_viewer_reference_geometry(
                nlohmann::json::parse(container.sheet_from_body.boundary_graph)));
        if(retained_bend_placement) {
            const auto profile=std::ranges::find(sketches,container.bend.sketch_id,&sketcher::Sketch::id);
            const auto retained_profile=profile!=sketches.end()?std::optional{*profile}:std::nullopt;
            const auto thickness=container.bend.thickness;
            try {
                reframe_owned_sketches(container.id);
                reference_errors.erase(container.id);
            } catch(const std::invalid_argument& error) {
                // A failed attachment is an unresolved authored definition.
                // Preserve its last frame/profile and let the ordinary failed
                // input calculation and two-OK confirmation own the result.
                container.placement=*retained_bend_placement;
                container.placement.reference_valid=false;
                container.bend.thickness=thickness;
                if(retained_profile)*profile=*retained_profile;
                reference_errors[container.id]=error.what();
                return;
            }
        } else reframe_owned_sketches(container.id);
        reframe_embedded_sketches(container);
        if(container.feature_kind==FeatureKind::Feature && container.feature.type==FeatureType::Axis) {
            for(auto& side:container.feature.sides) {
                if(!side.axis_enabled || side.extrusion_extent!=EndCondition::UpTo)continue;
                for(auto& target:side.targets) {
                    if(target.reference.owner_id==container.id){container.placement.reference_valid=false;return;}
                    const auto current=resolve_profile_target(target,source_geometry);
                    if(!current){container.placement.reference_valid=false;return;}
                    target=*current;
                }
            }
        }
        if(container.feature_kind==FeatureKind::GeneralSurface||container.feature_kind==FeatureKind::Loft)
            append(source_geometry,(container.feature_kind==FeatureKind::Loft?general_surface_definition_mesh(loft_sketch_editor_carrier(container)):general_surface_definition_mesh(container)).original_references);
        if(container.feature_kind==FeatureKind::Feature)append(source_geometry,feature_result_mesh(container).original_references);
        if(container.feature_kind==FeatureKind::SheetTransition)append(source_geometry,sheet_transition_end_references(container));
        if(container.feature_kind!=FeatureKind::Hole && container.feature_kind!=FeatureKind::Thread && container.feature_kind!=FeatureKind::GeneralSurface && container.feature_kind!=FeatureKind::Loft)
        visit_feature_sketches(container,[&](const auto& data,std::size_t) {
            const auto sketch=zima::sketcher::Sketch::from_serialized(data);
            if(!sketch.suppressed)append(source_geometry,pattern_sketch_reference_geometry(sketch));
        });
        for (const auto& sketch : sketches) if (!sketch.suppressed && sketch.owner_container_id == container.id)
            append(source_geometry, pattern_sketch_reference_geometry(sketch));
    };
    std::set<std::string> sketch_owners;
    for (const auto& sketch : sketches) sketch_owners.insert(sketch.id);
    for (const auto& container:history)visit_feature_sketches(container,[&](const auto& data,std::size_t) {
        sketch_owners.insert(zima::sketcher::Sketch::from_serialized(data).id);
    });
    std::erase_if(source_geometry.edges,[&](const auto& e){return e.reference.instance_path.empty() && sketch_owners.contains(e.reference.owner_id);});
    std::erase_if(source_geometry.points,[&](const auto& e){return e.reference.instance_path.empty() && sketch_owners.contains(e.reference.owner_id);});
    std::erase_if(source_geometry.axes,[&](const auto& e){return e.reference.instance_path.empty() && sketch_owners.contains(e.reference.owner_id);});
    std::vector<PartHistoryEntry> ordered=history_order;
    // Transient property previews have not inserted a history row yet. Evaluate
    // them after their persisted inputs, without omitting the pending object.
    for (const auto& object : constructions)
        if(std::ranges::find(ordered,object.id,&PartHistoryEntry::id)==ordered.end())
            ordered.push_back({PartHistoryKind::Construction,object.id});
    for (const auto& container : history)
        if(std::ranges::find(ordered,container.id,&PartHistoryEntry::id)==ordered.end())
            ordered.push_back({PartHistoryKind::Feature,container.id});
    for (const auto& entry : ordered) {
        boundary_references.enter(entry.id,source_geometry);
        if (auto* container=find_container(entry.id)) resolve_feature(*container);
        else if (auto* object=find_construction(entry.id)) resolve_datum(*object);
        else for (const auto& sketch:sketches) if(sketch.id==entry.id && sketch.owner_container_id.empty())
            append(source_geometry,pattern_sketch_reference_geometry(sketch));
        for(auto row:body_properties)if(row.after_object_id==entry.id) {
            row.visible=true;
            append(source_geometry,body_properties_origin(row).original_references);
        }
    }
    reframe_owned_sketches({});
    // Unowned sketches with a Plane reference (Assembly-owned sketches)
    // SketchPropertiesDialog/plane_reference_owner_id) inherit their frame
    // directly from that Plane container's already-resolved placement. The
    // Plane's own work-plane offset is now already baked into
    // `found->origin`, so sketches simply reuse that final frame verbatim.
    // A Sketch with no reference is untouched: its frame keeps being
    // computed live from `plane`/`plane_offset` (see Sketch::world_point()),
    // so this loop only ever narrows, never widens, which sketches are
    // affected.
    for (auto& sketch : sketches) {
        if (!sketch.owner_container_id.empty()) continue;
        if (removed_reference_states.contains(sketch.id)) continue;
        if (sketch.plane_reference_owner_id.empty()) continue;
        const auto found = std::find_if(constructions.begin(), constructions.end(),
            [&](const auto& object) {
                return object.entity_id == sketch.plane_reference_owner_id &&
                    object.kind == ConstructionKind::Plane;
            });
        if (found == constructions.end() || !found->reference_valid) continue;
        const auto& normal = found->direction;
        // Use `entity_origin` (the resolved plane ENTITY position, already
        // including the work-plane offset), not `origin` (the container's
        // own un-offset position) -- a Sketch on this Plane must sit on the
        // actually rendered/offset plane, exactly like Python's Sketch frame
        // reading `entity.coordinate_system.origin`.
        sketch.resolved_origin = found->entity_origin;
        sketch.resolved_x_axis = rotated_vector({0.0, 1.0, 0.0}, found->rotation);
        sketch.resolved_y_axis = rotated_vector({0.0, 0.0, 1.0}, found->rotation);
        sketch.resolved_normal = normal;
    }
}

namespace {

bool is_profile_preview_source_edge(
    const zima::kernel::ViewerEdge& edge) {
    if (edge.construction || edge.points.size() < 2) return false;
    const auto& key = edge.reference.semantic_key;
    return key.starts_with("segment:") || key.starts_with("circle:") ||
        key.starts_with("arc:") || key.starts_with("ellipse:") ||
        key.starts_with("elliptical_arc:") ||
        key.starts_with("bspline:") || key.starts_with("text:");
}

std::vector<zima::kernel::ViewerEdge> profile_preview_source_edges(
    const zima::sketcher::Sketch& evaluated_profile) {
    // Feature previews consume the same materialized curve graph as the
    // kernel request. Calling viewer_mesh() on the unevaluated source Sketch
    // uses editor-only semantic keys (for example corner_radius:) and must not
    // become a second profile.
    auto edges = evaluated_profile.viewer_mesh().edges;
    std::erase_if(edges, [](const auto& edge) {
        return !is_profile_preview_source_edge(edge);
    });
    return edges;
}

template <typename Request>
std::optional<zima::kernel::Vec3> profile_wall_start(
    const zima::sketcher::Sketch& sketch, const Request& request) {
    if (!request.wall || request.wall->end_point_id.empty() || request.outer_vertex_source_ids.empty()) return {};
    const auto* point=sketch.find_point(request.outer_vertex_source_ids.front());
    if (!point) throw std::runtime_error("Thin profile is missing its native endpoint");
    return sketch.world_point(point->x,point->y);
}

std::vector<zima::kernel::ViewerEdge> thin_profile_preview_edges(
        const zima::sketcher::Sketch& evaluated_profile,
        double thickness, ThinMode mode, bool canonical_winding = false,
        std::optional<zima::kernel::Vec3> start_point = std::nullopt,
        std::vector<std::vector<std::size_t>>* junction_indices = nullptr) {
    auto source = profile_preview_source_edges(evaluated_profile);
    if (source.empty() || thickness <= 1.0e-12) return source;
    std::vector<zima::kernel::Vec3> junctions;
    std::vector<std::pair<zima::kernel::Vec3,zima::kernel::Vec3>> junction_tangents;
    if(junction_indices)for(const auto& edge:source)if(!edge.points.empty()&&
            !edge.reference.semantic_key.starts_with("circle:")&&
            !edge.reference.semantic_key.starts_with("ellipse:")) {
        junctions.push_back(edge.points.front());junctions.push_back(edge.points.back());
        const auto separator=edge.reference.semantic_key.find(':');
        if(separator!=std::string::npos)for(const auto& point:{edge.points.front(),edge.points.back()}) {
            const auto local=evaluated_profile.local_point(point);
            if(const auto tangent=evaluated_profile.curve_tangent_at_point(edge.reference.semantic_key.substr(separator+1),local[0],local[1])) {
                const auto origin=evaluated_profile.world_point(0,0),along=evaluated_profile.world_point((*tangent)[0],(*tangent)[1]);
                junction_tangents.push_back({point,{along.x-origin.x,along.y-origin.y,along.z-origin.z}});
            }
        }
    }
    const auto distance = [](const auto& a, const auto& b) {
        return std::hypot(std::hypot(a.x-b.x, a.y-b.y), a.z-b.z);
    };
    constexpr double tolerance = 1.0e-7;
    std::vector<std::vector<zima::kernel::Vec3>> chains;
    while (!source.empty()) {
        auto points = std::move(source.back().points);
        source.pop_back();
        bool extended = true;
        while (extended && !source.empty()) {
            extended = false;
            for (auto candidate = source.begin(); candidate != source.end(); ++candidate) {
                if (distance(points.back(), candidate->points.front()) <= tolerance) {
                    points.insert(points.end(), std::next(candidate->points.begin()),
                        candidate->points.end());
                } else if (distance(points.back(), candidate->points.back()) <= tolerance) {
                    std::reverse(candidate->points.begin(), candidate->points.end());
                    points.insert(points.end(), std::next(candidate->points.begin()),
                        candidate->points.end());
                } else if (distance(points.front(), candidate->points.back()) <= tolerance) {
                    points.insert(points.begin(), candidate->points.begin(),
                        std::prev(candidate->points.end()));
                } else if (distance(points.front(), candidate->points.front()) <= tolerance) {
                    std::reverse(candidate->points.begin(), candidate->points.end());
                    points.insert(points.begin(), candidate->points.begin(),
                        std::prev(candidate->points.end()));
                } else continue;
                source.erase(candidate);
                extended = true;
                break;
            }
        }
        chains.push_back(std::move(points));
    }
    auto normal = evaluated_profile.resolved_normal;
    const double normal_length = std::hypot(std::hypot(normal.x, normal.y), normal.z);
    if (normal_length <= 1.0e-12) return {};
    normal = {normal.x/normal_length, normal.y/normal_length, normal.z/normal_length};
    const auto offset_chain = [&](const std::vector<zima::kernel::Vec3>& points,
                                  double amount) {
        if (std::abs(amount) <= 1.0e-12) return points;
        const bool closed = points.size() > 2 &&
            distance(points.front(), points.back()) <= tolerance;
        const std::size_t count = closed ? points.size() - 1 : points.size();
        std::vector<zima::kernel::Vec3> sides(count - (closed ? 0 : 1));
        for (std::size_t index = 0; index < sides.size(); ++index) {
            const auto& a = points[index];
            const auto& b = points[(index + 1) % count];
            zima::kernel::Vec3 tangent{b.x-a.x, b.y-a.y, b.z-a.z};
            const double length = std::hypot(std::hypot(tangent.x,tangent.y),tangent.z);
            if (length <= 1.0e-12) return std::vector<zima::kernel::Vec3>{};
            tangent = {tangent.x/length,tangent.y/length,tangent.z/length};
            sides[index] = {normal.y*tangent.z-normal.z*tangent.y,
                normal.z*tangent.x-normal.x*tangent.z,
                normal.x*tangent.y-normal.y*tangent.x};
        }
        std::vector<zima::kernel::Vec3> result(count);
        const auto native_side=[&](std::size_t index,zima::kernel::Vec3 fallback) {
            // Use exact native tangents at a Sketch junction. Adjacent display
            // chords would otherwise shift a rounded corner's rail sideways.
            const zima::kernel::Vec3 along{fallback.y*normal.z-fallback.z*normal.y,
                fallback.z*normal.x-fallback.x*normal.z,fallback.x*normal.y-fallback.y*normal.x};
            double best=-1.;auto side=fallback;
            for(const auto& [point,direction]:junction_tangents)if(distance(point,points[index])<=tolerance) {
                const double length=std::hypot(direction.x,direction.y,direction.z);if(length<1e-12)continue;
                const double alignment=(along.x*direction.x+along.y*direction.y+along.z*direction.z)/length;
                if(std::abs(alignment)<=best)continue;best=std::abs(alignment);
                const double scale=(alignment<0?-1.:1.)/length;
                side={(normal.y*direction.z-normal.z*direction.y)*scale,
                    (normal.z*direction.x-normal.x*direction.z)*scale,(normal.x*direction.y-normal.y*direction.x)*scale};
            }
            return side;
        };
        for (std::size_t index = 0; index < count; ++index) {
            zima::kernel::Vec3 shift;
            if (!closed && index == 0) shift = native_side(index,sides.front());
            else if (!closed && index + 1 == count) shift = native_side(index,sides.back());
            else {
                const auto before = native_side(index,sides[(index + sides.size() - 1) % sides.size()]);
                const auto after = native_side(index,sides[index % sides.size()]);
                const double denominator = std::max(1.0e-6,
                    1.0 + before.x*after.x + before.y*after.y + before.z*after.z);
                shift = {(before.x+after.x)/denominator,
                    (before.y+after.y)/denominator,
                    (before.z+after.z)/denominator};
                const double miter = std::hypot(std::hypot(shift.x,shift.y),shift.z);
                if (miter > 100.0) return std::vector<zima::kernel::Vec3>{};
            }
            result[index] = {points[index].x + shift.x*amount,
                points[index].y + shift.y*amount,
                points[index].z + shift.z*amount};
        }
        if (closed) result.push_back(result.front());
        return result;
    };
    const double half = thickness * 0.5;
    const double first_distance = mode == ThinMode::OtherSide ? -thickness
        : mode == ThinMode::Symmetric ? -half : 0.0;
    const double second_distance = mode == ThinMode::OneSide ? thickness
        : mode == ThinMode::Symmetric ? half : 0.0;
    std::vector<zima::kernel::ViewerEdge> result;
    for (auto chain : chains) {
        if(canonical_winding){
            if(distance(chain.front(),chain.back())<=tolerance){
                zima::kernel::Vec3 area{};
                for(std::size_t i=0;i+1<chain.size();++i){const auto& a=chain[i];const auto& b=chain[i+1];area.x+=a.y*b.z-a.z*b.y;area.y+=a.z*b.x-a.x*b.z;area.z+=a.x*b.y-a.y*b.x;}
                if(area.x*normal.x+area.y*normal.y+area.z*normal.z<0)std::reverse(chain.begin(),chain.end());
            }else if(start_point&&distance(chain.back(),*start_point)<distance(chain.front(),*start_point))std::reverse(chain.begin(),chain.end());
        }
        auto first = offset_chain(chain, first_distance);
        auto second = offset_chain(chain, second_distance);
        if (first.empty() || second.empty()) continue;
        const bool closed = distance(chain.front(), chain.back()) <= tolerance;
        bool first_is_inside = true;
        if (closed) {
            // Signed offset direction depends on Sketch winding.  Name a
            // closed Thin boundary by its geometric role, never by offset
            // index/mode, so reversing the Sketch or switching One side /
            // Other side / Symmetric cannot exchange persisted face names.
            const auto area_measure = [&](const auto& points) {
                zima::kernel::Vec3 area{};
                for (std::size_t index = 0; index + 1 < points.size(); ++index) {
                    const auto& a = points[index];
                    const auto& b = points[index + 1];
                    area.x += a.y*b.z-a.z*b.y;
                    area.y += a.z*b.x-a.x*b.z;
                    area.z += a.x*b.y-a.y*b.x;
                }
                return std::abs(area.x*normal.x + area.y*normal.y + area.z*normal.z);
            };
            first_is_inside = area_measure(first) < area_measure(second);
        }
        const auto first_role = first_is_inside ? "inside" : "outside";
        const auto second_role = first_is_inside ? "outside" : "inside";
        if(junction_indices) {
            std::vector<std::size_t> indices;
            const auto count=closed?chain.size()-1:chain.size();
            for(std::size_t i=0;i<count;++i)
                if(std::ranges::any_of(junctions,[&](const auto& p){return distance(p,chain[i])<=tolerance;}))indices.push_back(i);
            if(indices.empty())indices=closed?std::vector<std::size_t>{count/4}:std::vector<std::size_t>{0,count-1};
            junction_indices->push_back(indices);junction_indices->push_back(std::move(indices));
            if(!closed){junction_indices->push_back({0,1});junction_indices->push_back({0,1});}
        }
        result.push_back({std::move(first),
            {evaluated_profile.id, "thin:" + std::string(first_role), {}}});
        result.push_back({std::move(second),
            {evaluated_profile.id, "thin:" + std::string(second_role), {}}});
        if (!closed) {
            result.push_back({{result[result.size()-2].points.front(),
                               result.back().points.front()},
                              {evaluated_profile.id, "thin:profile_start", {}}});
            result.push_back({{result[result.size()-3].points.back(),
                               result[result.size()-2].points.back()},
                              {evaluated_profile.id, "thin:profile_end", {}}});
        }
    }
    return result;
}

} // namespace

std::vector<zima::kernel::ViewerEdge> PartDocument::extrusion_preview_edges(
    const HistoryContainer& container, double through_all_span,
    double through_all_reverse_span, double draft_angle_degrees,
    const PartDocument* reference_document, double up_to_path_correction, bool from_target_surface) const {
    if (container.feature_kind != FeatureKind::Extrusion) return {};
    const auto sketch = std::find_if(sketches.begin(), sketches.end(),
        [&](const auto& value) { return value.id == container.extrusion.sketch_id; });
    if (sketch == sketches.end()) return {};
    const auto& parameters = container.extrusion;
    const bool legacy_definition = parameters.extent != ExtrusionExtent::Blind ||
        (parameters.height != 10.0 && parameters.length_forward == 10.0 &&
         parameters.extent_mode == ProfileExtentMode::OneSide &&
         parameters.end_condition_forward == EndCondition::Length &&
         parameters.end_targets_forward.empty());
    const double forward = legacy_definition ? parameters.height
                                              : parameters.length_forward;
    const double reverse = legacy_definition ? 0.0
        : parameters.extent_mode == ProfileExtentMode::OneSide
        ? 0.0
        : parameters.extent_mode == ProfileExtentMode::Symmetric
            ? forward : parameters.length_reverse;
    const auto evaluated_profile = sketch->evaluated_profile_sketch();
    auto request = body_profile_request(evaluated_profile,
        forward + reverse, parameters.direction, parameters.result_type,
        parameters.thin_thickness, parameters.thin_mode);
    const double length = std::sqrt(request.direction.x * request.direction.x +
                                    request.direction.y * request.direction.y +
                                    request.direction.z * request.direction.z);
    const zima::kernel::Vec3 unit{request.direction.x / length,
                                  request.direction.y / length,
                                  request.direction.z / length};
    const auto forward_condition=legacy_definition
        ? parameters.extent==ExtrusionExtent::ThroughAll?EndCondition::ThroughAll:parameters.extent==ExtrusionExtent::Blind?EndCondition::Length:EndCondition::UpTo
        : parameters.end_condition_forward;
    const auto reverse_condition=parameters.extent_mode==ProfileExtentMode::OneSide?EndCondition::Length:
        parameters.extent_mode==ProfileExtentMode::Symmetric?forward_condition:parameters.end_condition_reverse;
    std::optional<ExtrusionParameters::EndTarget> forward_target,reverse_target;
    if(!parameters.end_targets_forward.empty())forward_target=parameters.end_targets_forward.front();
    if(!parameters.end_targets_reverse.empty())reverse_target=parameters.end_targets_reverse.front();
    if(legacy_definition && forward_condition==EndCondition::UpTo) {
        forward_target=ExtrusionParameters::EndTarget{};forward_target->kind=parameters.extent==ExtrusionExtent::UpToPlane?EndTargetKind::Plane:EndTargetKind::Face;
        forward_target->reference=parameters.target_face;forward_target->fallback_origin=parameters.target_plane_origin;
        forward_target->fallback_normal=parameters.target_plane_normal;forward_target->fallback_triangles=parameters.target_surface_triangles;
    }
    if(!legacy_definition) {
        if(forward_condition==EndCondition::UpTo && forward_target && (forward_target->kind==EndTargetKind::Point||profile_target_is_datum(forward_target->reference)))forward_target=resolved_extrusion_end_target(reference_document?*reference_document:*this,container,*forward_target,!forward_target->reference.instance_path.empty(),true);
        if(parameters.extent_mode==ProfileExtentMode::TwoSides && reverse_condition==EndCondition::UpTo && reverse_target && (reverse_target->kind==EndTargetKind::Point||profile_target_is_datum(reverse_target->reference)))reverse_target=resolved_extrusion_end_target(reference_document?*reference_document:*this,container,*reverse_target,!reverse_target->reference.instance_path.empty(),true);
    }
    for(auto* target:{&forward_target,&reverse_target})if(*target&&(*target)->kind==EndTargetKind::Point) {
        (*target)->kind=EndTargetKind::Plane;(*target)->fallback_normal=unit;
    }
    if(parameters.extent_mode==ProfileExtentMode::Symmetric && forward_condition==EndCondition::UpTo && forward_target) {
        reverse_target=forward_target;const auto base=evaluated_profile.world_point(0,0);
        const auto reflect=[&](zima::kernel::Vec3 p){const double d=(p.x-base.x)*unit.x+(p.y-base.y)*unit.y+(p.z-base.z)*unit.z;return zima::kernel::Vec3{p.x-2*d*unit.x,p.y-2*d*unit.y,p.z-2*d*unit.z};};
        reverse_target->fallback_origin=reflect(reverse_target->fallback_origin);
        const auto n=reverse_target->fallback_normal;const double dot=n.x*unit.x+n.y*unit.y+n.z*unit.z;
        reverse_target->fallback_normal={n.x-2*dot*unit.x,n.y-2*dot*unit.y,n.z-2*dot*unit.z};
        for(auto& p:reverse_target->fallback_triangles)p=reflect(p);
    }
    const auto original_forward_target=from_target_surface?forward_target:std::nullopt;
    const auto original_reverse_target=from_target_surface?reverse_target:std::nullopt;
    if(from_target_surface&&!forward_target)return {};
    if(up_to_path_correction!=0) {
        // Translate the resolved support along the sweep, as in the exact
        // ordered-limit calculation. This is a transient viewer copy only.
        const auto advance=[&](auto& target,double sign) {
            if(!target)return;
            const auto move=[&](auto& point){point.x+=sign*unit.x*up_to_path_correction;
                point.y+=sign*unit.y*up_to_path_correction;point.z+=sign*unit.z*up_to_path_correction;};
            move(target->fallback_origin);for(auto& point:target->fallback_triangles)move(point);
        };
        if(forward_condition==EndCondition::UpTo)advance(forward_target,1.);
        if(reverse_condition==EndCondition::UpTo)advance(reverse_target,-1.);
    }
    const auto surface_distance=[&](const zima::kernel::Vec3& point,const zima::kernel::Vec3& ray,const std::vector<zima::kernel::Vec3>& triangles) {
        double nearest = std::numeric_limits<double>::infinity();
        for (std::size_t index = 0; index < triangles.size(); index += 3) {
            const auto& v0 = triangles[index];
            const auto& v1 = triangles[index + 1];
            const auto& v2 = triangles[index + 2];
            const zima::kernel::Vec3 edge1{v1.x - v0.x, v1.y - v0.y, v1.z - v0.z};
            const zima::kernel::Vec3 edge2{v2.x - v0.x, v2.y - v0.y, v2.z - v0.z};
            const zima::kernel::Vec3 h{ray.y * edge2.z - ray.z * edge2.y,
                                       ray.z * edge2.x - ray.x * edge2.z,
                                       ray.x * edge2.y - ray.y * edge2.x};
            const double determinant = edge1.x * h.x + edge1.y * h.y + edge1.z * h.z;
            if (std::abs(determinant) <= 1e-12) continue;
            const double inverse = 1.0 / determinant;
            const zima::kernel::Vec3 s{point.x - v0.x, point.y - v0.y, point.z - v0.z};
            const double u = inverse * (s.x * h.x + s.y * h.y + s.z * h.z);
            if (u < -1e-9 || u > 1.0 + 1e-9) continue;
            const zima::kernel::Vec3 q{s.y * edge1.z - s.z * edge1.y,
                                       s.z * edge1.x - s.x * edge1.z,
                                       s.x * edge1.y - s.y * edge1.x};
            const double v = inverse * (ray.x * q.x + ray.y * q.y + ray.z * q.z);
            if (v < -1e-9 || u + v > 1.0 + 1e-9) continue;
            const double distance = inverse *
                (edge2.x * q.x + edge2.y * q.y + edge2.z * q.z);
            if (distance < -1e-9) continue;
            if (distance < nearest - 1e-7) {
                nearest = std::max(0.0, distance);
            }
        }
        if (!std::isfinite(nearest)) {
            throw std::runtime_error("Extrusion profile misses target surface");
        }
        return nearest;
    };
    std::optional<DraftPreview> draft_preview;
    if(draft_angle_degrees!=0)draft_preview.emplace(request);
    const double draft_slope=std::tan(draft_angle_degrees*std::numbers::pi/180.);
    const auto endpoint=[&](const zima::kernel::Vec3& point,bool backwards,bool wall_overhang=false,bool original=false) {
        const auto condition=backwards?reverse_condition:forward_condition;
        const auto& target=original?(backwards?original_reverse_target:original_forward_target):
            (backwards?reverse_target:forward_target);
        const zima::kernel::Vec3 ray=backwards?zima::kernel::Vec3{-unit.x,-unit.y,-unit.z}:unit;
        double distance=backwards?reverse:forward;
        if(condition==EndCondition::ThroughAll)distance=backwards && through_all_reverse_span>0?through_all_reverse_span:through_all_span;
        if(condition==EndCondition::UpTo && target) {
            if(target->kind==EndTargetKind::Plane) {
                const auto n=target->fallback_normal,o=target->fallback_origin;const double dot=ray.x*n.x+ray.y*n.y+ray.z*n.z;
                if(std::abs(dot)<=1e-12)throw std::runtime_error("Extrusion direction is parallel to target plane");
                distance=((o.x-point.x)*n.x+(o.y-point.y)*n.y+(o.z-point.z)*n.z)/dot;
            } else distance=surface_distance(point,ray,target->fallback_triangles);
            if(!std::isfinite(distance)||(!wall_overhang && distance < -1e-9))throw std::runtime_error("Extrusion profile crosses target plane");
            if(std::abs(distance)<=1e-9)distance=0.0;
        }
        if(draft_preview&&condition==EndCondition::UpTo&&target&&distance!=0.0) {
            bool converged=false;
            for(int iteration=0;iteration<40;++iteration){
                const auto shifted=draft_preview->offset(point,distance*draft_slope);
                const zima::kernel::Vec3 directed{ray.x+(shifted.x-point.x)/distance,
                    ray.y+(shifted.y-point.y)/distance,ray.z+(shifted.z-point.z)/distance};
                double next;
                if(target->kind==EndTargetKind::Plane){const auto n=target->fallback_normal,o=target->fallback_origin;
                    const double divisor=directed.x*n.x+directed.y*n.y+directed.z*n.z;
                    if(std::abs(divisor)<1e-12)throw std::runtime_error("Extrusion direction is parallel to target plane");
                    next=((o.x-point.x)*n.x+(o.y-point.y)*n.y+(o.z-point.z)*n.z)/divisor;
                }else next=surface_distance(point,directed,target->fallback_triangles);
                if(!std::isfinite(next)||(!wall_overhang && next < -1e-9))throw std::runtime_error("Extrusion profile crosses target plane");
                converged=std::abs(next-distance)<1e-8;distance=next;if(converged)break;
            }
            if(!converged)throw std::runtime_error("Draft cannot preserve the profile; reduce the angle or length.");
        }
        const auto shifted=draft_preview?draft_preview->offset(point,distance*draft_slope):point;
        return zima::kernel::Vec3{shifted.x+ray.x*distance,shifted.y+ray.y*distance,shifted.z+ray.z*distance};
    };
    std::vector<zima::kernel::ViewerEdge> result;
    const bool thin=parameters.result_type==ProfileResultType::Thin;
    if(thin) {
        // Validate the authored path, then trim thickness overhang at the
        // limits. The kernel uses the same distinction at a zero-length end.
        for(const auto& edge:profile_preview_source_edges(evaluated_profile))
            for(const auto& point:edge.points){static_cast<void>(endpoint(point,true));static_cast<void>(endpoint(point,false));}
    }
    std::vector<std::vector<std::size_t>> junction_indices;
    const auto profile_edges = parameters.result_type == ProfileResultType::Thin
        ? thin_profile_preview_edges(evaluated_profile,
              parameters.thin_thickness,
              parameters.thin_mode, true, profile_wall_start(evaluated_profile,request), &junction_indices)
        : profile_preview_source_edges(evaluated_profile);
    std::set<std::array<double,6>> longitudinal_edges;
    std::size_t source_index{};
    for (const auto& source : profile_edges) {
        const auto index_in_profile=source_index++;
        if (source.points.size() < 2) continue;
        // A symmetric relief consists of two separate layers. Each uses its
        // own original and corrected target, never a bridge across the Sketch.
        const auto append_layer=[&](bool backwards) {
        zima::kernel::ViewerEdge start = source;
        const auto profile_role = source.reference.semantic_key.starts_with("thin:")
            ? ":" + source.reference.semantic_key : std::string{};
        start.reference = {container.id, "preview:start" + profile_role, {}};
        for(auto& point:start.points)point=from_target_surface?endpoint(point,backwards,thin,true):endpoint(point,true,thin);
        zima::kernel::ViewerEdge end;end.reference={container.id,"preview:end"+profile_role,{}};
        end.points.reserve(source.points.size());for(const auto& point:source.points)end.points.push_back(endpoint(point,from_target_surface?backwards:false,thin));
        if(reverse_condition==EndCondition::ThroughAll)start.preview_terminal_dashed=true;
        if(forward_condition==EndCondition::ThroughAll)end.preview_terminal_dashed=true;
        result.push_back(start);
        result.push_back(end);
        const auto distance = [](const auto& first, const auto& second) {
            return std::hypot(std::hypot(first.x-second.x,
                                         first.y-second.y),
                              first.z-second.z);
        };
        const bool closed = source.points.size() > 3 &&
            distance(source.points.front(), source.points.back()) <= 1.0e-7;
        const std::size_t distinct_count = closed
            ? source.points.size() - 1 : source.points.size();
        // Thin offset chains retain the native curve junctions. Tessellation
        // samples inside a circle/arc/spline are not longitudinal edges.
        const std::vector<std::size_t> samples = thin&&index_in_profile<junction_indices.size()
            ? junction_indices[index_in_profile] : closed
            ? std::vector<std::size_t>{distinct_count / 4}
            : std::vector<std::size_t>{0, source.points.size() - 1};
        for (const auto index : samples) {
            if(distance(start.points[index],end.points[index])<=1.0e-9)continue;
            const auto a=start.points[index],b=end.points[index];
            if(thin&&!longitudinal_edges.insert({a.x,a.y,a.z,b.x,b.y,b.z}).second)continue;
            result.push_back({{start.points[index], end.points[index]},
                              {container.id, "preview:side", {}}});
        }
        };
        append_layer(false);
        if(from_target_surface&&parameters.extent_mode==ProfileExtentMode::Symmetric)append_layer(true);
    }
    if(thin) {
        using namespace zima::kernel;
        std::vector<std::pair<Vec3,Vec3>> clipping_planes;
        const auto add_limit=[&](EndCondition condition,const auto& target,Vec3 ray) {
            if(condition!=EndCondition::UpTo||!target||target->kind!=EndTargetKind::Plane)return;
            const auto normal=dimension_unit(target->fallback_normal);
            clipping_planes.emplace_back(target->fallback_origin,
                dimension_scale(normal,dimension_dot(normal,ray)>0?1.0:-1.0));
        };
        add_limit(forward_condition,forward_target,unit);
        add_limit(reverse_condition,reverse_target,dimension_scale(unit,-1.0));
        if(!clipping_planes.empty()&&parameters.extent_mode==ProfileExtentMode::OneSide)
            clipping_planes.emplace_back(evaluated_profile.world_point(0,0),dimension_scale(unit,-1.0));
        for(const auto& [origin,normal]:clipping_planes) {
            std::vector<ViewerEdge> clipped;
            for(const auto& edge:result) {
                auto piece=edge;piece.points.clear();
                const auto flush=[&]{if(piece.points.size()>1)clipped.push_back(piece);piece.points.clear();};
                for(std::size_t i=1;i<edge.points.size();++i) {
                    auto a=edge.points[i-1],b=edge.points[i];
                    const double da=dimension_dot(dimension_sub(a,origin),normal),db=dimension_dot(dimension_sub(b,origin),normal);
                    if(da>1e-9&&db>1e-9){flush();continue;}
                    if((da>1e-9)!=(db>1e-9)) {
                        const auto contact=dimension_add(a,dimension_scale(dimension_sub(b,a),da/(da-db)));
                        if(da>1e-9)a=contact;else b=contact;
                    }
                    if(dimension_dot(dimension_sub(a,b),dimension_sub(a,b))<1e-20)continue;
                    if(!piece.points.empty()&&dimension_dot(dimension_sub(piece.points.back(),a),dimension_sub(piece.points.back(),a))>1e-16)flush();
                    if(piece.points.empty())piece.points.push_back(a);
                    piece.points.push_back(b);
                }
                flush();
            }
            result=std::move(clipped);
        }
    }
    return result;
}

std::vector<zima::kernel::ViewerEdge> PartDocument::extrusion_preview_edges(
    const HistoryContainer& container,
    const zima::kernel::ViewerMesh& through_all_input, double draft_angle_degrees,
    const PartDocument* reference_document, double up_to_path_correction, bool from_target_surface) const {
    const auto& parameters = container.extrusion;
    const bool needs_input_bounds =
        parameters.extent == ExtrusionExtent::ThroughAll ||
        parameters.end_condition_forward == EndCondition::ThroughAll ||
        (parameters.extent_mode != ProfileExtentMode::OneSide &&
         parameters.extent_mode != ProfileExtentMode::Symmetric &&
         parameters.end_condition_reverse == EndCondition::ThroughAll);
    if (!needs_input_bounds) {
        return extrusion_preview_edges(container,1000,0,draft_angle_degrees,reference_document,up_to_path_correction,from_target_surface);
    }
    const auto sketch = std::find_if(sketches.begin(), sketches.end(),
        [&](const auto& value) { return value.id == container.extrusion.sketch_id; });
    if (sketch == sketches.end()) return {};
    const auto request = body_profile_request(*sketch, 1.0,container.extrusion.direction,
        container.extrusion.result_type,container.extrusion.thin_thickness,container.extrusion.thin_mode);
    const double norm = std::hypot(std::hypot(request.direction.x,
        request.direction.y), request.direction.z);
    if (norm <= 1.0e-12) return {};
    const zima::kernel::Vec3 unit{request.direction.x / norm,
        request.direction.y / norm, request.direction.z / norm};
    const auto profile_mesh = sketch->viewer_mesh();
    const auto profile_edge = std::find_if(profile_mesh.edges.begin(),
        profile_mesh.edges.end(), [](const auto& edge) {
            return !edge.construction && !edge.points.empty();
        });
    if (profile_edge == profile_mesh.edges.end()) return {};
    const auto& origin = profile_edge->points.front();
    double farthest_forward{};
    double farthest_reverse{};
    std::optional<zima::kernel::Vec3> lower;
    zima::kernel::Vec3 upper;
    const auto include = [&](const zima::kernel::Vec3& point) {
        if (!lower) { lower=point;upper=point;return; }
        lower->x = std::min(lower->x, point.x);
        lower->y = std::min(lower->y, point.y);
        lower->z = std::min(lower->z, point.z);
        upper.x = std::max(upper.x, point.x);
        upper.y = std::max(upper.y, point.y);
        upper.z = std::max(upper.z, point.z);
    };
    for (const auto& point : through_all_input.vertices) include(point);
    // Final-first checkpoints may deliberately omit the unused face
    // triangulation while retaining the exact body edges. The analytical
    // Through All preview still needs the same finite input envelope as the
    // Properties rollback preview; deriving it from persisted edge samples
    // avoids both an OCCT calculation and the misleading +/-1000 mm fallback.
    if (!lower) for (const auto& edge : through_all_input.edges)
        if (!edge.construction && !edge.overlay)
            for (const auto& point : edge.points) include(point);
    if (!lower) for (const auto& edge : through_all_input.original_references.edges)
        if (!edge.construction)
            for (const auto& point : edge.points) include(point);
    if (!lower) {
        return extrusion_preview_edges(container,1000,0,draft_angle_degrees,
            reference_document,up_to_path_correction,from_target_surface);
    }
    for (unsigned mask = 0; mask < 8; ++mask) {
        const zima::kernel::Vec3 corner{mask & 1 ? upper.x : lower->x,
            mask & 2 ? upper.y : lower->y, mask & 4 ? upper.z : lower->z};
        const double projection = (corner.x-origin.x)*unit.x +
            (corner.y-origin.y)*unit.y + (corner.z-origin.z)*unit.z;
        farthest_forward = std::max(farthest_forward, projection);
        farthest_reverse = std::max(farthest_reverse, -projection);
    }
    const double diagonal = std::hypot(std::hypot(upper.x-lower->x,
        upper.y-lower->y), upper.z-lower->z);
    const double margin = std::max(1.0, diagonal * 1.0e-4);
    return extrusion_preview_edges(container,
        std::max(1.0, farthest_forward + margin),
        std::max(1.0, farthest_reverse + margin),draft_angle_degrees,reference_document,up_to_path_correction,from_target_surface);
}

std::vector<zima::kernel::ViewerEdge> PartDocument::primitive_preview_edges(
        const HistoryContainer& container) const {
    if(container.feature_kind==FeatureKind::MechVPulley)return mech_v_pulley_preview_edges(container);
    if(container.feature_kind==FeatureKind::MechGroove)return mech_groove_preview_edges(container);
    std::vector<zima::kernel::ViewerEdge> result;
    const zima::kernel::Vec3 rotation{container.placement.rotation_x,
        container.placement.rotation_y, container.placement.rotation_z};
    const zima::kernel::Vec3 translation{container.placement.x,
        container.placement.y, container.placement.z};
    const auto world = [&](zima::kernel::Vec3 point) {
        point = rotated_vector(point, rotation);
        return zima::kernel::Vec3{point.x + translation.x,
            point.y + translation.y, point.z + translation.z};
    };
    const auto append = [&](std::vector<zima::kernel::Vec3> points,
                            const std::string& role) {
        zima::kernel::ViewerEdge edge;
        edge.reference = {container.id, "preview:" + role, {}};
        if(role=="hole:bore:end" && container.hole.bore_end_condition==EndCondition::ThroughAll)
            edge.preview_terminal_dashed=true;
        edge.points.reserve(points.size());
        for (auto point : points) edge.points.push_back(world(point));
        result.push_back(std::move(edge));
    };
    const auto circle = [&](double radius, double z, const std::string& role,
                            int plane = 0) {
        constexpr int samples = 64;
        std::vector<zima::kernel::Vec3> points;
        points.reserve(samples + 1);
        for (int sample = 0; sample <= samples; ++sample) {
            const double angle = 2.0 * std::numbers::pi * sample / samples;
            const double a = radius * std::cos(angle);
            const double b = radius * std::sin(angle);
            points.push_back(plane == 0 ? zima::kernel::Vec3{a, b, z}
                : plane == 1 ? zima::kernel::Vec3{a, z, b}
                             : zima::kernel::Vec3{z, a, b});
        }
        append(std::move(points), role);
    };
    if (container.feature_kind == FeatureKind::Hole) {
        const double radius = container.hole.diameter * 0.5;
        const double height = container.hole.bore_length;
        const bool referenced_work_plane = std::any_of(
            container.placement.references.begin(),
            container.placement.references.end(), [](const auto& reference) {
                return !reference.orientation_only && reference.supports_offset && !reference.perpendicular_distance &&
                    !reference.owner_id.empty();
            });
        if (referenced_work_plane) {
            circle(radius, 0.0, "hole:bore:start", 1);
            circle(radius, height, "hole:bore:end", 1);
            for (int index = 0; index < 1; ++index) {
                const double angle = 0.5 * std::numbers::pi * index;
                const double x = radius * std::cos(angle);
                const double z = radius * std::sin(angle);
                append({{x, 0.0, z}, {x, height, z}},
                    "hole:bore:side:" + std::to_string(index));
            }
        } else {
            circle(radius, 0.0, "hole:bore:start");
            circle(radius, height, "hole:bore:end");
            for (int index = 0; index < 1; ++index) {
                const double angle = 0.5 * std::numbers::pi * index;
                const double x = radius * std::cos(angle);
                const double y = radius * std::sin(angle);
                append({{x, y, 0.0}, {x, y, height}},
                    "hole:bore:side:" + std::to_string(index));
            }
        }
    } else if (container.feature_kind == FeatureKind::TwistedSheet) {
        const auto& p=container.twisted_sheet;
        const double width_sign=p.sheet_attachment&&container.placement.references.size()>=3&&
            container.placement.references[2].flip?-1.0:1.0;
        const double total=(p.reverse?-1.0:1.0)*p.angle_degrees*
            std::numbers::pi/180.0;
        const double across_center=p.sheet_attachment?p.width/2.0:0.0;
        const double through_center=p.sheet_attachment?p.thickness/2.0:0.0;
        constexpr int samples=48;
        const auto local=[&](double across,double through,double fraction) {
            across-=across_center;through-=through_center;
            const double angle=total*zima::kernel::sheet_material::twist_progress(fraction),
                c=std::cos(angle),s=std::sin(angle);
            const double twisted_across=across*c-through*s;
            const double twisted_through=across*s+through*c;
            // The universal sheet-edge frame is Y = selected boundary edge,
            // Z = continuation from the joining cap and -X = material
            // thickness.  A free Twisted Sheet retains its ordinary
            // X=width/Y=thickness/Z=length frame.
            return p.sheet_attachment
                ? zima::kernel::Vec3{p.attachment_material_side*(-through_center-twisted_through),
                    width_sign*(across_center+twisted_across),p.length*fraction}
                : zima::kernel::Vec3{across_center+twisted_across,
                    through_center+twisted_through,p.length*fraction};
        };
        for(const double through:{p.sheet_attachment?0.0:-p.thickness/2,
                                  p.sheet_attachment?p.thickness:p.thickness/2}) {
            for(const double across:{p.sheet_attachment?0.0:-p.width/2,
                                     p.sheet_attachment?p.width:p.width/2}) {
                std::vector<zima::kernel::Vec3> rail;
                for(int i=0;i<=samples;++i)
                    rail.push_back(local(across,through,static_cast<double>(i)/samples));
                append(std::move(rail),"twist:rail");
            }
        }
        for(const auto [fraction,label]:std::array<std::pair<double,const char*>,2>{{
                {0.0,"twist:start"},{1.0,"twist:end"}}}) {
            const double left=p.sheet_attachment?0.0:-p.width/2;
            const double right=p.sheet_attachment?p.width:p.width/2;
            const double low=p.sheet_attachment?0.0:-p.thickness/2;
            const double high=p.sheet_attachment?p.thickness:p.thickness/2;
            append({local(left,low,fraction),local(right,low,fraction),
                    local(right,high,fraction),local(left,high,fraction),
                    local(left,low,fraction)},label);
        }
    }
    return result;
}

std::vector<zima::kernel::ViewerEdge> PartDocument::primitive_preview_edges(
        const HistoryContainer& container,
        const zima::kernel::ViewerMesh& through_all_input) const {
    if (container.feature_kind != FeatureKind::Hole ||
        container.hole.bore_end_condition != EndCondition::ThroughAll ||
        through_all_input.vertices.empty()) {
        return primitive_preview_edges(container);
    }
    const bool referenced_work_plane = std::any_of(
        container.placement.references.begin(),
        container.placement.references.end(), [](const auto& reference) {
            return !reference.orientation_only && reference.supports_offset && !reference.perpendicular_distance &&
                !reference.owner_id.empty();
        });
    auto direction = rotated_vector(referenced_work_plane
            ? zima::kernel::Vec3{0.0, 1.0, 0.0}
            : zima::kernel::Vec3{0.0, 0.0, 1.0},
        {container.placement.rotation_x, container.placement.rotation_y,
         container.placement.rotation_z});
    const double direction_length = std::hypot(
        std::hypot(direction.x, direction.y), direction.z);
    if (direction_length <= 1.0e-12) return primitive_preview_edges(container);
    direction = {direction.x/direction_length, direction.y/direction_length,
        direction.z/direction_length};
    const zima::kernel::Vec3 origin{container.placement.x,
        container.placement.y, container.placement.z};
    zima::kernel::Vec3 lower = through_all_input.vertices.front();
    zima::kernel::Vec3 upper = lower;
    for (const auto& point : through_all_input.vertices) {
        lower.x = std::min(lower.x, point.x); lower.y = std::min(lower.y, point.y);
        lower.z = std::min(lower.z, point.z); upper.x = std::max(upper.x, point.x);
        upper.y = std::max(upper.y, point.y); upper.z = std::max(upper.z, point.z);
    }
    const double diagonal = std::hypot(std::hypot(upper.x-lower.x,
        upper.y-lower.y), upper.z-lower.z);
    const double margin = std::max(1.0, diagonal*1.0e-4);
    const auto subtract = [](const auto& left, const auto& right) {
        return zima::kernel::Vec3{left.x-right.x, left.y-right.y,
            left.z-right.z};
    };
    const auto cross = [](const auto& left, const auto& right) {
        return zima::kernel::Vec3{
            left.y*right.z-left.z*right.y,
            left.z*right.x-left.x*right.z,
            left.x*right.y-left.y*right.x};
    };
    const auto dot = [](const auto& left, const auto& right) {
        return left.x*right.x + left.y*right.y + left.z*right.z;
    };
    std::vector<double> intersections;
    intersections.reserve(through_all_input.triangles.size()/3);
    constexpr double intersection_tolerance = 1.0e-9;
    for (std::size_t triangle = 0;
         triangle + 2 < through_all_input.triangles.size(); triangle += 3) {
        const std::array indices{
            through_all_input.triangles[triangle],
            through_all_input.triangles[triangle+1],
            through_all_input.triangles[triangle+2]};
        if (std::ranges::any_of(indices, [&](const auto index) {
                return index >= through_all_input.vertices.size();
            })) continue;
        const auto& first = through_all_input.vertices[indices[0]];
        const auto edge_a = subtract(
            through_all_input.vertices[indices[1]], first);
        const auto edge_b = subtract(
            through_all_input.vertices[indices[2]], first);
        const auto perpendicular = cross(direction, edge_b);
        const double determinant = dot(edge_a, perpendicular);
        if (std::abs(determinant) <= intersection_tolerance) continue;
        const double inverse = 1.0/determinant;
        const auto from_first = subtract(origin, first);
        const double u = dot(from_first, perpendicular)*inverse;
        if (u < -intersection_tolerance || u > 1.0+intersection_tolerance)
            continue;
        const auto q = cross(from_first, edge_a);
        const double v = dot(direction, q)*inverse;
        if (v < -intersection_tolerance ||
            u+v > 1.0+intersection_tolerance) continue;
        const double parameter = dot(edge_b, q)*inverse;
        if (std::none_of(intersections.begin(), intersections.end(),
                [&](double value) {
                    return std::abs(value-parameter) <=
                        std::max(1.0, diagonal)*1.0e-7;
                })) intersections.push_back(parameter);
    }
    double start_parameter{};
    double end_parameter{};
    if (intersections.size() >= 2) {
        const auto [minimum, maximum] = std::minmax_element(
            intersections.begin(), intersections.end());
        start_parameter = *minimum-margin;
        end_parameter = *maximum+margin;
    } else {
        // Degenerate/non-closed display meshes cannot provide two crossings.
        // Keep the previous conservative persisted-mesh projection fallback.
        for (const auto& point : through_all_input.vertices) {
            const double projection = dot(subtract(point, origin), direction);
            start_parameter = std::min(start_parameter, projection);
            end_parameter = std::max(end_parameter, projection);
        }
        start_parameter -= margin;
        end_parameter += margin;
    }
    auto bounded = container;
    bounded.hole.bore_length = end_parameter-start_parameter;
    bounded.placement.x += direction.x*start_parameter;
    bounded.placement.y += direction.y*start_parameter;
    bounded.placement.z += direction.z*start_parameter;
    return primitive_preview_edges(bounded);
}

std::vector<zima::kernel::ViewerEdge> PartDocument::hole_thread_edges(
        const HistoryContainer& container,
        const zima::kernel::ViewerMesh* supporting_body,
        bool reverse,
        bool external_surface) const {
    if (container.feature_kind != FeatureKind::Hole ||
        !container.hole.thread_enabled ||
        container.hole.thread_length <= 0.0) return {};
    const double length = std::min(
        container.hole.thread_length, container.hole.bore_length);
    const double radius = std::max(
        container.hole.diameter, container.hole.thread_nominal_diameter) * 0.5;
    const zima::kernel::Vec3 rotation{container.placement.rotation_x,
        container.placement.rotation_y, container.placement.rotation_z};
    const zima::kernel::Vec3 translation{container.placement.x,
        container.placement.y, container.placement.z};
    const auto world = [&](zima::kernel::Vec3 point) {
        point = rotated_vector(point, rotation);
        point.x += translation.x;
        point.y += translation.y;
        point.z += translation.z;
        return point;
    };
    std::vector<zima::kernel::ViewerEdge> wires;
    const bool referenced_work_plane = std::any_of(
        container.placement.references.begin(),
        container.placement.references.end(), [](const auto& reference) {
            return !reference.orientation_only && reference.supports_offset && !reference.perpendicular_distance &&
                !reference.owner_id.empty();
        });
    const auto axial_point = [&](double radial_x, double radial_y, double axial) {
        if (reverse) axial = -axial;
        return referenced_work_plane
            ? zima::kernel::Vec3{radial_x, axial, radial_y}
            : zima::kernel::Vec3{radial_x, radial_y, axial};
    };
    const auto point_has_material = [&](const zima::kernel::Vec3& point) {
        if (supporting_body == nullptr || supporting_body->triangles.empty())
            return true;
        // Fixed oblique ray avoids the common vertex/edge degeneracies of an
        // axis-aligned parity test. The source mesh is the persisted result
        // of the explicit body calculation; this never invokes OCCT.
        const zima::kernel::Vec3 direction{0.811107, 0.324443, 0.486664};
        std::size_t hits{};
        for (std::size_t index = 0;
             index + 2 < supporting_body->triangles.size(); index += 3) {
            const auto& a = supporting_body->vertices[
                supporting_body->triangles[index]];
            const auto& b = supporting_body->vertices[
                supporting_body->triangles[index + 1]];
            const auto& c = supporting_body->vertices[
                supporting_body->triangles[index + 2]];
            const zima::kernel::Vec3 e1{b.x-a.x,b.y-a.y,b.z-a.z};
            const zima::kernel::Vec3 e2{c.x-a.x,c.y-a.y,c.z-a.z};
            const zima::kernel::Vec3 p{direction.y*e2.z-direction.z*e2.y,
                direction.z*e2.x-direction.x*e2.z,
                direction.x*e2.y-direction.y*e2.x};
            const double determinant = e1.x*p.x+e1.y*p.y+e1.z*p.z;
            if (std::abs(determinant) < 1.0e-12) continue;
            const double inverse = 1.0/determinant;
            const zima::kernel::Vec3 t{point.x-a.x,point.y-a.y,point.z-a.z};
            const double u = (t.x*p.x+t.y*p.y+t.z*p.z)*inverse;
            if (u < 0.0 || u > 1.0) continue;
            const zima::kernel::Vec3 q{t.y*e1.z-t.z*e1.y,
                t.z*e1.x-t.x*e1.z,t.x*e1.y-t.y*e1.x};
            const double v = (direction.x*q.x+direction.y*q.y+
                direction.z*q.z)*inverse;
            if (v < 0.0 || u+v > 1.0) continue;
            const double distance = (e2.x*q.x+e2.y*q.y+e2.z*q.z)*inverse;
            if (distance > 1.0e-9) ++hits;
        }
        return hits % 2 == 1;
    };
    const auto append = [&](std::vector<zima::kernel::Vec3> points,
                            std::string role) {
        zima::kernel::ViewerEdge wire;
        // Empty owner_id intentionally makes this viewer wire
        // non-referenceable.
        wire.reference.semantic_key = "hole:cosmetic-thread:" +
            container.id + ":" + std::move(role);
        const double probe = std::max(1.0e-5, radius*1.0e-5);
        const double support_radius = external_surface
            ? std::max(1.0e-9, radius-probe) : radius+probe;
        std::vector<bool> supported;
        supported.reserve(points.size());
        for (auto& point : points) {
            auto support = point;
            const double radial = referenced_work_plane
                ? std::hypot(support.x, support.z)
                : std::hypot(support.x, support.y);
            if (radial > 1.0e-12) {
                support.x *= support_radius/radial;
                if (referenced_work_plane) {
                    support.z *= support_radius/radial;
                } else {
                    support.y *= support_radius/radial;
                }
            }
            point = world(point);
            supported.push_back(point_has_material(world(support)));
        }
        if (supporting_body == nullptr) {
            wire.points = std::move(points);
            wires.push_back(std::move(wire));
            return;
        }
        std::size_t run_index{};
        for (std::size_t index = 0; index < points.size();) {
            while (index < points.size() && !supported[index]) ++index;
            const std::size_t begin = index;
            while (index < points.size() && supported[index]) ++index;
            if (index - begin < 2) continue;
            auto clipped = wire;
            clipped.reference.semantic_key +=
                ":run:" + std::to_string(run_index++);
            clipped.points.insert(clipped.points.end(),
                points.begin() + static_cast<std::ptrdiff_t>(begin),
                points.begin() + static_cast<std::ptrdiff_t>(index));
            wires.push_back(std::move(clipped));
        }
    };
    constexpr int circle_samples = 64;
    for (int end = 0; end < 2; ++end) {
        std::vector<zima::kernel::Vec3> circle;
        circle.reserve(circle_samples + 1);
        for (int sample = 0; sample <= circle_samples; ++sample) {
            const double angle = 2.0 * std::numbers::pi * sample /
                circle_samples;
            circle.push_back(axial_point(radius * std::cos(angle),
                radius * std::sin(angle), end == 0 ? 0.0 : length));
        }
        append(std::move(circle), end == 0 ? "start" : "end");
    }
    for (int side = 0; side < 2; ++side) {
        const double angle = std::numbers::pi * side;
        const double x = radius * std::cos(angle);
        const double y = radius * std::sin(angle);
        std::vector<zima::kernel::Vec3> boundary;
        boundary.reserve(65);
        for (int sample = 0; sample <= 64; ++sample) {
            boundary.push_back(axial_point(
                x, y, length * sample / 64.0));
        }
        append(std::move(boundary), "side:" + std::to_string(side));
    }
    return wires;
}

namespace {
bool opening_uses_front_work_plane(const Placement& placement) {
    // A whole Origin supplies the container frame. Its three positional
    // planes must not switch the Opening from local +Z to single-face -Y.
    return !placement_references_use_whole_origin(placement.references)&&
        std::ranges::any_of(placement.references,[](const auto& reference) {
            return !reference.orientation_only&&reference.supports_offset&&!reference.perpendicular_distance&&!reference.owner_id.empty();
        });
}
}

double PartDocument::thread_length(const HistoryContainer& container) {
    if (container.thread.length_end_condition != EndCondition::UpTo)
        return container.thread.length_forward;
    if (container.thread.length_end_targets.empty())
        return std::numeric_limits<double>::quiet_NaN();
    const bool referenced=opening_uses_front_work_plane(container.placement);
    auto axis=rotated_vector(referenced ? zima::kernel::Vec3{0,-1,0}
        : zima::kernel::Vec3{0,0,1},{container.placement.rotation_x,
            container.placement.rotation_y,container.placement.rotation_z});
    if (container.thread.direction == ExtrusionDirection::Reverse)
        axis={-axis.x,-axis.y,-axis.z};
    return opening_target_depth(container.thread.length_end_targets.front(),
        {container.placement.x,container.placement.y,container.placement.z},axis);
}

std::vector<zima::kernel::ViewerEdge> PartDocument::thread_edges(
        const HistoryContainer& container,
        const zima::kernel::ViewerMesh* supporting_body,
        std::optional<zima::kernel::ViewerAxis>* preview_axis) const {
    if (preview_axis) preview_axis->reset();
    if (container.feature_kind != FeatureKind::Thread) return {};
    const auto& parameters = container.thread;
    const bool referenced = opening_uses_front_work_plane(container.placement);
    const zima::kernel::Vec3 rotation{container.placement.rotation_x,
        container.placement.rotation_y, container.placement.rotation_z};
    auto axis = rotated_vector(referenced ? zima::kernel::Vec3{0.0, -1.0, 0.0}
        : zima::kernel::Vec3{0.0, 0.0, 1.0}, rotation);
    if (parameters.direction == ExtrusionDirection::Reverse)
        axis = {-axis.x, -axis.y, -axis.z};
    const auto radial = rotated_vector({1.0, 0.0, 0.0}, rotation);
    const zima::kernel::Vec3 tangent{axis.y*radial.z-axis.z*radial.y,
        axis.z*radial.x-axis.x*radial.z, axis.x*radial.y-axis.y*radial.x};
    const zima::kernel::Vec3 origin{container.placement.x,
        container.placement.y, container.placement.z};
    const auto projection = [&](const zima::kernel::Vec3& p) {
        return (p.x-origin.x)*axis.x+(p.y-origin.y)*axis.y+(p.z-origin.z)*axis.z;
    };
    double depth = parameters.bore_length;
    if (parameters.end_condition_forward == EndCondition::ThroughAll && supporting_body) {
        depth = 0.0;
        for (const auto& p : supporting_body->vertices) depth = std::max(depth, projection(p));
    } else if (parameters.end_condition_forward == EndCondition::UpTo &&
        !parameters.end_targets_forward.empty()) {
        depth = opening_target_depth(parameters.end_targets_forward.front(),origin,axis);
    }
    if (!std::isfinite(depth) || depth <= 0.0) return {};
    if (preview_axis) {
        // Ordinary viewer axes are drawn symmetrically about their point.
        // Center this transient axis at half the bore depth, so its ends are
        // exactly the opening's local origin and the end of its cylinder.
        *preview_axis = zima::kernel::ViewerAxis{
            {origin.x+axis.x*depth*0.5, origin.y+axis.y*depth*0.5,
             origin.z+axis.z*depth*0.5}, axis, depth,
            {container.feature_id, "preview:opening-axis", {}}};
    }
    const double radius = (parameters.enabled ? parameters.profile_diameter
        : parameters.nominal_diameter) * 0.5;
    const double chamfer = parameters.chamfer_enabled ? parameters.chamfer_depth : 0.0;
    const double slope = std::tan(parameters.chamfer_angle_degrees*std::numbers::pi/360.0);
    const auto point = [&](double r, double angle, double z) {
        return zima::kernel::Vec3{origin.x+axis.x*z+r*(radial.x*std::cos(angle)+tangent.x*std::sin(angle)),
            origin.y+axis.y*z+r*(radial.y*std::cos(angle)+tangent.y*std::sin(angle)),
            origin.z+axis.z*z+r*(radial.z*std::cos(angle)+tangent.z*std::sin(angle))};
    };
    std::vector<zima::kernel::ViewerEdge> edges;
    const auto append = [&](std::vector<zima::kernel::Vec3> points, const std::string& role) {
        zima::kernel::ViewerEdge edge;
        edge.points = std::move(points);
        edge.reference.semantic_key = "thread:wire:"+container.id+":"+role;
        edge.display_owner_id = container.id;
        edges.push_back(std::move(edge));
    };
    const auto ring = [&](double r, double z, const std::string& role) {
        std::vector<zima::kernel::Vec3> points;
        for (int i=0; i<=64; ++i) points.push_back(point(r,2.0*std::numbers::pi*i/64.0,z));
        append(std::move(points), role);
    };
    const auto sides = [&](double r1, double z1, double r2, double z2, const std::string& role) {
        // Match a revolved surface's single longitudinal seam. The rings
        // describe its circumference; do not add a second silhouette line.
        append({point(r1,0.0,z1),point(r2,0.0,z2)}, role);
    };
    ring(radius, chamfer, "bore:start");
    ring(radius, depth, "bore:end");
    sides(radius,chamfer,radius,depth,"bore:side");
    if (chamfer>0.0) {
        ring(radius+chamfer*slope,0.0,"chamfer:mouth");
        sides(radius+chamfer*slope,0.0,radius,chamfer,"chamfer:side");
    }
    if (container.hole.drill_point_enabled && parameters.end_condition_forward == EndCondition::Length) {
        const double tip=radius/std::tan(container.hole.drill_point_angle_degrees*std::numbers::pi/360.0);
        sides(radius,depth,0.0,depth+tip,"tip:side");
    }
    if (parameters.enabled) {
        const double nominal=parameters.nominal_diameter*0.5;
        const double start=chamfer>0.0 ? std::max(0.0,chamfer-(nominal-radius)/slope) : 0.0;
        const double end=thread_length(container);
        if (start < end) {
            ring(nominal,start,"nominal:start");
            if (parameters.length_end_condition == EndCondition::UpTo &&
                !parameters.length_end_targets.empty()) {
                const auto& target=parameters.length_end_targets.front();
                std::vector<zima::kernel::Vec3> boundary;
                for (int i=0;i<=64;++i) {
                    const auto radial_point=point(nominal,2.0*std::numbers::pi*i/64.0,0.0);
                    const double length=opening_target_depth(target,radial_point,axis);
                    boundary.push_back({radial_point.x+axis.x*length,
                        radial_point.y+axis.y*length,radial_point.z+axis.z*length});
                }
                const auto seam_end=boundary.front();
                append(std::move(boundary),"nominal:end");
                append({point(nominal,0.0,start),seam_end},"nominal:side");
            } else {
                ring(nominal,end,"nominal:end");
                sides(nominal,start,nominal,end,"nominal:side");
            }
        }
        const double runout=parameters.length_end_condition == EndCondition::UpTo
            ? 0.0 : parameters.runout_pitch_factor*parameters.pitch;
        if (runout>0.0) sides(nominal,end,radius,end+runout,"runout:side");
    }
    return edges;
}

#include "projection_preview.inc"
#include "wrapping_preview.inc"

namespace {
std::optional<kernel::ViewerAxis> feature_axis_in_profile(const HistoryContainer& feature,
        const sketcher::Sketch& sketch,const FeatureSideParameters& side) {
    if(!side.rotation_axis)return {};
    kernel::ViewerAxis axis{side.rotation_axis->point,side.rotation_axis->direction};
    if(sketch.owner_container_id==feature.id) {
        const auto& placement=feature.placement;
        const auto rotation=placement_rotation_matrix_from_euler_degrees({placement.rotation_x,placement.rotation_y,placement.rotation_z});
        axis.point=placement_transform_point(rotation,{placement.x,placement.y,placement.z},axis.point);
        axis.direction=placement_transform_direction(rotation,axis.direction);
    }
    return axis;
}
}

std::vector<zima::kernel::ViewerEdge> PartDocument::feature_preview_edges(
        const HistoryContainer& container,const zima::kernel::ViewerMesh& input,
        const PartDocument* reference_document) const {
    if(container.feature_kind==FeatureKind::Feature&&container.feature.type==FeatureType::Projection)
        return projection_preview_mesh(container,input,reference_document).edges;
    if(container.feature_kind==FeatureKind::Feature&&container.feature.type==FeatureType::Wrapping)
        return wrapping_preview_mesh(container,input,reference_document).edges;
    if(container.feature_kind!=FeatureKind::Feature || container.feature.type!=FeatureType::Modeling)return {};
    const auto& definition=container.feature;
    validate_feature_parameters(definition);
    if(feature_up_to_requires_exact_preview(definition))return {};
    std::array<double,2> rotation_angles{};
    std::array<std::optional<kernel::ViewerAxis>,2> resolved_rotation_axes;
    const auto sketch=std::ranges::find(sketches,definition.sketch_id,&zima::sketcher::Sketch::id);
    if(sketch==sketches.end())return {};
    std::vector<zima::kernel::ViewerEdge> wire;
    for(std::size_t side=0;side<(definition.symmetric?1u:2u);++side) {
        const auto& settings=definition.effective_side(side);
        if(settings.operation==FeatureSideOperation::None)continue;
        auto operand=container;
        std::vector<zima::kernel::ViewerEdge> edges;
        if(settings.operation==FeatureSideOperation::Twist) {
            operand.feature_kind=FeatureKind::Extrusion;
            operand.extrusion.sketch_id=definition.sketch_id;
            operand.extrusion.length_forward=settings.length;operand.extrusion.height=settings.length;
            operand.extrusion.direction=definition.side_direction_reversed(side)?ExtrusionDirection::Reverse:ExtrusionDirection::Forward;
            auto profile=body_profile_request(*sketch,settings.length,operand.extrusion.direction,
                ProfileResultType::Solid,definition.thin_thickness,definition.thin_mode);
            profile.centerlines={false,true,sketch->world_point(0,0),sketch->normal(),container.container_origin.id,sketch->id};
            if(sketch->owner_container_id!=container.id)apply_container_placement(profile,container.placement);
            const auto center=zima::kernel::profile_centerlines::centroid(profile);
            const auto normal=zima::kernel::dimension_unit(profile.direction);
            edges=extrusion_preview_edges(operand,input,0,reference_document);
            const auto twist_point=[&](zima::kernel::Vec3 point) {
                using namespace zima::kernel;
                const auto delta=dimension_sub(point,center);const double along=dimension_dot(delta,normal);
                const double fraction=std::clamp(along/settings.length,0.,1.);
                const double angle=(settings.twist_reverse?-1.:1.)*settings.angle_degrees*std::numbers::pi/180.*
                    (settings.twist_smooth?sheet_material::twist_progress(fraction):fraction);
                const auto radial=dimension_sub(delta,dimension_scale(normal,along));
                return dimension_add(center,dimension_add(dimension_scale(normal,along),
                    dimension_add(dimension_scale(radial,std::cos(angle)),dimension_scale(dimension_cross(normal,radial),std::sin(angle)))));
            };
            for(auto& edge:edges) {
                std::vector<zima::kernel::Vec3> points;
                for(std::size_t i=0;i<edge.points.size();++i) {
                    if(i&&std::abs(zima::kernel::dimension_dot(zima::kernel::dimension_sub(edge.points[i],edge.points[i-1]),normal))>1e-9) {
                        const auto a=edge.points[i-1],delta=zima::kernel::dimension_sub(edge.points[i],a);
                        const int count=std::clamp(static_cast<int>(std::ceil(settings.angle_degrees/5.)),1,720);
                        for(int j=1;j<count;++j)points.push_back(twist_point(zima::kernel::dimension_add(a,zima::kernel::dimension_scale(delta,double(j)/count))));
                    }
                    points.push_back(twist_point(edge.points[i]));
                }
                edge.points=std::move(points);
            }
        } else if(settings.operation==FeatureSideOperation::Extrusion) {
            operand.feature_kind=FeatureKind::Extrusion;
            auto& p=operand.extrusion;p.sketch_id=definition.sketch_id;
            p.length_forward=settings.length;p.height=settings.length;
            p.direction=definition.side_direction_reversed(side)?ExtrusionDirection::Reverse:ExtrusionDirection::Forward;
            p.result_type=definition.result_type;p.thin_mode=definition.thin_mode;p.thin_thickness=definition.thin_thickness;
            p.extent_mode=definition.symmetric?ProfileExtentMode::Symmetric:ProfileExtentMode::OneSide;
            p.end_condition_forward=settings.extrusion_extent;
            p.end_targets_forward=settings.targets;
            edges=extrusion_preview_edges(operand,input,settings.draft_angle_degrees,reference_document,settings.up_to.length_correction,
                definition.result_type==ProfileResultType::Solid&&settings.extrusion_extent==EndCondition::UpTo&&settings.up_to.from_target_surface);
        } else {
            operand.feature_kind=FeatureKind::Revolution;
            auto& p=operand.revolution;p.sketch_id=definition.sketch_id;p.axis_segment_id=definition.axis_segment_id;
            p.angle_degrees=settings.rotation_extent==FeatureRotationExtent::Full?360:settings.angle_degrees;
            p.direction=definition.side_direction_reversed(side)?ExtrusionDirection::Reverse:ExtrusionDirection::Forward;
            p.result_type=definition.result_type;p.thin_mode=definition.thin_mode;p.thin_thickness=definition.thin_thickness;
            const auto referenced_axis=feature_axis_in_profile(container,*sketch,settings);
            auto request=revolution_request(sketch->evaluated_profile_sketch(),p.axis_segment_id,1.,p.result_type,p.thin_thickness,p.thin_mode,
                referenced_axis?&*referenced_axis:nullptr);
            const bool reverse=zima::kernel::feature_rotation_reversed(request)!=definition.side_direction_reversed(side);
            p.direction=reverse?ExtrusionDirection::Reverse:ExtrusionDirection::Forward;
            std::optional<ExtrusionParameters::EndTarget> angular_target;
            if(settings.rotation_extent==FeatureRotationExtent::UpTo) {
                if(settings.targets.size()!=1)throw std::runtime_error("Select exactly one extrusion end reference.");
                if(sketch->owner_container_id!=container.id)apply_container_placement(request,container.placement);
                if(reverse)request.axis_direction={-request.axis_direction.x,-request.axis_direction.y,-request.axis_direction.z};
                const auto target=resolved_extrusion_end_target(reference_document?*reference_document:*this,container,settings.targets.front(),!settings.targets.front().reference.instance_path.empty());
                if(feature_rotation_has_uniform_end(request.axis_point,request.axis_direction,target))
                    p.angle_degrees=feature_rotation_limit_angle(request.axis_point,request.axis_direction,request.profile_normal,target);
                else {angular_target=target;p.angle_degrees=360.;}
            }
            rotation_angles[side]=angular_target?0.:p.angle_degrees;
            resolved_rotation_axes[side]=kernel::ViewerAxis{request.axis_point,request.axis_direction};
            if(definition.symmetric)rotation_angles[1]=rotation_angles[side];
            if(feature_sides_share_rotation_axis(definition)||(resolved_rotation_axes[0]&&resolved_rotation_axes[1]&&
                same_rotation_axis(resolved_rotation_axes[0]->point,resolved_rotation_axes[0]->direction,
                    resolved_rotation_axes[1]->point,resolved_rotation_axes[1]->direction)))
                validate_feature_rotation_span(rotation_angles[0],rotation_angles[1]);
            edges=revolution_preview_edges(operand,angular_target?&*angular_target:nullptr,referenced_axis?&*referenced_axis:nullptr);
            if(definition.symmetric) {
                p.direction=reverse?ExtrusionDirection::Forward:ExtrusionDirection::Reverse;
                if(angular_target) {
                    using namespace zima::kernel;
                    const auto n=dimension_unit(request.profile_normal),o=request.axis_point;
                    const auto reflect=[&](Vec3 p){return dimension_sub(p,dimension_scale(n,2*dimension_dot(dimension_sub(p,o),n)));};
                    angular_target->fallback_origin=reflect(angular_target->fallback_origin);
                    angular_target->fallback_normal=dimension_sub(angular_target->fallback_normal,
                        dimension_scale(n,2*dimension_dot(angular_target->fallback_normal,n)));
                    for(auto& point:angular_target->fallback_triangles)point=reflect(point);
                }
                auto reverse=revolution_preview_edges(operand,angular_target?&*angular_target:nullptr,referenced_axis?&*referenced_axis:nullptr);
                edges.insert(edges.end(),reverse.begin(),reverse.end());
            }
        }
        wire.insert(wire.end(),edges.begin(),edges.end());
    }
    return wire;
}

std::vector<zima::kernel::ViewerEdge> PartDocument::revolution_preview_edges(
    const HistoryContainer& container,const ExtrusionParameters::EndTarget* target,
    const zima::kernel::ViewerAxis* referenced_axis) const {
    if (container.feature_kind != FeatureKind::Revolution) return {};
    const auto sketch = std::find_if(sketches.begin(), sketches.end(),
        [&](const auto& value) { return value.id == container.revolution.sketch_id; });
    if (sketch == sketches.end()) return {};
    const auto& parameters = container.revolution;
    validate_sheet_revolution(container,*sketch);
    const double reverse = parameters.extent_mode == ProfileExtentMode::OneSide
        ? 0.0 : parameters.extent_mode == ProfileExtentMode::Symmetric
            ? parameters.angle_degrees : parameters.angle_reverse;
    const auto evaluated_profile = sketch->evaluated_profile_sketch();
    auto request = revolution_request(
        evaluated_profile, parameters.axis_segment_id,
        parameters.angle_degrees + reverse, parameters.result_type,
        parameters.thin_thickness, parameters.thin_mode,referenced_axis);
    if (parameters.direction == ExtrusionDirection::Reverse) {
        request.axis_direction.x = -request.axis_direction.x;
        request.axis_direction.y = -request.axis_direction.y;
        request.axis_direction.z = -request.axis_direction.z;
    }
    std::optional<zima::kernel::ExtrusionLimit> limit;
    if(target) {
        limit=zima::kernel::ExtrusionLimit{target->kind==EndTargetKind::Plane,target->reference,false,
            target->fallback_origin,target->fallback_normal,target->fallback_triangles};
        if(sketch->owner_container_id!=container.id) {
            const auto rotation=placement_rotation_matrix_from_euler_degrees({container.placement.rotation_x,container.placement.rotation_y,container.placement.rotation_z});
            const zima::kernel::Vec3 origin{container.placement.x,container.placement.y,container.placement.z};
            limit->origin=placement_inverse_transform_point(rotation,origin,limit->origin);
            limit->normal=placement_inverse_transform_direction(rotation,limit->normal);
            for(auto& point:limit->triangles)point=placement_inverse_transform_point(rotation,origin,point);
        }
    }
    const double length = std::sqrt(
        request.axis_direction.x * request.axis_direction.x +
        request.axis_direction.y * request.axis_direction.y +
        request.axis_direction.z * request.axis_direction.z);
    const zima::kernel::Vec3 axis{request.axis_direction.x / length,
                                  request.axis_direction.y / length,
                                  request.axis_direction.z / length};
    const auto rotate = [&](const zima::kernel::Vec3& point, double degrees) {
        const double angle = degrees * std::numbers::pi / 180.0;
        const zima::kernel::Vec3 relative{point.x - request.axis_point.x,
                                          point.y - request.axis_point.y,
                                          point.z - request.axis_point.z};
        const double dot = relative.x * axis.x + relative.y * axis.y +
                           relative.z * axis.z;
        const zima::kernel::Vec3 cross{
            axis.y * relative.z - axis.z * relative.y,
            axis.z * relative.x - axis.x * relative.z,
            axis.x * relative.y - axis.y * relative.x};
        const double cosine = std::cos(angle);
        const double sine = std::sin(angle);
        return zima::kernel::Vec3{
            request.axis_point.x + relative.x * cosine + cross.x * sine +
                axis.x * dot * (1.0 - cosine),
            request.axis_point.y + relative.y * cosine + cross.y * sine +
                axis.y * dot * (1.0 - cosine),
            request.axis_point.z + relative.z * cosine + cross.z * sine +
                axis.z * dot * (1.0 - cosine)};
    };
    const double start_angle = -reverse;
    const double end_angle = parameters.angle_degrees;
    const auto angular_end=[&](zima::kernel::Vec3 point) {
        return limit?zima::kernel::rotation_target_preview_angle(point,request.axis_point,request.axis_direction,*limit):end_angle;
    };
    std::vector<zima::kernel::ViewerEdge> result;
    std::vector<std::vector<std::size_t>> junction_indices;
    const auto profile_edges = parameters.result_type == ProfileResultType::Thin
        ? thin_profile_preview_edges(evaluated_profile,
              parameters.thin_thickness,
              parameters.thin_mode, true, profile_wall_start(evaluated_profile,request), &junction_indices)
        : profile_preview_source_edges(evaluated_profile);
    std::set<std::array<double,3>> swept_points;
    std::size_t source_index{};
    for (const auto& source : profile_edges) {
        const auto index_in_profile=source_index++;
        if (source.points.size() < 2) continue;
        zima::kernel::ViewerEdge start;
        zima::kernel::ViewerEdge end;
        const auto profile_role = source.reference.semantic_key.starts_with("thin:")
            ? ":" + source.reference.semantic_key : std::string{};
        start.reference = {container.id, "preview:start" + profile_role, {}};
        end.reference = {container.id, "preview:end" + profile_role, {}};
        for (const auto& point : source.points) {
            start.points.push_back(rotate(point, start_angle));
            end.points.push_back(rotate(point, angular_end(point)));
        }
        result.push_back(std::move(start));
        result.push_back(std::move(end));
        const auto endpoints=parameters.result_type==ProfileResultType::Thin?junction_indices[index_in_profile]:
            std::vector<std::size_t>{0,source.points.size()-1};
        for (const auto index:endpoints) {
            const auto endpoint=source.points[index];
            if(parameters.result_type==ProfileResultType::Thin&&
                    !swept_points.insert({endpoint.x,endpoint.y,endpoint.z}).second)continue;
            const auto sweep_end=angular_end(endpoint);
            zima::kernel::ViewerEdge sweep;
            sweep.reference = {container.id, "preview:sweep", {}};
            constexpr int samples = 32;
            for (int sample = 0; sample <= samples; ++sample) {
                const double fraction = static_cast<double>(sample) / samples;
                sweep.points.push_back(rotate(endpoint,
                    start_angle + (sweep_end - start_angle) * fraction));
            }
            result.push_back(std::move(sweep));
        }
    }
    return result;
}

HistoryContainer PartDocument::create_extrusion_container(std::string sketch_id) {
    if (sketch_id.empty()) throw std::invalid_argument("Extrusion Sketch ID is required");
    HistoryContainer container;
    container.id = make_id();
    container.feature_id = make_id();
    container.feature_parent_id = container.id;
    container.container_origin = create_container_origin(container.id);
    container.name = "Tažení";
    container.feature_kind = FeatureKind::Extrusion;
    container.extrusion.sketch_id = std::move(sketch_id);
    return container;
}

HistoryContainer PartDocument::create_sketch_container() {
    HistoryContainer container;
    container.id = make_id();
    container.feature_id = make_id();
    container.feature_parent_id = container.id;
    container.container_origin = create_container_origin(container.id);
    container.name = "Skica";
    container.feature_kind = FeatureKind::Sketch;
    return container;
}

HistoryContainer PartDocument::create_solid_state_container(bool restore) {
    auto container=create_sketch_container();
    container.feature_kind=restore?FeatureKind::RestoreShape:FeatureKind::Straighten;
    container.name=restore?"Restore shape":"Straighten";
    return container;
}

HistoryContainer PartDocument::create_feature_container(std::string sketch_id) {
    auto container=create_extrusion_container(sketch_id);
    container.feature_kind=FeatureKind::Feature;
    container.name="Tažení";
    container.feature.automatic_name=container.name;
    container.feature.sketch_id=std::move(sketch_id);
    container.extrusion={};
    return container;
}

HistoryContainer PartDocument::create_revolution_container(std::string sketch_id) {
    if (sketch_id.empty()) throw std::invalid_argument("Revolution Sketch ID is required");
    HistoryContainer container;
    container.id = make_id();
    container.feature_id = make_id();
    container.feature_parent_id = container.id;
    container.container_origin = create_container_origin(container.id);
    container.name = "Rotace";
    container.feature_kind = FeatureKind::Revolution;
    container.revolution.sketch_id = std::move(sketch_id);
    return container;
}

HistoryContainer PartDocument::create_fillet_container(
    std::vector<zima::kernel::EdgeReference> edges) {
    if (edges.empty() || std::any_of(edges.begin(), edges.end(), [](const auto& edge) {
            return !edge.valid() || !edge.instance_path.empty();
        })) {
        throw std::invalid_argument("Fillet requires a local original edge reference");
    }
    HistoryContainer container;
    container.id = make_id();
    container.feature_id = make_id();
    container.feature_parent_id = container.id;
    container.container_origin = create_container_origin(container.id);
    container.name = "Zaoblení";
    container.feature_kind = FeatureKind::Fillet;
    container.edge_treatment.routes.push_back(std::move(edges));
    container.edge_treatment.route_end_faces.emplace_back();
    return container;
}

HistoryContainer PartDocument::create_chamfer_container(
    std::vector<zima::kernel::EdgeReference> edges) {
    if (edges.empty() || std::any_of(edges.begin(), edges.end(), [](const auto& edge) {
            return !edge.valid() || !edge.instance_path.empty();
        })) {
        throw std::invalid_argument("Chamfer requires a local original edge reference");
    }
    HistoryContainer container;
    container.id = make_id();
    container.feature_id = make_id();
    container.feature_parent_id = container.id;
    container.container_origin = create_container_origin(container.id);
    container.name = "Sražení";
    container.feature_kind = FeatureKind::Chamfer;
    container.edge_treatment.routes.push_back(std::move(edges));
    container.edge_treatment.route_end_faces.emplace_back();
    return container;
}

HistoryContainer PartDocument::create_shell_container(
    std::vector<zima::kernel::FaceReference> removed_faces) {
    if (std::any_of(removed_faces.begin(), removed_faces.end(),
            [](const auto& face) {
                return !face.valid() || !face.instance_path.empty();
            })) {
        throw std::invalid_argument(
            "Shell requires local original face references");
    }
    HistoryContainer container;
    container.id = make_id();
    container.feature_id = make_id();
    container.feature_parent_id = container.id;
    container.container_origin = create_container_origin(container.id);
    container.name = "Shell";
    container.feature_kind = FeatureKind::Shell;
    container.shell.selected_faces = std::move(removed_faces);
    return container;
}

namespace {
struct PlanarSweepPath {
    using V=zima::kernel::Vec3;
    zima::sketcher::Sketch sketch;
    std::vector<helical_geometry::Curve> curves;
    V at(std::size_t i,double u) const {const auto p=curves[i].at(u);return sketch.world_point(p[0],p[1]);}
    V derivative(std::size_t i,double u) const {
        using namespace helical_geometry;
        const double h=1e-5;
        if(u<2*h)return mul(add(add(mul(at(i,u),-25),mul(at(i,u+h),48)),add(add(mul(at(i,u+2*h),-36),mul(at(i,u+3*h),16)),mul(at(i,u+4*h),-3))),1/(12*h));
        if(u>1-2*h)return mul(add(add(mul(at(i,u),25),mul(at(i,u-h),-48)),add(add(mul(at(i,u-2*h),36),mul(at(i,u-3*h),-16)),mul(at(i,u-4*h),3))),1/(12*h));
        return mul(add(sub(at(i,u-2*h),at(i,u+2*h)),mul(sub(at(i,u+h),at(i,u-h)),8)),1/(12*h));
    }
};
PlanarSweepPath planar_sweep_path(const HistoryContainer& c) {
    using namespace helical_geometry;
    PlanarSweepPath path;path.sketch=zima::sketcher::Sketch::from_serialized(c.sweep2d.path_sketch);
    std::vector<std::string> starts;
    for(const auto& profile:c.sweep2d.profiles)
        if(profile.incoming==c.sweep2d.path_reversed)starts.push_back(profile.point_id);
    path.curves=guide_curves(path.sketch,P{0,0},false,true,&starts);
    if(c.sweep2d.path_reversed) {
        std::ranges::reverse(path.curves);
        for(auto& curve:path.curves) {
            std::swap(curve.start,curve.end);std::swap(curve.start_point_id,curve.end_point_id);
            curve.at=[at=curve.at](double u){return at(1-u);};
        }
    }
    for(std::size_t i=0;i<path.curves.size();++i)
        for(unsigned j=0;j<=128;++j)static_cast<void>(unit(path.derivative(i,double(j)/128)));
    return path;
}
}
void PartDocument::resolve_copy_reference(DerivedCopyParameters& mirror,const std::string& id,
    const Placement& placement,const kernel::ViewerReferenceGeometry& geometry) {
    if(mirror.pattern&&mirror.pattern->path){resolve_pattern_path(mirror,id,placement,geometry);return;}
    const bool needs_reference=!mirror.pattern||mirror.pattern->circular;
    if(needs_reference&&mirror.reference.owner_id.empty()) {
        mirror.reference_valid=false;
        throw std::invalid_argument(mirror.pattern?
            "Vyberte osu Pole.":"Vyberte rovinu zrcadlení.");
    }
    if(mirror.reference.owner_id==id+":origin"&&
            !is_derived_copy_origin_reference(mirror.reference,id,
                mirror.pattern.has_value())) {
        mirror.reference_valid=false;
        throw std::invalid_argument(mirror.pattern?
            "Vyberte osu X, Y nebo Z vlastního počátku Pole.":
            "Vyberte rovinu XY, YZ nebo XZ vlastního počátku Zrcadla.");
    }
    // Own-Origin references resolve from the pending placement, not from an
    // older displayed Origin. External references can read the exact input
    // packet directly; neither case needs a copy of the complete Assembly.
    kernel::ViewerReferenceGeometry own_origin;
    if(mirror.reference.owner_id==id+":origin") {
        PartDocument carrier;carrier.document_id=id;
        own_origin=transform_reference_geometry(carrier.origin_viewer_mesh().original_references,
            {placement.x,placement.y,placement.z},{placement.rotation_x,placement.rotation_y,placement.rotation_z},false);
    }
    const auto& references=mirror.reference.owner_id==id+":origin"?own_origin:geometry;
    const bool has_reference_geometry=!references.vertices.empty()||
        !references.triangles.empty()||!references.triangle_references.empty()||
        !references.edges.empty()||!references.points.empty()||
        !references.axes.empty();
    if(mirror.pattern) {
        auto& pattern=*mirror.pattern;
        const std::array<kernel::Vec3,3> basis{{{1,0,0},{0,1,0},{0,0,1}}};
        for(auto& direction:pattern.linear) {
            if(direction.local_axis==-1)continue;
            if(direction.local_axis<0||direction.local_axis>2)throw std::invalid_argument("Vyberte osu X, Y nebo Z počátku Pole.");
            direction.direction=rotated_vector(basis[direction.local_axis],{placement.rotation_x,placement.rotation_y,placement.rotation_z});
        }
        if(pattern.circular) {
            if(has_reference_geometry) {
                const auto axis=placement_reference_axis(
                    mirror.reference,references);
                mirror.reference_valid=axis.has_value();
                if(!axis)throw std::invalid_argument(
                    "Vyberte platnou osu kruhového Pole.");
                pattern.origin=axis->point;pattern.axis=axis->direction;
            } else if(!mirror.reference_valid) {
                throw std::invalid_argument(
                    "Vyberte platnou osu kruhového Pole.");
            }
        } else mirror.reference_valid=true;
        static_cast<void>(kernel::validated_pattern(pattern));return;
    }
    if(!has_reference_geometry) {
        if(!mirror.reference_valid)
            throw std::invalid_argument("Vyberte rovinu zrcadlení.");
        mirror.resolved_plane=kernel::normalized_mirror_plane(
            mirror.resolved_plane);
        return;
    }
    const auto plane=placement_reference_plane(mirror.reference,references);
    mirror.reference_valid=plane.has_value()&&construction_reference_is_planar_face(mirror.reference,references);
    if(!mirror.reference_valid)
        throw std::invalid_argument("Vyberte rovinu zrcadlení.");
    const auto p=plane->point,n=plane->normal;
    mirror.resolved_plane=kernel::normalized_mirror_plane({{p.x+n.x*mirror.reference.offset,p.y+n.y*mirror.reference.offset,p.z+n.z*mirror.reference.offset},n});
}

HistoryContainer PartDocument::create_sweep2d_container() {
    auto c=create_sweep3d_container();c.sweep3d={};c.name="2D tažení";c.feature_kind=FeatureKind::Sweep2D;
    auto path=zima::sketcher::Sketch::create_default();path.owner_container_id=c.id;path.name="Dráha";
    c.sweep2d.path_sketch=path.serialized();return c;
}
void adopt_sweep_sketch_frame(HistoryContainer& c, zima::sketcher::Sketch& path) {
    auto& placement = c.placement;
    const auto first = std::ranges::find_if(placement.references, [](const auto& reference) {
        return !reference.orientation_only && !reference.owner_id.empty();
    });
    if (first != placement.references.end() && first->supports_offset && !first->perpendicular_distance &&
        (!placement_references_use_whole_origin(placement.references) ||
         path.plane == zima::sketcher::SketchPlane::XZ)) {
        path.plane = zima::sketcher::SketchPlane::XZ;
        const bool top = std::ranges::any_of(placement.references, [](const auto& reference) {
            return !reference.orientation_only && reference.orientation_drives_rotation && reference.orientation_role == "top";
        });
        const zima::kernel::Vec3 manual{placement.rotation_offset_x,
            top ? placement.rotation_offset_y : placement.absolute_rotation_y, placement.rotation_offset_z};
        // A referenced Sketch rotates about its local Y normal, whereas the
        // general container ROTATE uses Z. Bake only that local turn into the
        // new feature's correction; the original reference frame stays live.
        const auto converted = placement_apply_view_orientation_degrees({}, false,
            placement.orientation_quarter_turns, manual, 0, 1);
        placement.orientation_quarter_turns = 0;
        placement.rotation_offset_x = converted.x;
        placement.rotation_offset_y = converted.y;
        placement.rotation_offset_z = converted.z;
        if (!top) placement.absolute_rotation_y = converted.y;
    }
}
void PartDocument::set_sweep2d_owned_path(HistoryContainer& c, zima::sketcher::Sketch path) {
    adopt_sweep_sketch_frame(c, path);
    const auto plane = path.plane == zima::sketcher::SketchPlane::XY ? "origin:plane:xy"
        : path.plane == zima::sketcher::SketchPlane::XZ ? "origin:plane:xz" : "origin:plane:yz";
    c.sweep2d.path_plane = ConstructionReference{{}, c.container_origin.id, plane, path.plane_offset};
    path.owner_container_id = c.id;
    path.plane_offset = 0;
    path.plane_reference_owner_id = c.id + ":sweep2d:path";
    c.sweep2d.path_sketch = path.serialized();
}
namespace {
void reframe_sweep_base(HistoryContainer& c,std::string& data,const std::string& role){
    auto s=zima::sketcher::Sketch::from_serialized(data);
    s.plane_offset=0;s.refresh_default_frame();
    const zima::kernel::Vec3 rotation{c.placement.rotation_x,c.placement.rotation_y,c.placement.rotation_z};
    s.resolved_origin={c.placement.x,c.placement.y,c.placement.z};
    s.resolved_x_axis=rotated_vector(s.resolved_x_axis,rotation);
    s.resolved_y_axis=rotated_vector(s.resolved_y_axis,rotation);
    s.resolved_normal=rotated_vector(s.resolved_normal,rotation);
    s.plane_reference_owner_id=c.id+":"+role;data=s.serialized();
}
}
Curve3DRoute PartDocument::sweep2d_route(const HistoryContainer& c,double tolerance) {
    using namespace helical_geometry;
    if(!std::isfinite(tolerance)||tolerance<=0)throw std::invalid_argument("Invalid Sweep tolerance");
    const auto path=planar_sweep_path(c);
    Curve3DRoute route;
    for(std::size_t i=0;i<path.curves.size();++i) {
        const auto& curve=path.curves[i];
        std::vector<std::pair<double,std::string>> points{{0,curve.start_point_id},{1,curve.end_point_id}};
        // Interpolation points and explicit loose points on the path are real
        // Sketch identities. B-spline control handles are not profile stations.
        std::set<std::string> excluded;
        for(const auto& spline:path.sketch.bsplines)if(!spline.interpolating)
            excluded.insert(spline.control_point_ids.begin(),spline.control_point_ids.end());
        for(const auto& arc:path.sketch.arcs)excluded.insert(arc.center_point_id);
        for(const auto& arc:path.sketch.elliptical_arcs)excluded.insert(arc.center_point_id);
        for(const auto& point:path.sketch.points) {
            if(point.id==curve.start_point_id||point.id==curve.end_point_id||excluded.contains(point.id))continue;
            const P target{point.x,point.y};
            double best=0,dist=std::numeric_limits<double>::max();
            for(unsigned sample=0;sample<=256;++sample){const double u=double(sample)/256;
                const double d=distance(target,curve.at(u));if(d<dist){best=u;dist=d;}}
            double left=std::max(0.0,best-1.0/256),right=std::min(1.0,best+1.0/256);
            for(unsigned k=0;k<50;++k){const double x=left+(right-left)/3,y=right-(right-left)/3;
                if(distance(target,curve.at(x))<distance(target,curve.at(y)))right=y;else left=x;}
            const double u=(left+right)/2;
            if(u>1e-7&&u<1-1e-7&&distance(target,curve.at(u))<1e-7)points.push_back({u,point.id});
        }
        std::ranges::sort(points);
        for(std::size_t j=1;j<points.size();++j) {
            const auto [a,first_id]=points[j-1];const auto [b,last_id]=points[j];
            if(b-a<1e-7)throw std::runtime_error("Dva body stanice 2D tažení splývají");
            const auto start=path.at(i,a),end=path.at(i,b);
            kernel::Sweep3DRequest::PathSegment segment;
            segment.source_id=points.size()==2?curve.id:curve.id+":span:"+
                (c.sweep2d.path_reversed?last_id+":"+first_id:first_id+":"+last_id);
            segment.start=start;segment.end=end;
            if(std::ranges::any_of(path.sketch.arcs,[&](const auto& arc){return arc.id==curve.id;}))
                segment.arc_midpoint=path.at(i,(a+b)/2);
            else if(!std::ranges::any_of(path.sketch.segments,[&](const auto& line){return line.id==curve.id;})) {
                std::function<void(double,double,unsigned)> approximate;
                approximate=[&](double u,double v,unsigned depth) {
                    const auto p=path.at(i,u),q=path.at(i,v);
                    const auto c1=add(p,mul(path.derivative(i,u),(v-u)/3)),c2=sub(q,mul(path.derivative(i,v),(v-u)/3));
                    bool split=dot(unit(path.derivative(i,u)),unit(path.derivative(i,v)))<.95;
                    for(double t:{.125,.25,.5,.75,.875}) {
                        const auto actual=path.at(i,u+t*(v-u));
                        const auto fit=add(add(mul(p,std::pow(1-t,3)),mul(c1,3*t*(1-t)*(1-t))),add(mul(c2,3*t*t*(1-t)),mul(q,t*t*t)));
                        split|=norm(sub(actual,fit))>tolerance/2;
                    }
                    if(split){if(depth>=20)throw std::runtime_error("Nelze aproximovat dráhu 2D tažení");
                        const double mid=(u+v)/2;approximate(u,mid,depth+1);approximate(mid,v,depth+1);}
                    else segment.bezier_spans.push_back({p,c1,c2,q});
                };
                approximate(a,b,0);
            }
            const auto number=route.segments.size()+1;
            route.stations.push_back({first_id,std::to_string(number)+" — začátek",start,unit(path.derivative(i,a)),false,true});
            route.stations.push_back({last_id,std::to_string(number)+" — konec",end,unit(path.derivative(i,b)),true,true});
            route.segments.push_back(std::move(segment));
        }
    }
    return route;
}
void PartDocument::reframe_sweep2d_sketches(HistoryContainer& c,unsigned) {
    using namespace helical_geometry;
    if(!c.sweep2d.path_plane)reframe_sweep_base(c,c.sweep2d.path_sketch,"sweep2d:path");
    if(c.sweep2d.profiles.empty())return;
    const auto route=sweep2d_route(c);
    const auto path=zima::sketcher::Sketch::from_serialized(c.sweep2d.path_sketch);
    const auto binormal=unit(path.resolved_normal);
    for(auto& profile:c.sweep2d.profiles) {
        const auto station=std::ranges::find_if(route.stations,[&](const auto& s){return s.point_id==profile.point_id&&s.incoming==profile.incoming;});
        if(station==route.stations.end())throw std::runtime_error("Chybí bod dráhy pro profil 2D tažení");
        auto sketch=zima::sketcher::Sketch::from_serialized(profile.sketch_serialized);
        sketch.owner_container_id=c.id;sketch.plane_offset=0;
        sketch.plane_reference_owner_id=c.id+":sweep2d:profile:"+profile.id;
        const auto tangent=mul(station->tangent,c.sweep2d.path_reversed?-1.:1.);
        sketch.resolved_origin=station->origin;sketch.resolved_normal=unit(tangent);
        sketch.resolved_x_axis=unit(cross(binormal,tangent));sketch.resolved_y_axis=binormal;
        profile.sketch_serialized=sketch.serialized();
    }
}
void PartDocument::reverse_sweep2d_path(HistoryContainer& c) {
    auto next=c;next.sweep2d.path_reversed=!next.sweep2d.path_reversed;
    for(auto& profile:next.sweep2d.profiles)profile.incoming=!profile.incoming;
    reframe_sweep2d_sketches(next);
    static_cast<void>(sweep2d_route(next));
    c=std::move(next);
}
std::size_t PartDocument::ensure_sweep2d_profile(HistoryContainer& c,const std::string& point_id,bool incoming) {
    for(std::size_t i=0;i<c.sweep2d.profiles.size();++i)
        if(c.sweep2d.profiles[i].point_id==point_id&&c.sweep2d.profiles[i].incoming==incoming)return i;
    auto sketch=zima::sketcher::Sketch::create_default();sketch.owner_container_id=c.id;sketch.name="Průřez";
    c.sweep2d.profiles.push_back({make_id(),point_id,sketch.id,sketch.serialized(),incoming});
    try {reframe_sweep2d_sketches(c);}catch(...){c.sweep2d.profiles.pop_back();throw;}
    return c.sweep2d.profiles.size()-1;
}
bool PartDocument::sweep2d_accepts_path_plane(const ConstructionReference& ref,const zima::kernel::ViewerReferenceGeometry& geometry) {
    return construction_reference_is_planar_face(ref,geometry);
}
void PartDocument::resolve_sweep2d_planes(HistoryContainer& c,const zima::kernel::ViewerReferenceGeometry& geometry) {
    using namespace helical_geometry;
    if(c.sweep2d.path_plane) {
        const auto& reference=*c.sweep2d.path_plane;
        // Only the child path Sketch may choose its owning Origin's planes.
        // The container placement has already been resolved and is not edited here.
        zima::kernel::ViewerReferenceGeometry own_geometry;
        const auto* plane_geometry=&geometry;
        if(reference.owner_id==c.container_origin.id && reference.instance_path.empty() &&
            (reference.semantic_key=="origin:plane:xy"||reference.semantic_key=="origin:plane:yz"||reference.semantic_key=="origin:plane:xz")) {
            PartDocument carrier;ConstructionObject origin;
            origin.id=c.id;origin.entity_id=c.feature_id;origin.container_origin=c.container_origin;
            origin.kind=ConstructionKind::Point;origin.reference_valid=false;
            origin.origin={c.placement.x,c.placement.y,c.placement.z};
            origin.rotation={c.placement.rotation_x,c.placement.rotation_y,c.placement.rotation_z};
            carrier.constructions.push_back(origin);
            own_geometry=carrier.construction_viewer_mesh(c.id).original_references;
            plane_geometry=&own_geometry;
        } else if(reference.owner_id==c.id||reference.owner_id==c.feature_id||reference.owner_id==c.container_origin.id)
            throw std::runtime_error("Rovina dráhy musí být jednou ze tří rovin vlastního počátku nebo vnější referencí");
        const auto plane=placement_reference_plane(reference,*plane_geometry);
        if(!plane||!construction_reference_is_planar_face(reference,*plane_geometry))
            throw std::runtime_error("Reference roviny dráhy musí být rovina nebo rovinná plocha");
        auto sketch=zima::sketcher::Sketch::from_serialized(c.sweep2d.path_sketch);
        const V origin{c.placement.x,c.placement.y,c.placement.z};
        const auto normal=unit(plane->normal);
        sketch.resolved_origin=sub(origin,mul(normal,dot(sub(origin,plane->point),normal)-reference.offset));
        const V rotation{c.placement.rotation_x,c.placement.rotation_y,c.placement.rotation_z};
        auto x=rotated_vector(V{1,0,0},rotation);x=sub(x,mul(normal,dot(x,normal)));
        if(norm(x)<1e-8)x=plane->front;
        sketch.resolved_normal=normal;sketch.resolved_x_axis=unit(x);sketch.resolved_y_axis=unit(cross(normal,sketch.resolved_x_axis));
        sketch.plane_reference_owner_id=c.id+":sweep2d:path";sketch.plane_offset=0;
        c.sweep2d.path_sketch=sketch.serialized();
    }
    reframe_sweep2d_sketches(c);
}

namespace {
zima::kernel::ExtrusionRequest open_sweep_profile(const zima::sketcher::Sketch& source,std::string& end_id,
    const std::string& start_id = {}) {
    using namespace helical_geometry;
    using E=zima::kernel::ExtrusionRequest;
    const auto s=source.evaluated_profile_sketch();
    std::map<std::string,std::pair<std::string,std::string>> endpoints;
    for(const auto& l:s.segments)if(!l.construction)endpoints[l.id]={l.first_point_id,l.second_point_id};
    for(const auto& l:s.arcs)if(!l.construction)endpoints[l.id]={l.start_point_id,l.end_point_id};
    for(const auto& l:s.elliptical_arcs)if(!l.construction)endpoints[l.id]={l.start_point_id,l.end_point_id};
    for(const auto& l:s.bsplines)if(!l.construction&&!l.control_point_ids.empty())endpoints[l.id]={l.control_point_ids.front(),l.control_point_ids.back()};
    std::vector<std::string> ends;
    for(const auto& [id,pair]:endpoints)for(const auto& idp:{pair.first,pair.second}){
        unsigned count=0;const auto p=point(s,idp);
        for(const auto& [other,ep]:endpoints)for(const auto& v:{ep.first,ep.second})if(distance(p,point(s,v))<1e-7)++count;
        if(count==1)ends.push_back(idp);
    }
    if(ends.size()!=2)throw std::runtime_error("Profil vyžaduje jednu souvislou otevřenou nebo uzavřenou konturu");
    std::sort(ends.begin(),ends.end());
    if (!start_id.empty()) {
        if (start_id==ends.back()) std::swap(ends.front(),ends.back());
        else if (start_id!=ends.front())
            throw std::runtime_error("První párovací bod otevřeného profilu musí být jeho koncový bod.");
    }
    end_id=ends.back();
    const auto curves=guide_curves(s,ends.front(),false);
    E result;E::CurvedProfile profile;
    result.direction=s.resolved_normal;
    result.profile_region_id="thin:region:from:"+s.id;result.outer_boundary_id="thin:boundary:from:"+s.id;
    for(const auto& curve:curves){
        const auto world=[&](P p){return s.world_point(p[0],p[1]);};
        const auto& ep=endpoints.at(curve.id);const bool forward=distance(point(s,ep.first),curve.start)<1e-7;
        result.outer_edge_source_ids.push_back(curve.id);result.outer_vertex_source_ids.push_back(forward?ep.first:ep.second);
        if(std::ranges::any_of(s.segments,[&](const auto& l){return l.id==curve.id;}))profile.curves.push_back(E::LineCurve{world(curve.start),world(curve.end)});
        else if(std::ranges::any_of(s.arcs,[&](const auto& l){return l.id==curve.id;}))profile.curves.push_back(E::ArcCurve{world(curve.start),world(curve.at(.5)),world(curve.end)});
        else if(auto it=std::ranges::find_if(s.bsplines,[&](const auto& l){return l.id==curve.id;});it!=s.bsplines.end()){
            E::BSplineCurve spline;spline.start=world(curve.start);spline.end=world(curve.end);spline.degree=it->degree;spline.interpolating=it->interpolating;spline.knots=it->knots;spline.weights=it->weights;
            if(it->handles.empty()) {
                for(const auto& id:it->control_point_ids)spline.control_points.push_back(world(point(s,id)));
            } else {
                const auto exact=sketcher::sketch_curve_geometry(s,it->id);
                spline.interpolating=false;
                spline.degree=exact.degree;spline.knots=exact.knots;spline.weights=exact.weights;
                for(auto p:exact.poles)spline.control_points.push_back(s.world_point(p.x,p.y));
            }
            if(!forward){std::reverse(spline.control_points.begin(),spline.control_points.end());zima::kernel::reverse_bspline_parameters(spline.knots,spline.weights);}profile.curves.push_back(std::move(spline));
        }else{
            const auto ellipse=std::ranges::find_if(s.elliptical_arcs,[&](const auto& l){return l.id==curve.id;});if(ellipse==s.elliptical_arcs.end())throw std::runtime_error("Neznámá křivka profilu");
            E::EllipticalArcCurve arc;arc.start=world(curve.start);arc.end=world(curve.end);arc.center=world(point(s,ellipse->center_point_id));arc.major_axis_direction=add(mul(s.resolved_x_axis,std::cos(ellipse->rotation)),mul(s.resolved_y_axis,std::sin(ellipse->rotation)));arc.major_radius=ellipse->major_radius;arc.minor_radius=ellipse->minor_radius;arc.start_parameter=ellipse->start_parameter;arc.end_parameter=ellipse->end_parameter;arc.reversed=ellipse->reversed;profile.curves.push_back(arc);
        }
    }
    result.outer_profile=std::move(profile);return result;
}

zima::kernel::ExtrusionRequest body_profile_request(
    const zima::sketcher::Sketch& sketch, double height, ExtrusionDirection direction,
    ProfileResultType result_type, double thickness, ThinMode mode) {
    if (result_type == ProfileResultType::Solid) return extrusion_request(sketch,height,direction);
    if (result_type == ProfileResultType::Thin) require_positive(thickness,"profile thickness");
    if (std::ranges::any_of(sketch.offsets,[](const auto& value){return value.broken;}) ||
        std::ranges::any_of(sketch.curve_trims,[](const auto& value){return value.broken;}))
        throw std::runtime_error("Sketch contains an unresolved offset or trim intersection");
    zima::kernel::ExtrusionRequest request;
    std::string end;
    try {request=extrusion_request(sketch,height,direction);}
    catch (const std::exception&) {
        request=open_sweep_profile(sketch,end);
        const double sign=direction==ExtrusionDirection::Reverse?-1.0:1.0;
        const auto normal=sketch.normal();
        request.direction={normal.x*height*sign,normal.y*height*sign,normal.z*height*sign};
        request.first_cap_is_start=sign>0;
    }
    const double first=mode==ThinMode::OneSide?0.0:mode==ThinMode::OtherSide?-thickness:-thickness/2;
    if (result_type == ProfileResultType::Surface) {
        request.surface_result=true;
        request.open_profile_end_id=std::move(end);
    } else request.wall=zima::kernel::ProfileWall{first,first+thickness,std::move(end)};
    return request;
}
}

std::vector<ConstructionReference> flat_sheet_references(const kernel::ViewerEdge& edge,
        const kernel::VertexReference& start) {
    const bool skin=std::ranges::any_of(edge.edge_treatment_side_references,[](const auto& face) {
        return face.sheet_role==kernel::SheetFaceRole::SideA||
            face.sheet_role==kernel::SheetFaceRole::SideB;
    });
    const bool cap=std::ranges::any_of(edge.edge_treatment_side_references,[](const auto& face) {
        std::string_view key=face.semantic_key;
        const auto parent="sheet-state:from:"+face.sheet_owner+":";
        if(!face.sheet_owner.empty())if(const auto at=key.rfind(parent);at!=std::string_view::npos)key.remove_prefix(at+parent.size());
        // Bend ends are explicit caps. A closed Flat profile has no sweep cap
        // at its perimeter; OCCT generates one thickness wall per profile edge.
        const auto has_cap_ancestry=[&] {
            auto semantic=std::string(key);
            for(unsigned depth=0;depth<64;++depth) {
                const std::string_view current=semantic;
                if(current.starts_with("sweep:cap:end:from:")||
                        current.starts_with("sweep:cap:start:from:")||
                        current.starts_with("end:from:")||
                        current.starts_with("start:from:")||
                        current.starts_with("generated:"))return true;
                const auto parent=kernel::boolean_face_parent(current);
                if(!parent)return false;
                semantic=parent->second;
            }
            return false;
        };
        // A later sibling operation may split this cap while preserving its
        // original topology ancestry behind a Boolean wrapper.  The sheet
        // role and the authored cap ancestor, not textual prefix position,
        // define the same stable joining face after cold regeneration.
        return face.sheet_role==kernel::SheetFaceRole::ThicknessFace&&
            has_cap_ancestry();
    });
    if(!skin||!cap)throw std::invalid_argument("Flat attachment requires a straight boundary of a sheet end face.");
    return bend_sheet_references(edge,start);
}

void update_flat_sheet_attachment(HistoryContainer& feature,sketcher::Sketch& sketch,
        const kernel::ViewerReferenceGeometry& geometry,const std::string& document_id) {
    auto& placement=feature.placement;
    if(placement.references.size()!=3)throw std::invalid_argument("Incomplete Flat sheet attachment.");
    const auto& source=placement.references.front();
    const auto* edge=current_sheet_attachment_edge(placement.references,geometry);
    if(!edge)throw std::invalid_argument("Missing Flat attachment edge.");
    const auto expected=flat_sheet_references(*edge,
        current_sheet_attachment_anchor(*edge,placement));
    const auto& face=placement.references[1];
    const auto same_face_ancestry=[&] {
        if(face.instance_path!=expected[1].instance_path)return false;
        auto owner=expected[1].owner_id,semantic=expected[1].semantic_key;
        for(unsigned depth=0;depth<64;++depth) {
            if(owner==face.owner_id&&semantic==face.semantic_key)return true;
            const auto parent=kernel::boolean_face_parent(semantic);
            if(!parent)return false;
            owner=parent->first;semantic=parent->second;
        }
        return false;
    }();
    if(!same_face_ancestry||face.offset!=0||face.flip||source.flip||
        placement.orientation_back||placement.orientation_quarter_turns||
        placement.rotation_offset_x!=0||placement.rotation_offset_y!=0||placement.rotation_offset_z!=0)
        throw std::invalid_argument("Flat attachment orientation is derived from its sheet edge.");
    const auto side=bend_attachment_profile_direction(placement.references,geometry);
    if(!side)throw std::invalid_argument("Flat requires a planar sheet joining face.");
    // The selected skin is the authored attachment plane. The new
    // sheet must continue between that skin and the existing opposite skin;
    // a forward or symmetric extrusion would place material on the wrong
    // side of the joining surface.
    feature.flat.direction=ExtrusionDirection::Reverse;
    feature.flat.thickness=edge->edge_treatment_side_references.front().sheet_thickness;
    const kernel::Vec3 rotation{placement.rotation_x,placement.rotation_y,placement.rotation_z};
    // Consume the ordinary reference frame: local Y is the edge, local Z
    // leaves the joining cap. The thickness runs opposite the Sketch normal.
    sketch.plane=sketcher::SketchPlane::YZ;sketch.plane_auto=true;sketch.plane_offset=0;
    sketch.resolved_origin={placement.x,placement.y,placement.z};
    sketch.resolved_x_axis=rotated_vector({0,*side,0},rotation);
    sketch.resolved_y_axis=rotated_vector({0,0,1},rotation);
    sketch.resolved_normal=rotated_vector({*side,0,0},rotation);
    std::array<std::pair<kernel::VertexReference,kernel::Vec3>,2> endpoints{{
        {edge->edge_treatment_endpoint_references[0],edge->points.front()},
        {edge->edge_treatment_endpoint_references[1],edge->points.back()}}};
    const auto old_reference=[&](const char* suffix) {
        return std::ranges::find(sketch.external_references,
            sketch.id+suffix,&sketcher::SketchExternalReference::id);
    };
    const auto old_first=old_reference(":flat-attachment:first");
    const auto old_last=old_reference(":flat-attachment:last");
    std::set<std::string> attachment_points;
    for(const auto& constraint:sketch.constraints)
        if(!constraint.suppressed&&constraint.kind==
                sketcher::ConstraintKind::PointReference&&
                (constraint.second_point_id==sketch.id+":flat-attachment:first"||
                 constraint.second_point_id==sketch.id+":flat-attachment:last"))
            attachment_points.insert(constraint.first_point_id);
    for(const auto& dimension:sketch.dimensions)
        if(dimension.driving&&!dimension.suppressed&&
            (dimension.id==sketch.id+":flat-correction:first"||
             dimension.id==sketch.id+":flat-correction:last"))
            attachment_points.insert(dimension.second_point_id);
    const bool guide_free_source_outline=
        std::ranges::none_of(sketch.segments,
            &sketcher::SketchSegment::construction)&&
        sketch.dimensions.empty()&&
        std::ranges::all_of(sketch.constraints,[](const auto& constraint) {
            return constraint.suppressed||constraint.kind==
                sketcher::ConstraintKind::PointReference;
        });
    const auto matches=[](const auto& old,const auto& current) {
        return old.source_owner_id==current.owner_id&&
            old.source_semantic_key==current.semantic_key&&
            old.source_instance_path==current.instance_path;
    };
    const bool have_old=old_first!=sketch.external_references.end()&&
        old_last!=sketch.external_references.end();
    const int direct_identity=have_old?
        static_cast<int>(matches(*old_first,endpoints[0].first))+
        static_cast<int>(matches(*old_last,endpoints[1].first)):0;
    const int reversed_identity=have_old?
        static_cast<int>(matches(*old_first,endpoints[1].first))+
        static_cast<int>(matches(*old_last,endpoints[0].first)):0;
    // A complete pair is authoritative when the source Bend is moved to the
    // opposite sheet side: its stable endpoint identities intentionally move
    // with it.  A later Boolean may, however, replace just one endpoint by the
    // oldest contributing sibling identity.  That incomplete identity pair is
    // not evidence of an orientation change; retain the closest physical side.
    const int strongest_identity=std::max(direct_identity,reversed_identity);
    if(strongest_identity==2&&reversed_identity>direct_identity)
        std::swap(endpoints[0],endpoints[1]);
    else if(strongest_identity<2&&have_old&&
            old_first->cached_points.size()==1&&old_last->cached_points.size()==1) {
        const auto first=sketch.local_point(endpoints[0].second);
        const auto last=sketch.local_point(endpoints[1].second);
        const auto distance=[](const auto& a,const auto& b) {
            return std::hypot(a[0]-b[0],a[1]-b[1]);
        };
        const double direct=distance(first,old_first->cached_points.front())+
            distance(last,old_last->cached_points.front());
        const double reversed=distance(first,old_last->cached_points.front())+
            distance(last,old_first->cached_points.front());
        if(reversed<direct)std::swap(endpoints[0],endpoints[1]);
    } else if(!have_old)std::ranges::sort(endpoints,{},[](const auto& endpoint) {
        return endpoint.first.semantic_key;
    });
    for(std::size_t i=0;i<endpoints.size();++i) {
        const auto& [endpoint,position]=endpoints[i];
        const auto id=sketch.id+(i?":flat-attachment:last":":flat-attachment:first");
        auto existing=std::ranges::find(sketch.external_references,id,&sketcher::SketchExternalReference::id);
        if(existing==sketch.external_references.end()) {
            sketch.external_references.push_back({});existing=std::prev(sketch.external_references.end());
        }
        const auto target=sketch.local_point(position);
        // Seed the exact attachment vertex before the generic nonlinear solve.
        // Otherwise an underconstrained Flat perimeter may distribute this
        // endpoint residual into unrelated remote vertices and shear the
        // source-face outline. Older profiles with an explicit parallel guide
        // retain their established complete-side translation; guide-free
        // profiles move only the shared joining vertex.
        if(existing->cached_points.size()==1) {
            const std::array delta{
                target[0]-existing->cached_points.front()[0],
                target[1]-existing->cached_points.front()[1]};
            std::set<std::string> driven_points;
            for(const auto& reference:sketch.constraints)
                if(!reference.suppressed&&reference.kind==
                        sketcher::ConstraintKind::PointReference&&reference.second_point_id==id)
                    driven_points.insert(reference.first_point_id);
            for(const auto& dimension:sketch.dimensions)
                if(dimension.driving&&!dimension.suppressed&&dimension.first_point_id==id&&
                    (dimension.id==sketch.id+":flat-correction:first"||
                     dimension.id==sketch.id+":flat-correction:last"))
                    driven_points.insert(dimension.second_point_id);
            for(const auto& point_id:driven_points) {
                auto* joining=sketch.find_point(point_id);
                if(!joining)continue;
                std::set<std::string> moved;
                for(const auto& side:sketch.segments) {
                    if(side.construction||
                            (side.first_point_id!=joining->id&&
                             side.second_point_id!=joining->id))continue;
                    const bool has_parallel=std::ranges::any_of(
                        sketch.constraints,[&](const auto& relation) {
                            if(relation.suppressed||relation.kind!=
                                    sketcher::ConstraintKind::Parallel)return false;
                            const auto other=relation.geometry_id==side.id?
                                relation.second_geometry_id:
                                relation.second_geometry_id==side.id?
                                    relation.geometry_id:std::string{};
                            const auto guide=std::ranges::find(
                                sketch.segments,other,&sketcher::SketchSegment::id);
                            return guide!=sketch.segments.end()&&
                                guide->construction;
                        });
                    if(!guide_free_source_outline&&!has_parallel)continue;
                    const auto& remote_id=side.first_point_id==joining->id?
                        side.second_point_id:side.first_point_id;
                    if(attachment_points.contains(remote_id))continue;
                    if(!moved.insert(remote_id).second)continue;
                    if(auto* remote=sketch.find_point(remote_id)) {
                        remote->x+=delta[0];remote->y+=delta[1];
                    }
                }
                joining->x+=delta[0];joining->y+=delta[1];
            }
        }
        existing->id=id;existing->kind=sketcher::ExternalReferenceKind::Point;
        existing->source_document_id=document_id;existing->source_owner_id=endpoint.owner_id;
        existing->source_semantic_key=endpoint.semantic_key;existing->source_instance_path=endpoint.instance_path;
        existing->cached_points={target};existing->broken=false;
    }
    const auto solved=sketch.solve();
    if(solved.status==sketcher::SolveStatus::Conflicting||solved.status==sketcher::SolveStatus::Invalid) {
        throw std::invalid_argument("Flat profile conflicts with its sheet endpoint references.");
    }
}

double flat_thickness(const HistoryContainer& feature,const SheetMetalDefaults& defaults) {
    if(feature.feature_kind!=FeatureKind::Flat || feature.combine_mode!=CombineMode::Add)
        throw std::invalid_argument("Flat must be an additive sheet metal feature.");
    const double thickness=feature.flat.thickness_override||feature.flat.sheet_attachment?feature.flat.thickness:defaults.thickness_mm.value_or(1.0);
    if(!std::isfinite(thickness)||thickness<.001||thickness>1000000)
        throw std::invalid_argument("Sheet thickness must be between 0.001 and 1000000 mm.");
    validate_extrusion_direction(feature.flat.direction);
    return thickness;
}

kernel::ExtrusionRequest flat_request(const HistoryContainer& feature,const sketcher::Sketch& sketch,const SheetMetalDefaults& defaults) {
    if(sketch.id!=feature.flat.sketch_id||sketch.owner_container_id!=feature.id)
        throw std::invalid_argument("Flat must own its profile Sketch.");
    if(sketch.plane_offset!=0)
        throw std::invalid_argument("Flat profile must lie on its container plane.");
    const auto direction=feature.flat.sheet_attachment?
        ExtrusionDirection::Reverse:feature.flat.direction;
    return extrusion_request(sketch,flat_thickness(feature,defaults),direction);
}

kernel::ViewerMesh flat_preview(const HistoryContainer& feature,const sketcher::Sketch& sketch,const SheetMetalDefaults& defaults) {
    static_cast<void>(flat_request(feature,sketch,defaults));
    // Reuse the pure profile wire calculation; no body calculation for a draft.
    PartDocument preview;preview.sketches.push_back(sketch);
    auto extrusion=feature;extrusion.feature_kind=FeatureKind::Extrusion;
    auto& p=extrusion.extrusion;p=ExtrusionParameters{};p.sketch_id=sketch.id;
    p.height=p.length_forward=flat_thickness(feature,defaults);
    p.direction=feature.flat.direction==ExtrusionDirection::Reverse?ExtrusionDirection::Reverse:ExtrusionDirection::Forward;
    if(feature.flat.direction==ExtrusionDirection::Symmetric) {
        p.extent_mode=ProfileExtentMode::Symmetric;p.length_forward*=.5;
    }
    kernel::ViewerMesh result;result.edges=preview.extrusion_preview_edges(extrusion);return result;
}

ProfileStatus profile_status(const zima::sketcher::Sketch& source) {
    if(std::ranges::any_of(source.offsets,[](const auto& value){return value.broken;}) ||
       std::ranges::any_of(source.curve_trims,[](const auto& value){return value.broken;}))return ProfileStatus::Invalid;
    try {
        const auto sketch=source.evaluated_profile_sketch();
        const auto geometry=[](const auto& curves){return std::ranges::any_of(curves,[](const auto& curve){return !curve.construction;});};
        if(!geometry(sketch.segments)&&!geometry(sketch.circles)&&!geometry(sketch.arcs)&&
           !geometry(sketch.ellipses)&&!geometry(sketch.elliptical_arcs)&&!geometry(sketch.bsplines)&&
           std::ranges::none_of(sketch.texts,[](const auto& text){return text.modeling_geometry&&!text.contours.empty();}) &&
           std::ranges::none_of(sketch.reference_images,[](const auto& image){return image.modeling_geometry;}))return ProfileStatus::Empty;
        try {static_cast<void>(extrusion_request(source,1.0,ExtrusionDirection::Forward));return ProfileStatus::Closed;}
        catch(const std::exception&) {}
        std::string end;static_cast<void>(open_sweep_profile(source,end));return ProfileStatus::Open;
    }catch(const std::exception&){return ProfileStatus::Invalid;}
}

namespace {
// Use the very same major direction and normal as the exact kernel wire.
// The authored second semiaxis can be longer than the first or reversed.
double profile_ellipse_parameter(const kernel::ExtrusionRequest::EllipseProfile& e,
        kernel::Vec3 normal, kernel::Vec3 position) {
    const auto u=e.major_axis_direction;
    const kernel::Vec3 v{normal.y*u.z-normal.z*u.y,normal.z*u.x-normal.x*u.z,normal.x*u.y-normal.y*u.x};
    const auto project=[&](kernel::Vec3 axis) {
        return (position.x-e.center.x)*axis.x+(position.y-e.center.y)*axis.y+(position.z-e.center.z)*axis.z;
    };
    const double x=project(u)/e.major_radius,y=project(v)/e.minor_radius;
    if(std::abs(std::hypot(x,y)-1.)*e.major_radius>std::max(1e-6,e.major_radius*1e-7))
        throw std::runtime_error("Párovací bod neleží na obvodu profilu.");
    return std::atan2(y,x);
}

kernel::Sweep3DRequest::Section profile_correspondence_section(
        const sketcher::Sketch& sketch,const std::string& start_point_id,bool allow_open,bool allow_holes,
        bool reversed=false) {
    zima::kernel::ExtrusionRequest source;
    std::string thin_end;
    try { source=extrusion_request(sketch,1.0,ExtrusionDirection::Forward); }
    catch (const std::exception&) {
        if (!allow_open) throw;
        source=open_sweep_profile(sketch,thin_end,start_point_id);
    }
    if ((!allow_holes && !source.inner_profiles.empty()) ||
        !source.additional_profile_regions.empty()) {
        throw std::runtime_error(
            "Sweep/Loft vyžaduje jednu konturu bez dalších oblastí a otvorů");
    }
    zima::kernel::ExtrusionRequest::ProfileRegion region;
    region.region_id = std::move(source.profile_region_id);
    region.outer_boundary_id = std::move(source.outer_boundary_id);
    region.inner_boundary_ids = std::move(source.inner_boundary_ids);
    region.outer_edge_source_ids =
        std::move(source.outer_edge_source_ids);
    region.inner_edge_source_ids =
        std::move(source.inner_edge_source_ids);
    region.outer_vertex_source_ids =
        std::move(source.outer_vertex_source_ids);
    region.inner_vertex_source_ids =
        std::move(source.inner_vertex_source_ids);
    region.outer_profile = std::move(source.outer_profile);
    region.inner_profiles = std::move(source.inner_profiles);
    const auto mapping=sweep3d_profile_correspondence(
        sketch,start_point_id,allow_open,reversed);
    std::optional<zima::kernel::Vec3> circle_radial;
    if(const auto* circle=std::get_if<zima::kernel::ExtrusionRequest::CircleProfile>(&region.outer_profile)) {
        const auto center=circle->center;
        const auto radius=circle->radius;
        const auto circle_id=region.outer_edge_source_ids.front();
        if(mapping.point_ids.size()==1) {
            const auto& p=mapping.positions.front();
            circle_radial=zima::kernel::Vec3{p.x-center.x,p.y-center.y,p.z-center.z};
            region.outer_vertex_source_ids=mapping.point_ids;
        } else if(mapping.point_ids.size()>1) {
            zima::kernel::ExtrusionRequest::CurvedProfile split;
            region.outer_edge_source_ids.clear();
            region.outer_vertex_source_ids=mapping.point_ids;
            for(std::size_t i=0;i<mapping.point_ids.size();++i) {
                const auto j=(i+1)%mapping.point_ids.size();
                const auto* a=sketch.find_point(mapping.point_ids[i]);
                const auto* b=sketch.find_point(mapping.point_ids[j]);
                const auto native=std::ranges::find_if(sketch.circles,
                    [&](const auto& c){return c.id==circle_id;});
                const auto* c=sketch.find_point(native->center_point_id);
                double first=std::atan2(a->y-c->y,a->x-c->x);
                double last=std::atan2(b->y-c->y,b->x-c->x);
                if(reversed) {while(last>=first)last-=2*std::numbers::pi;}
                else {while(last<=first)last+=2*std::numbers::pi;}
                const double middle=(first+last)*.5;
                split.curves.push_back(zima::kernel::ExtrusionRequest::ArcCurve{
                    mapping.positions[i],
                    sketch.world_point(c->x+radius*std::cos(middle),c->y+radius*std::sin(middle)),
                    mapping.positions[j]});
                region.outer_edge_source_ids.push_back(circle_id+":span:"+
                    mapping.point_ids[i]+":"+mapping.point_ids[j]);
            }
            region.outer_profile=std::move(split);
        }
    } else if(const auto* ellipse=std::get_if<kernel::ExtrusionRequest::EllipseProfile>(&region.outer_profile)) {
        region.outer_vertex_source_ids=mapping.point_ids;
        if(mapping.point_ids.size()==1) {
            const auto& p=mapping.positions.front();
            circle_radial=kernel::Vec3{p.x-ellipse->center.x,p.y-ellipse->center.y,p.z-ellipse->center.z};
        } else if(mapping.point_ids.size()>1) {
            const auto id=region.outer_edge_source_ids.front();
            region.outer_edge_source_ids.clear();
            kernel::ExtrusionRequest::CurvedProfile split;
            const auto parameter=[&](std::size_t i) {
                const double t=profile_ellipse_parameter(*ellipse,source.direction,mapping.positions[i]);
                return reversed ? -t : t;
            };
            for(std::size_t i=0;i<mapping.point_ids.size();++i) {
                const auto j=(i+1)%mapping.point_ids.size();
                const double first=parameter(i);
                double last=parameter(j);
                if(last<=first)last+=2*std::numbers::pi;
                split.curves.push_back(kernel::ExtrusionRequest::EllipticalArcCurve{
                    mapping.positions[i],mapping.positions[j],ellipse->center,ellipse->major_axis_direction,
                    ellipse->major_radius,ellipse->minor_radius,first,last,reversed});
                region.outer_edge_source_ids.push_back(id+":span:"+mapping.point_ids[i]+":"+mapping.point_ids[j]);
            }
            region.outer_profile=std::move(split);
        }
    } else if(!mapping.point_ids.empty() && mapping.closed) {
        const auto first=std::ranges::find(region.outer_vertex_source_ids,mapping.point_ids.front());
        if(first==region.outer_vertex_source_ids.end())
            throw std::runtime_error("Chybí první vrchol párování.");
        const auto offset=std::distance(region.outer_vertex_source_ids.begin(),first);
        const auto rotate=[offset](auto& values) {
            if(offset>=static_cast<std::ptrdiff_t>(values.size()))
                throw std::runtime_error("Nesouhlasí počet hran a bodů profilu.");
            std::rotate(values.begin(),values.begin()+offset,values.end());
        };
        rotate(region.outer_edge_source_ids);
        rotate(region.outer_vertex_source_ids);
        if(auto* polygon=std::get_if<zima::kernel::ExtrusionRequest::PolygonProfile>(&region.outer_profile))
            rotate(polygon->vertices);
        else if(auto* curves=std::get_if<zima::kernel::ExtrusionRequest::CurvedProfile>(&region.outer_profile))
            rotate(curves->curves);
        if(reversed) {
            // Keep the selected first native point. The preceding source edge
            // becomes its outgoing edge when traversal is reversed.
            std::reverse(region.outer_edge_source_ids.begin(),region.outer_edge_source_ids.end());
            std::reverse(region.outer_vertex_source_ids.begin()+1,region.outer_vertex_source_ids.end());
            if(auto* polygon=std::get_if<kernel::ExtrusionRequest::PolygonProfile>(&region.outer_profile))
                std::reverse(polygon->vertices.begin()+1,polygon->vertices.end());
            else if(auto* curves=std::get_if<kernel::ExtrusionRequest::CurvedProfile>(&region.outer_profile)) {
                std::reverse(curves->curves.begin(),curves->curves.end());
                for(auto& entry:curves->curves)std::visit([](auto& curve) {
                    std::swap(curve.start,curve.end);
                    using Curve=std::decay_t<decltype(curve)>;
                    if constexpr(std::is_same_v<Curve,kernel::ExtrusionRequest::EllipticalArcCurve>) {
                        const auto first=curve.start_parameter;
                        curve.start_parameter=-curve.end_parameter;curve.end_parameter=-first;
                        curve.reversed=!curve.reversed;
                    } else if constexpr(std::is_same_v<Curve,kernel::ExtrusionRequest::BSplineCurve>) {
                        std::reverse(curve.control_points.begin(),curve.control_points.end());
                        kernel::reverse_bspline_parameters(curve.knots,curve.weights);
                    }
                },entry);
            }
        }
    }
    return {{},{},0,source.direction,std::move(region),circle_radial,thin_end};
}
void fill_sweep_sections(zima::kernel::Sweep3DRequest& sweep, const std::vector<Sweep3DProfile>& profiles, bool allow_holes=false) {
std::unordered_set<std::string> assigned_points;
for (const auto& profile : profiles) {
    const auto point = std::find(
        sweep.path_point_ids.begin(), sweep.path_point_ids.end(),
        profile.point_id + (profile.incoming ? ":in" : ":out"));
    if (point == sweep.path_point_ids.end() && profile.incoming) continue;
    if (point == sweep.path_point_ids.end() ||
        !assigned_points.insert(profile.point_id + (profile.incoming ? ":in" : ":out")).second) {
        throw std::runtime_error(
            "Sweep/Loft permits at most one profile per path Point");
    }
    const auto sketch=sketcher::Sketch::from_serialized(profile.sketch_serialized);
    if(!sweep3d_profile_has_geometry(sketch))continue;
    auto section=profile_correspondence_section(sketch,profile.correspondence_start_point_id,
        sweep.thin||!sweep.make_solid,allow_holes,profile.correspondence_reversed);
    section.profile_id=profile.id;section.point_id=*point;
    section.point_index=static_cast<std::size_t>(std::distance(sweep.path_point_ids.begin(),point));
    sweep.sections.push_back(std::move(section));
}
std::ranges::sort(sweep.sections,
    [](const auto& first, const auto& second) {
        return first.point_index < second.point_index;
    });
if (sweep.sections.empty() || sweep.sections.front().point_index != 0) {
    throw std::runtime_error("Sweep/Loft vyžaduje vyplněnou skicu v prvním bodě dráhy.");
}
const auto check_pair = [](const auto& left, const auto& right) {
    const auto first=left.profile.outer_vertex_source_ids.size();
    const auto second=right.profile.outer_vertex_source_ids.size();
    if(first!=second) throw std::runtime_error(
        "Sousední profily Sweep/Loftu mají rozdílný počet párovacích bodů ("+
        std::to_string(first)+" a "+std::to_string(second)+
        "). Na kružnici přidejte body s vazbou C nebo K; obdélník má 4 vrcholy.");
};
if (sweep.separate_segments) {
    const auto source_at = [&](std::size_t station) -> const auto& {
        auto source=sweep.sections.begin();
        for(auto next=source;next!=sweep.sections.end() && next->point_index<=station;++next)
            source=next;
        return *source;
    };
    for(std::size_t segment=0;segment<sweep.path_segments.size();++segment)
        check_pair(source_at(2*segment),source_at(2*segment+1));
} else {
    for(std::size_t i=1;i<sweep.sections.size();++i)
        check_pair(sweep.sections[i-1],sweep.sections[i]);
}
}
}

#include "boundary_surface.inc"
#include "surface_sewing.inc"
#include "surface_thicken.inc"
#include "surface_intersection.inc"
#include "surface_trim.inc"
#include "general_surface.inc"
#include "loft.inc"

zima::kernel::Sweep3DRequest PartDocument::sweep2d_request(const HistoryContainer& input,std::optional<double> override_tolerance) {
    const double tolerance=override_tolerance.value_or(input.sweep_precision.effective());
    auto c=input;
    // Traversal is an authoring preference. Calculate in the original native
    // order so reversing station entry cannot exchange cap/rail identities or
    // mirror an asymmetric profile. The ordinary kernel path remains shared
    // with sheet features; no alternative transport or topology naming is needed.
    if(c.sweep2d.path_reversed) {
        c.sweep2d.path_reversed=false;
        for(auto& profile:c.sweep2d.profiles)profile.incoming=!profile.incoming;
    }
    reframe_sweep2d_sketches(c);const auto route=sweep2d_route(c,tolerance);
    kernel::Sweep3DRequest request;request.linear_tolerance=tolerance;request.separate_segments=true;
    const bool closed=helical_geometry::norm(helical_geometry::sub(
        route.stations.front().origin,route.stations.back().origin))<1e-7;
    request.attachment_endpoints=!closed;
    for(const auto& station:route.stations){request.path_points.push_back(station.origin);
        request.path_point_ids.push_back(station.point_id+(station.incoming?":in":":out"));}
    request.path_segments=route.segments;
    const auto& p=c.sweep2d;
    request.make_solid=p.result_type!=ProfileResultType::Surface;
    if(p.result_type==ProfileResultType::Thin) {
        require_positive(p.thickness,"Tloušťka 2D tažení");request.thin=true;
        request.thin_first=p.thin_mode==ThinMode::OneSide?0:p.thin_mode==ThinMode::OtherSide?-p.thickness:-p.thickness/2;
        request.thin_second=p.thin_mode==ThinMode::OtherSide?0:p.thin_mode==ThinMode::OneSide?p.thickness:p.thickness/2;
    }
    auto profiles=p.profiles;
    const auto sources=sweep2d_profile_sources(p,route);
    const auto path=zima::sketcher::Sketch::from_serialized(p.path_sketch);
    // An endpoint-only profile also defines the otherwise empty leading span.
    // Seed it transiently without inserting another authored Sketch.
    if(const auto* source=sources.front();source) {
        const auto& station=route.stations.front();
        const bool own=source->point_id==station.point_id&&source->incoming==station.incoming;
        if(!own) {
            auto seed=*source;seed.point_id=station.point_id;seed.incoming=station.incoming;
            auto sketch=zima::sketcher::Sketch::from_serialized(seed.sketch_serialized);
            sketch.resolved_origin=station.origin;sketch.resolved_normal=station.tangent;
            sketch.resolved_x_axis=helical_geometry::unit(helical_geometry::cross(path.resolved_normal,sketch.resolved_normal));
            sketch.resolved_y_axis=path.resolved_normal;seed.sketch_serialized=sketch.serialized();
            std::erase_if(profiles,[&](const auto& profile){return profile.point_id==station.point_id&&profile.incoming==station.incoming;});
            profiles.push_back(std::move(seed));
        }
    }
    fill_sweep_sections(request,profiles,true);
    if(closed && request.sections.back().point_index+1!=request.path_points.size()) {
        auto closing=request.sections.front();
        closing.point_index=request.path_points.size()-1;
        closing.point_id=request.path_point_ids.back();
        request.sections.push_back(std::move(closing));
    }
    return request;
}
std::vector<zima::kernel::ViewerEdge> PartDocument::sweep2d_sketch_edges(const HistoryContainer& input) {
    std::vector<kernel::ViewerEdge> result;
    for(std::size_t i=0;i<=input.sweep2d.profiles.size();++i) {
        const auto sketch=zima::sketcher::Sketch::from_serialized(input.sweep2d.sketch_data(i));
        for(auto edge:sketch.viewer_mesh().edges) {
            if(!is_profile_preview_source_edge(edge))continue;
            edge.reference.owner_id=input.id;
            edge.reference.semantic_key=(i?"sweep2d:sketch:profile:"+input.sweep2d.profiles[i-1].id+":":"sweep2d:sketch:path:")+edge.reference.semantic_key;
            result.push_back(std::move(edge));
        }
    }
    return result;
}
zima::kernel::ViewerMesh PartDocument::sweep2d_preview_mesh(const HistoryContainer& input) {
    using namespace helical_geometry;
    auto c=input;reframe_sweep2d_sketches(c);
    const auto path=planar_sweep_path(c);const auto route=sweep2d_route(c);
    kernel::ViewerMesh result;
    const auto& first=route.stations.front();
    const kernel::EdgeReference start_ref{c.id,"sweep2d:path-start:"+first.point_id,{}};
    result.points.push_back({first.origin,{start_ref.owner_id,start_ref.semantic_key,{}}});
    result.constraint_markers.push_back({first.origin,"1",start_ref,{}});
    const double arrow_length=std::clamp(norm(sub(route.segments.front().end,first.origin))*.1,1.,8.);
    const auto tip=add(first.origin,mul(first.tangent,arrow_length));
    const auto side=unit(cross(path.sketch.resolved_normal,first.tangent));
    const auto back=sub(tip,mul(first.tangent,arrow_length*.3));
    kernel::ViewerEdge arrow;arrow.reference={c.id,"sweep2d:path-direction",{}};
    arrow.points={first.origin,tip,add(back,mul(side,arrow_length*.15)),tip,sub(back,mul(side,arrow_length*.15))};
    result.edges.push_back(std::move(arrow));
    for(std::size_t i=0;i<path.curves.size();++i) {
        kernel::ViewerEdge edge;edge.reference={c.id,"sweep2d:path:"+path.curves[i].id,{}};
        for(unsigned j=0;j<=128;++j)edge.points.push_back(path.at(i,double(j)/128));
        result.edges.push_back(std::move(edge));
    }
    const auto sources=sweep2d_profile_sources(c.sweep2d,route);
    for(std::size_t i=0;i<route.stations.size();++i) {
        const auto& station=route.stations[i];const auto* source=sources[i];
        if(!source)continue;
        auto sketch=zima::sketcher::Sketch::from_serialized(source->sketch_serialized);
        sketch.resolved_origin=station.origin;sketch.resolved_normal=mul(station.tangent,c.sweep2d.path_reversed?-1.:1.);
        sketch.resolved_x_axis=unit(cross(path.sketch.resolved_normal,sketch.resolved_normal));sketch.resolved_y_axis=path.sketch.resolved_normal;
        auto edges=profile_preview_source_edges(sketch);
        if(c.sweep2d.result_type==ProfileResultType::Thin)try {
            std::optional<V> start;std::string end;
            try {const auto open=open_sweep_profile(sketch,end,source->correspondence_start_point_id);
                if(const auto* p=sketch.find_point(open.outer_vertex_source_ids.front()))start=sketch.world_point(p->x,p->y);}catch(const std::exception&){}
            edges=thin_profile_preview_edges(sketch,c.sweep2d.thickness,c.sweep2d.thin_mode,true,start);
        }catch(const std::exception&){}
        const auto key=station.point_id+(station.incoming?":in:":":out:");
        for(auto edge:edges){edge.reference.owner_id=c.id;edge.reference.semantic_key="sweep2d:profile:"+key+edge.reference.semantic_key;result.edges.push_back(std::move(edge));}
        try {
            const auto mapping=sweep3d_profile_correspondence(sketch,source->correspondence_start_point_id,c.sweep2d.result_type!=ProfileResultType::Solid,source->correspondence_reversed);
            for(std::size_t i=0;i<mapping.positions.size();++i) {
                const kernel::EdgeReference ref{c.id,"sweep2d:profile-point:"+key+mapping.point_ids[i],{}};
                result.points.push_back({mapping.positions[i],{ref.owner_id,ref.semantic_key,ref.instance_path}});
                result.constraint_markers.push_back({mapping.positions[i],i==0?"1 – začátek":std::to_string(i+1),ref,{}});
            }
        }catch(const std::exception&){}
    }
    return result;
}

HistoryContainer PartDocument::create_helical_sweep_container() {
    auto c=create_sweep3d_container();
    c.feature_kind=FeatureKind::HelicalSweep;c.name="H-tažení";
    c.sweep_precision.default_tolerance=0.1;
    c.sweep3d={};
    for(unsigned i=0;i<3;++i){
        auto s=zima::sketcher::Sketch::create_default();s.owner_container_id=c.id;s.plane=zima::sketcher::SketchPlane::XY;s.refresh_default_frame();
        s.name=i==0?"Základní obrys":i==1?"Radiální dráha":"Průřez";
        if(i==1){c.helical.guide_start_point_id=s.add_point(0,0);s.set_point_fixed(c.helical.guide_start_point_id,true);}
        c.helical.sketches[i]=s.serialized();
    }
    return c;
}
void PartDocument::reframe_helical_sketches(HistoryContainer& c,unsigned through_stage) {
    using namespace helical_geometry;
    const double base_offset=zima::sketcher::Sketch::from_serialized(c.helical.sketches[0]).plane_offset;
    if(!std::isfinite(base_offset)||std::abs(base_offset)>1000000)
        throw std::runtime_error("The base Sketch offset is outside the supported range.");
    reframe_sweep_base(c,c.helical.sketches[0],"helical:base");
    // This is the Helical feature's own base-plane parameter. The container
    // position and all shared placement/2D Sweep behavior remain unchanged.
    auto base=zima::sketcher::Sketch::from_serialized(c.helical.sketches[0]);
    base.plane_offset=base_offset;
    base.resolved_origin=add(base.resolved_origin,mul(base.resolved_normal,base_offset));
    c.helical.sketches[0]=base.serialized();
    if(through_stage==0)return;
    auto p=path(c,false);
    auto guide=zima::sketcher::Sketch::from_serialized(c.helical.sketches[1]);
    guide.plane_reference_owner_id=c.id+":helical:radial";
    guide.resolved_origin=add(p.origin,mul(p.radial,p.radius));
    guide.resolved_x_axis=p.radial;guide.resolved_y_axis=p.axis;
    guide.resolved_normal=unit(cross(p.radial,p.axis));
    c.helical.sketches[1]=guide.serialized();
    if(through_stage<2)return;
    p=path(c);
    if (c.helical.curve_only) return;
    auto section=zima::sketcher::Sketch::from_serialized(c.helical.sketches[2]);
    section.plane_reference_owner_id=c.id+":helical:section";
    section.resolved_origin=p.at(0,0);
    section.resolved_normal=unit(p.derivative(0,0));
    section.resolved_x_axis=c.helical.spiral?
        mul(unit(cross(section.resolved_normal,p.axis)),p.left?-1.:1.):
        unit(sub(p.radial,mul(section.resolved_normal,dot(p.radial,section.resolved_normal))));
    section.resolved_y_axis=unit(cross(section.resolved_normal,section.resolved_x_axis));
    c.helical.sketches[2]=section.serialized();
}
namespace {
zima::kernel::Sweep3DRequest helical_path_request(const HistoryContainer& c,double linear_tolerance) {
    if(!std::isfinite(linear_tolerance)||linear_tolerance<=0)throw std::invalid_argument("Invalid sweep tolerance");
    using namespace helical_geometry;
    const auto p=path(c); zima::kernel::Sweep3DRequest request;request.transported=true;request.linear_tolerance=linear_tolerance;
    request.attachment_endpoints=true;
    request.rotation_axis=PartDocument::helical_axis_geometry(c).axes.at(0);
    request.path_points.push_back(p.at(0,0));request.path_point_ids.push_back(c.helical.start_point_id);
    std::function<void(std::size_t,double,double,unsigned)> approximate;
    approximate=[&](std::size_t i,double a,double b,unsigned depth){
        const auto first=p.at(i,a),last=p.at(i,b);
        const auto c1=add(first,mul(p.derivative(i,a),(b-a)/3));
        const auto c2=sub(last,mul(p.derivative(i,b),(b-a)/3));
        bool split=p.turns(i,a,b)>1./16;
        for(double t:{.25,.5,.75}){
            const auto q=add(add(mul(first,std::pow(1-t,3)),mul(c1,3*t*(1-t)*(1-t))),add(mul(c2,3*t*t*(1-t)),mul(last,t*t*t)));
            split=split||norm(sub(q,p.at(i,a+t*(b-a))))>linear_tolerance/2;
        }
        if(split){if(depth>=20)throw std::runtime_error("Nelze aproximovat dráhu v požadované přesnosti");const auto m=(a+b)/2;approximate(i,a,m,depth+1);approximate(i,m,b,depth+1);return;}
        request.path_segments.push_back({p.id(i),first,last,{first,c1,c2,last}});
        request.path_points.push_back(last);
        // These locators belong only to the transient approximation, never to persisted topology.
        request.path_point_ids.push_back(p.id(i)+":sample:"+std::to_string(b));
    };
    for(std::size_t i=0;i<p.count();++i) {
        const auto intervals=p.intervals(i);
        for(std::size_t j=1;j<intervals.size();++j)approximate(i,intervals[j-1],intervals[j],0);
    }
    return request;
}
}
zima::kernel::Sweep3DRequest PartDocument::helical_sweep_request(const HistoryContainer& input, std::optional<double> override_tolerance) {
    auto c=input;
    reframe_helical_sketches(c);
    auto request=helical_path_request(c,override_tolerance.value_or(c.sweep_precision.effective()));
    auto section=zima::sketcher::Sketch::from_serialized(c.helical.sketches[2]);
    request.make_solid=c.helical.result_type!=ProfileResultType::Surface;
    if(c.helical.result_type==ProfileResultType::Thin) {
        require_positive(c.helical.thickness,"profile thickness");request.thin=true;
        const auto& h=c.helical;
        request.thin_first=h.thin_mode==ThinMode::OneSide?0:h.thin_mode==ThinMode::OtherSide?-h.thickness:-h.thickness/2;
        request.thin_second=h.thin_mode==ThinMode::OtherSide?0:h.thin_mode==ThinMode::OneSide?h.thickness:h.thickness/2;
    }
    zima::kernel::ExtrusionRequest source;
    std::string open_end;
    try {source=extrusion_request(section,1.0,ExtrusionDirection::Forward);}
    catch(const std::exception&) {
        if(!request.thin&&request.make_solid)throw;
        source=open_sweep_profile(section,open_end);
    }
    if(!source.additional_profile_regions.empty())throw std::runtime_error("Průřez musí tvořit jednu souvislou oblast");
    zima::kernel::ExtrusionRequest::ProfileRegion region;
    region.region_id=source.profile_region_id;region.outer_boundary_id=source.outer_boundary_id;
    region.outer_edge_source_ids=source.outer_edge_source_ids;region.outer_vertex_source_ids=source.outer_vertex_source_ids;
    region.outer_profile=source.outer_profile;region.inner_profiles=source.inner_profiles;
    region.inner_boundary_ids=source.inner_boundary_ids;region.inner_edge_source_ids=source.inner_edge_source_ids;
    region.inner_vertex_source_ids=source.inner_vertex_source_ids;
    request.sections.push_back({section.id,c.helical.start_point_id,0,section.resolved_normal,region,std::nullopt,open_end});
    return request;
}
zima::kernel::ViewerMesh PartDocument::helical_axis_geometry(const HistoryContainer& input, bool provisional) {
    using namespace helical_geometry;
    auto c=input;
    reframe_helical_sketches(c,0);
    const auto base=zima::sketcher::Sketch::from_serialized(c.helical.sketches[0]);
    auto origin=base.world_point(0,0);
    auto axis=unit(base.resolved_normal);
    std::string parent=base.id;
    const auto circle=std::ranges::find_if(base.circles,[&](const auto& value){return value.id==c.helical.circle_id&&!value.construction;});
    if(circle!=base.circles.end()) {
        const auto center=point(base,circle->center_point_id);
        origin=base.world_point(center[0],center[1]);parent=circle->id;
    } else try {
        if(!c.helical.circle_id.empty())throw std::runtime_error("Chybí základní kružnice. Opravte základní skicu.");
        const BaseContour contour(base);const auto center=contour.center();
        origin=base.world_point(center.x,center.y);
    } catch(const std::exception&) {if(!provisional)throw;}
    double height=std::isfinite(c.helical.pitch)&&c.helical.pitch>1e-6?c.helical.pitch:5.;
    if(!c.helical.spiral)try {
        const auto curves=guide_curves(zima::sketcher::Sketch::from_serialized(c.helical.sketches[1]),c.helical.guide_start_point_id);
        const double value=curves.back().end[1];
        if(std::isfinite(value)&&std::abs(value)>1e-7)height=value;
        else if(!provisional)throw std::logic_error("Helical rotation axis requires a nonzero height");
    } catch(const std::exception&) {if(!provisional)throw;}
    const auto end=add(origin,mul(axis,height));
    const auto key="helical:rotation-axis:from:"+parent;
    zima::kernel::ViewerMesh result;
    result.axes.push_back({mul(add(origin,end),.5),mul(axis,height<0?-1.:1.),std::abs(height),{c.id,key,{}}});
    for(bool start:{true,false}) {
        zima::kernel::ViewerPoint marker;
        marker.position=start?origin:end;
        marker.reference={c.id,std::string(start?"helical:axis-point:start:from:":"helical:axis-point:end:from:")+key,{}};
        marker.display_owner_id=c.id;result.points.push_back(std::move(marker));
    }
    return result;
}
std::vector<zima::kernel::ViewerEdge> PartDocument::helical_sketch_edges(const HistoryContainer& input) {
    auto c=input;
    // Resolve every frame whose inputs are available. An unfinished guide
    // must not hide the already drawn sketches in their last resolved frames.
    try { reframe_helical_sketches(c); } catch(const std::exception&) {}
    std::vector<zima::kernel::ViewerEdge> result;
    const std::array<std::string,3> roles{"base:","radial:","section:"};
    for(unsigned i=0;i<(c.helical.curve_only ? 2u : 3u);++i){
        if(i==1&&c.helical.spiral)continue;
        const auto sketch=zima::sketcher::Sketch::from_serialized(c.helical.sketches[i]);
        for(auto edge:sketch.viewer_mesh().edges){
            if(!is_profile_preview_source_edge(edge))continue;
            edge.reference.owner_id=c.id;
            edge.reference.semantic_key="helical:sketch:"+roles[i]+edge.reference.semantic_key;
            // These are passive 3D context wires, no longer active Sketch
            // overlays (whose renderer recognizes only native Sketch keys).
            edge.overlay=false;
            result.push_back(std::move(edge));
        }
    }
    return result;
}
zima::kernel::ViewerMesh PartDocument::helical_curve_geometry(const HistoryContainer& input) {
    auto container=input;
    reframe_helical_sketches(container,1);
    const auto request=helical_path_request(container,container.sweep_precision.effective());
    zima::kernel::ViewerMesh mesh;
    for (std::size_t first=0;first<request.path_segments.size();) {
        const auto& segment=request.path_segments[first];
        std::size_t last=first+1;
        while (last<request.path_segments.size() &&
            request.path_segments[last].source_id==segment.source_id) ++last;
        zima::kernel::ViewerEdge edge;
        edge.reference={container.id,"curve:segment:helical:"+segment.source_id,{}};
        edge.display_owner_id=container.id;
        edge.overlay=true;
        zima::kernel::BSplineGeometry curve;
        curve.degree=3;
        curve.knots.assign(4,0.);
        for (std::size_t index=first;index<last;++index) {
            const auto& poles=request.path_segments[index].bezier_control_points;
            curve.poles.insert(curve.poles.end(),poles.begin()+(index==first?0:1),poles.end());
            if (index+1<last) curve.knots.insert(curve.knots.end(),3,double(index+1-first));
        }
        curve.knots.insert(curve.knots.end(),4,double(last-first));
        curve.weights.assign(curve.poles.size(),1.);
        const auto samples=12*(last-first);
        for (std::size_t index=0;index<=samples;++index)
            edge.points.push_back(zima::kernel::bspline_value(curve,double(index)/samples));
        edge.exact_spline=std::move(curve);
        if (input.helical.curve_only) mesh.edges.push_back(edge);
        mesh.original_references.edges.push_back(std::move(edge));
        first=last;
    }
    // The authored curve and the later material centerline expose the same
    // semantic endpoints. Approximation samples never define these identities.
    for(const bool start:{true,false}) {
        const auto& segment=start?request.path_segments.front():request.path_segments.back();
        zima::kernel::ViewerPoint point;
        point.position=start?segment.start:segment.end;
        point.reference={container.id,std::string("sweep:path-point:")+
            (start?"start:from:":"end:from:")+segment.source_id,{}};
        point.display_owner_id=container.id;
        point.always_visible=true;
        if(input.helical.curve_only)mesh.points.push_back(point);
        mesh.original_references.points.push_back(std::move(point));
    }
    auto axis=helical_axis_geometry(container);
    for(auto& point:axis.points)point.always_visible=true;
    if(input.helical.curve_only) {
        mesh.axes=axis.axes;
        mesh.points.insert(mesh.points.end(),axis.points.begin(),axis.points.end());
    }
    mesh.original_references.axes=std::move(axis.axes);
    mesh.original_references.points.insert(mesh.original_references.points.end(),axis.points.begin(),axis.points.end());
    return mesh;
}

std::vector<zima::kernel::ViewerEdge> PartDocument::helical_preview_edges(const HistoryContainer& input) {
    using namespace helical_geometry;
    if (input.helical.curve_only) return helical_curve_geometry(input).edges;
    auto c=input;reframe_helical_sketches(c,0);const auto p=path(c);std::vector<zima::kernel::ViewerEdge> edges;
    std::vector<V> positions,tangents;
    for(std::size_t i=0;i<p.count();++i){
        zima::kernel::ViewerEdge edge;edge.reference={c.id,"helical:guide:"+p.id(i),{}};
        const unsigned count=std::max(32u,static_cast<unsigned>(std::ceil(p.turns(i,0.,1.)*128)));
        for(unsigned j=0;j<=count;++j){const double u=double(j)/count;edge.points.push_back(p.at(i,u));if(i==0||j>0){positions.push_back(p.at(i,u));tangents.push_back(unit(p.derivative(i,u)));}}
        edges.push_back(std::move(edge));
    }
    reframe_helical_sketches(c);
    const auto section=zima::sketcher::Sketch::from_serialized(c.helical.sketches[2]);
    auto sketch_mesh=section.viewer_mesh();
    if(c.helical.result_type==ProfileResultType::Thin) {
        std::optional<V> start;std::string end;
        try {
            const auto open=open_sweep_profile(section,end);
            if(const auto* point=section.find_point(open.outer_vertex_source_ids.front()))start=section.world_point(point->x,point->y);
        }catch(const std::exception&){}
        sketch_mesh.edges=thin_profile_preview_edges(section,c.helical.thickness,c.helical.thin_mode,true,start);
    }
    std::vector<V> xs{section.resolved_x_axis},ys{section.resolved_y_axis};
    for(std::size_t i=1;i<positions.size();++i){
        const auto v=cross(tangents[i-1],tangents[i]);const auto cosine=dot(tangents[i-1],tangents[i]);
        auto x=xs.back();if(cosine>-1+1e-9)x=add(x,add(cross(v,x),mul(cross(v,cross(v,x)),1/(1+cosine))));
        x=unit(sub(x,mul(tangents[i],dot(x,tangents[i]))));xs.push_back(x);ys.push_back(unit(cross(tangents[i],x)));
    }
    const auto transported=[&](const V& q,std::size_t i){auto d=sub(q,section.resolved_origin);return add(positions[i],add(mul(xs[i],dot(d,section.resolved_x_axis)),mul(ys[i],dot(d,section.resolved_y_axis))));};
    for(const auto& e:sketch_mesh.edges){
        if(e.points.empty())continue;
        for(auto i:{std::size_t{0},positions.size()-1}){auto ring=e;ring.reference.owner_id=c.id;ring.reference.semantic_key="helical:section:"+e.reference.semantic_key;for(auto& q:ring.points)q=transported(q,i);edges.push_back(std::move(ring));}
        zima::kernel::ViewerEdge rail;rail.reference={c.id,"helical:rail:"+e.reference.semantic_key,{}};
        for(std::size_t i=0;i<positions.size();++i)rail.points.push_back(transported(e.points.front(),i));edges.push_back(std::move(rail));
    }
    return edges;
}

HistoryContainer PartDocument::create_sweep3d_container() {
    HistoryContainer container;
    container.id = make_id();
    container.feature_id = make_id();
    container.feature_parent_id = container.id;
    container.container_origin = create_container_origin(container.id);
    container.name = "3D tažení";
    container.feature_kind = FeatureKind::Sweep3D;
    container.sweep3d.path = create_construction(ConstructionKind::Curve3D);
    container.sweep3d.path.name = "Trajektorie";
    container.sweep3d.path.parent_construction_id = container.id;
    return container;
}

void PartDocument::set_sweep3d_owned_path(HistoryContainer& container, ConstructionObject path) {
    if (container.feature_kind != FeatureKind::Sweep3D || path.kind != ConstructionKind::Curve3D)
        throw std::invalid_argument("A 3D Sweep must own a 3D curve.");
    path.parent_construction_id = container.id;
    path.origin = {}; path.entity_origin = {}; path.rotation = {}; path.absolute_rotation = {};
    path.rotation_offset_x = 0; path.rotation_offset_y = 0; path.rotation_offset_z = 0;
    path.orientation_back = false; path.orientation_quarter_turns = 0;
    path.references.clear();
    std::erase_if(path.value_locks, [](const auto& key) { return key.starts_with("placement:"); });
    for (auto& point : path.curve_points) point.parent_construction_id = path.id;
    container.sweep3d.path = std::move(path);
}

Curve3DRoute curve3d_route(const ConstructionObject& path) {
    using V = zima::kernel::Vec3;
    const auto add = [](V a, V b) { return V{a.x+b.x, a.y+b.y, a.z+b.z}; };
    const auto sub = [](V a, V b) { return V{a.x-b.x, a.y-b.y, a.z-b.z}; };
    const auto scale = [](V a, double t) { return V{a.x*t, a.y*t, a.z*t}; };
    const auto norm = [](V a) { return std::hypot(a.x, a.y, a.z); };
    const auto dot = [](V a, V b) { return a.x*b.x+a.y*b.y+a.z*b.z; };
    Curve3DRoute result;
    const auto count = path.curve_points.size();
    if (count < 2) return result;
    if(path.curve_type==Curve3DType::Arc) {
        auto tangent=path.curve_start_normal;
        const double magnitude=norm(tangent);
        if(!std::isfinite(magnitude)||magnitude<1e-12)
            throw std::runtime_error("The first arc requires a valid plane normal.");
        tangent=scale(tangent,1/magnitude);
        result.stations.push_back({path.curve_points.front().id,"1",path.curve_points.front().origin,tangent,false,true});
        for(std::size_t i=1;i<count;++i) {
            const auto start=path.curve_points[i-1].origin,end=path.curve_points[i].origin;
            const auto chord=sub(end,start);const double distance=norm(chord),along=dot(chord,tangent);
            const auto transverse=sub(chord,scale(tangent,along));const double across=norm(transverse);
            if(!std::isfinite(distance)||distance<1e-9||across<=1e-12*distance)
                throw std::runtime_error("An arc endpoint must differ from its start and lie off the starting tangent.");
            const double radius=distance*distance/(2*across),angle=2*std::atan2(across,along);
            const auto radial=scale(transverse,-1/across),center=sub(start,scale(radial,radius));
            kernel::Sweep3DRequest::PathSegment segment;
            segment.source_id="curve:segment:"+path.curve_points[i-1].id+":"+path.curve_points[i].id;
            segment.start=start;segment.end=end;
            segment.arc_midpoint=add(center,add(scale(radial,radius*std::cos(angle/2)),scale(tangent,radius*std::sin(angle/2))));
            tangent=add(scale(radial,-std::sin(angle)),scale(tangent,std::cos(angle)));
            result.segments.push_back(std::move(segment));
            result.stations.push_back({path.curve_points[i].id,std::to_string(i+1)+".2",end,tangent,false,true});
        }
        return result;
    }
    std::vector<V> directions(count-1), entry(count), exit(count), midpoint(count);
    std::vector<double> lengths(count-1), trim(count);
    for (std::size_t i = 0; i < count; ++i) {
        entry[i] = exit[i] = path.curve_points[i].origin;
        const double radius = path.curve_points[i].curve_radius;
        if (!std::isfinite(radius) || radius < 0) {
            throw std::runtime_error("Rádius musí být konečné nezáporné číslo.");
        }
        if (i+1 < count) {
            const auto delta = sub(path.curve_points[i+1].origin, entry[i]);
            lengths[i] = norm(delta);
            if (!std::isfinite(lengths[i]) || lengths[i] < 1e-9) {
                throw std::runtime_error("Sousední body dráhy nesmí splývat a musí mít konečné souřadnice.");
            }
            directions[i] = scale(delta, 1 / lengths[i]);
        }
    }
    const bool polyline = path.curve_type == Curve3DType::Polyline;
    for (std::size_t i = 1; i+1 < count; ++i) {
        const double radius = polyline && path.curve_rounding_enabled
            ? path.curve_points[i].curve_radius : 0;
        if (radius == 0) continue;
        const auto incoming = directions[i-1], outgoing = directions[i];
        const double cosine = std::clamp(dot(incoming, outgoing), -1.0, 1.0);
        if (cosine > 1-1e-12) continue;
        if (cosine < -1+1e-12) {
            throw std::runtime_error("Obrat o 180° nelze zaoblit.");
        }
        // R * tan(turn / 2), independently checked against both neighboring
        // trims below. The three source points define the rounding plane.
        trim[i] = radius * std::sqrt((1-cosine) / (1+cosine));
        entry[i] = sub(entry[i], scale(incoming, trim[i]));
        exit[i] = add(exit[i], scale(outgoing, trim[i]));
        const auto bisector = sub(outgoing, incoming);
        const auto inward = scale(bisector, 1 / norm(bisector));
        const auto center = add(path.curve_points[i].origin,
            scale(inward, radius / std::sqrt((1+cosine) / 2)));
        midpoint[i] = sub(center, scale(inward, radius));
    }
    for (std::size_t i = 0; i+1 < count; ++i) {
        if (trim[i]+trim[i+1] >= lengths[i]-1e-9) {
            throw std::runtime_error("Rádiusy sousedních rohů přesahují délku úsečky.");
        }
    }
    const auto derivatives = polyline ? std::vector<V>{}
        : ordinary_curve3d_spline_derivatives(path);
    for (std::size_t i = 0; i < count; ++i) {
        const auto& point = path.curve_points[i];
        const auto label = std::to_string(i+1);
        if (i > 0 && i+1 < count) {
            result.stations.push_back({point.id, label+".1", entry[i],
                directions[i-1], true, trim[i] > 0 ||
                    (polyline && !path.curve_rounding_enabled)});
        }
        result.stations.push_back({point.id, i == 0 ? label : label+".2",
            exit[i], polyline ? directions[std::min(i, count-2)] : derivatives[i],
            false, true});
        if (i == 0) continue;
        zima::kernel::Sweep3DRequest::PathSegment segment;
        segment.source_id = "curve:segment:"+path.curve_points[i-1].id+":"+point.id;
        segment.start = exit[i-1];
        segment.end = entry[i];
        if (!polyline) {
            segment.bezier_control_points = {segment.start,
                add(segment.start, scale(derivatives[i-1], lengths[i-1]/3)),
                sub(segment.end, scale(derivatives[i], lengths[i-1]/3)), segment.end};
        }
        result.segments.push_back(std::move(segment));
        if (trim[i] > 0) {
            zima::kernel::Sweep3DRequest::PathSegment arc;
            arc.source_id = "curve:rounding:"+point.id;
            arc.start = entry[i];
            arc.end = exit[i];
            arc.arc_midpoint = midpoint[i];
            result.segments.push_back(std::move(arc));
        }
    }
    return result;
}

std::string sweep3d_cap_key(const ConstructionObject& path,
    std::size_t segment, bool start) {
    if (segment + 1 >= path.curve_points.size()) return {};
    return std::string("sweep:cap:") + (start ? "start:from:" : "end:from:") +
        "curve:segment:" + path.curve_points[segment].id + ":" +
        path.curve_points[segment+1].id;
}

std::string sweep3d_cap_label(const HistoryContainer& container, std::string_view key) {
    if (container.feature_kind != FeatureKind::Sweep3D) return {};
    const auto& path=container.sweep3d.path;
    for (std::size_t i=0;i+1<path.curve_points.size();++i) {
        for (bool start : {true,false}) {
            if (key!=sweep3d_cap_key(path,i,start)) continue;
            const auto first=i==0 ? "1" : std::to_string(i+1)+".2";
            const auto last=std::to_string(i+2)+(i+2<path.curve_points.size()?".1":".2");
            return "Úsek "+first+" → "+last+(start?" — začátek":" — konec");
        }
    }
    return {};
}

std::vector<zima::kernel::ViewerDimension> curve3d_radius_dimensions(
    const ConstructionObject& path) {
    std::vector<zima::kernel::ViewerDimension> result;
    if (path.suppressed || !path.reference_valid || !path.curve_rounding_enabled ||
        path.curve_type != Curve3DType::Polyline) return result;
    const auto route = curve3d_route(path);
    const auto rotation = placement_rotation_matrix_from_euler_degrees(path.rotation);
    const auto world = [&](const auto& point) {
        return placement_transform_point(rotation, path.origin, point);
    };
    for (const auto& segment : route.segments) {
        if (!segment.arc_midpoint) continue;
        const auto incoming = std::ranges::find_if(route.stations, [&](const auto& station) {
            return station.incoming && segment.source_id == "curve:rounding:" + station.point_id;
        });
        if (incoming == route.stations.end()) continue;
        const auto outgoing = std::ranges::find_if(route.stations, [&](const auto& station) {
            return !station.incoming && station.point_id == incoming->point_id;
        });
        const auto point = std::ranges::find_if(path.curve_points, [&](const auto& point) {
            return point.id == incoming->point_id;
        });
        if (outgoing == route.stations.end() || point == path.curve_points.end()) continue;
        const auto inward = trajectory_normalized(
            trajectory_subtract(outgoing->tangent, incoming->tangent));
        const auto normal = trajectory_normalized(
            trajectory_cross(incoming->tangent, outgoing->tangent));
        if (!inward || !normal) continue;
        const auto center = world(trajectory_add(*segment.arc_midpoint,
            trajectory_scale(*inward, point->curve_radius)));
        const auto rim = world(*segment.arc_midpoint);
        zima::kernel::ViewerDimension dimension{center, rim, center, rim,
            point->curve_radius, {point->id, "parameter:radius", {}}, "R"};
        dimension.kind = zima::kernel::ViewerDimensionKind::Radius;
        dimension.plane_normal = placement_transform_point(rotation, {}, *normal);
        result.push_back(std::move(dimension));
    }
    return result;
}

bool sweep3d_profile_has_geometry(const zima::sketcher::Sketch& sketch) {
    const auto has_curve = [](const auto& curves) {
        return std::ranges::any_of(curves, [](const auto& curve) {
            return !curve.construction;
        });
    };
    return has_curve(sketch.segments) || has_curve(sketch.circles) ||
        has_curve(sketch.arcs) || has_curve(sketch.ellipses) ||
        has_curve(sketch.elliptical_arcs) || has_curve(sketch.bsplines) ||
        std::ranges::any_of(sketch.texts, [](const auto& text) { return text.modeling_geometry; }) ||
        !sketch.import_blocks.empty();
}

Sweep3DCorrespondence sweep3d_profile_correspondence(
    const zima::sketcher::Sketch& sketch, const std::string& start_point_id, bool allow_open, bool reversed) {
    // Match the same materialized profile consumed by extrusion_request.
    // Corner tangency vertices retain the Sketch's persisted ancestry keys.
    if(std::ranges::any_of(sketch.corner_radii,[](const auto& corner) {
        return !corner.suppressed&&corner.radius>1.0e-9;
    }))return sweep3d_profile_correspondence(sketch.evaluated_profile_sketch(),start_point_id,allow_open,reversed);
    Sweep3DCorrespondence result;
    std::string effective_start=start_point_id;
    if(!sweep3d_profile_has_geometry(sketch)) return result;
    zima::kernel::ExtrusionRequest source;
    std::string open_end;
    try { source=extrusion_request(sketch,1.0,ExtrusionDirection::Forward); }
    catch (const std::exception&) {
        if (!allow_open) throw;
        source=open_sweep_profile(sketch,open_end,start_point_id);
        result.closed=false;
    }
    const auto* circle=std::get_if<kernel::ExtrusionRequest::CircleProfile>(&source.outer_profile);
    const auto* ellipse=std::get_if<kernel::ExtrusionRequest::EllipseProfile>(&source.outer_profile);
    if(circle || ellipse) {
        const auto& curve_id=source.outer_edge_source_ids.front();
        std::vector<std::pair<double,std::string>> angular;
        std::set<std::string> seen;
        const sketcher::SketchPoint* center=nullptr;
        const auto add=[&](const std::string& id) {
            if(!seen.insert(id).second)return;
            const auto* point=sketch.find_point(id);
            if(!point)throw std::runtime_error("Chybí vrchol profilu pro párování.");
            double angle;
            if(ellipse) {
                angle=profile_ellipse_parameter(*ellipse,source.direction,sketch.world_point(point->x,point->y));
            } else {
                if(!center || std::abs(std::hypot(point->x-center->x,point->y-center->y)-circle->radius)>
                        std::max(1e-6,circle->radius*1e-7))
                    throw std::runtime_error("Párovací bod neleží na kružnici; opravte vazbu C nebo K.");
                angle=std::atan2(point->y-center->y,point->x-center->x);
            }
            if(angle<0)angle+=2*std::numbers::pi;
            angular.emplace_back(angle,id);
        };
        if(ellipse) {
            const auto curve=std::ranges::find(sketch.ellipses,curve_id,&sketcher::SketchEllipse::id);
            if(curve==sketch.ellipses.end())throw std::runtime_error("Chybí vrchol profilu pro párování.");
            const auto hidden=sketcher::hidden_derived_control_points(sketch);
            for(const auto* axis:{&curve->major_point_id,&curve->minor_point_id})
                if(!hidden.contains(*axis))add(*axis);
        } else {
            const auto curve=std::ranges::find(sketch.circles,curve_id,&sketcher::SketchCircle::id);
            if(curve==sketch.circles.end())throw std::runtime_error("Chybí kružnice profilu.");
            center=sketch.find_point(curve->center_point_id);
        }
        const auto keypoint_prefix=std::string(ellipse ? "sketch_keypoint:ellipse:" : "sketch_keypoint:circle:")+curve_id+":";
        for(const auto& constraint:sketch.constraints) {
            if(constraint.suppressed)continue;
            const bool on_curve=constraint.kind==sketcher::ConstraintKind::PointOnCircle &&
                constraint.geometry_id==curve_id;
            const auto& reference=constraint.second_point_id;
            const bool on_keypoint=constraint.kind==sketcher::ConstraintKind::PointReference &&
                reference.starts_with(keypoint_prefix) && reference.size()==keypoint_prefix.size()+1 &&
                reference.back()>='0' && reference.back()<='3';
            if(on_curve || on_keypoint)add(constraint.first_point_id);
        }
        if(effective_start.empty() && !angular.empty()) effective_start=angular.front().second;
        std::ranges::sort(angular);
        for(const auto& [angle,id]:angular) {
            const auto* point=sketch.find_point(id);
            result.point_ids.push_back(id);
            result.positions.push_back(sketch.world_point(point->x,point->y));
        }
    } else {
        result.point_ids=source.outer_vertex_source_ids;
        if (!open_end.empty()) result.point_ids.push_back(open_end);
        for(const auto& id:result.point_ids) {
            const auto* point=sketch.find_point(id);
            if(!point) throw std::runtime_error("Chybí vrchol profilu pro párování.");
            result.positions.push_back(sketch.world_point(point->x,point->y));
        }
    }
    if(!effective_start.empty() && result.closed) {
        const auto first=std::ranges::find(result.point_ids,effective_start);
        if(first==result.point_ids.end())
            throw std::runtime_error("První párovací bod již není na obvodu profilu.");
        const auto offset=std::distance(result.point_ids.begin(),first);
        std::rotate(result.point_ids.begin(),first,result.point_ids.end());
        std::rotate(result.positions.begin(),result.positions.begin()+offset,result.positions.end());
    }
    if(result.closed&&reversed&&result.point_ids.size()>1) {
        std::reverse(result.point_ids.begin()+1,result.point_ids.end());
        std::reverse(result.positions.begin()+1,result.positions.end());
    }
    for(std::size_t i=0;i<result.positions.size();++i)
        for(std::size_t j=0;j<i;++j) {
            const auto& a=result.positions[i];const auto& b=result.positions[j];
            if(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<1e-7)
                throw std::runtime_error("Dva párovací body profilu splývají.");
        }
    return result;
}

ConstructionObject sweep3d_display_path(const HistoryContainer& container) {
    auto path=container.sweep3d.path;
    path.parent_construction_id.clear();
    path.origin={container.placement.x,container.placement.y,container.placement.z};
    path.entity_origin=path.origin;
    path.rotation={container.placement.rotation_x,container.placement.rotation_y,container.placement.rotation_z};
    path.absolute_rotation=path.rotation;
    path.rotation_offset_x=0.;path.rotation_offset_y=0.;path.rotation_offset_z=0.;
    path.orientation_back=false;path.orientation_quarter_turns=0;
    path.references.clear();path.definition=ConstructionDefinition::Absolute;
    return path;
}
zima::kernel::ViewerMesh sweep3d_preview_mesh(const HistoryContainer& container,bool include_profiles) {
    PartDocument carrier;carrier.constructions.push_back(sweep3d_display_path(container));
    auto result=carrier.construction_viewer_mesh(carrier.constructions.front().id,0.,true);
    if(include_profiles) {
        auto profiles=sweep3d_profiles_viewer_mesh(container);
        result.edges.insert(result.edges.end(),std::make_move_iterator(profiles.edges.begin()),std::make_move_iterator(profiles.edges.end()));
        result.points.insert(result.points.end(),std::make_move_iterator(profiles.points.begin()),std::make_move_iterator(profiles.points.end()));
        result.constraint_markers.insert(result.constraint_markers.end(),std::make_move_iterator(profiles.constraint_markers.begin()),std::make_move_iterator(profiles.constraint_markers.end()));
    }
    return result;
}
zima::kernel::ViewerMesh sweep3d_profiles_viewer_mesh(const HistoryContainer& container) {
    zima::kernel::ViewerMesh result;
    const auto route=curve3d_route(container.sweep3d.path);
    const Sweep3DProfile* source=nullptr;
    for(const auto& station:route.stations) {
        if(!station.active)continue;
        const auto own=std::ranges::find_if(container.sweep3d.profiles,[&](const auto& profile) {
            return profile.point_id==station.point_id && profile.incoming==station.incoming;
        });
        if(own!=container.sweep3d.profiles.end() && sweep3d_profile_has_geometry(
                zima::sketcher::Sketch::from_serialized(own->sketch_serialized))) source=&*own;
        if(!source)continue;
        auto framed=container;
        framed.sweep3d.profiles={*source};
        framed.sweep3d.profiles.front().point_id=station.point_id;
        framed.sweep3d.profiles.front().incoming=station.incoming;
        if(!PartDocument::reframe_sweep3d_profile(framed,0))continue;
        const auto& profile=framed.sweep3d.profiles.front();
        const auto sketch=zima::sketcher::Sketch::from_serialized(profile.sketch_serialized);
        auto mesh=sketch.viewer_mesh();
        if (container.sweep3d.result_type==ProfileResultType::Thin) {
            try {
                std::optional<zima::kernel::Vec3> start;
                std::string end;
                try {
                    const auto open=open_sweep_profile(sketch,end,profile.correspondence_start_point_id);
                    const auto* point=sketch.find_point(open.outer_vertex_source_ids.front());
                    if (point) start=sketch.world_point(point->x,point->y);
                } catch (const std::exception&) {}
                mesh.edges=thin_profile_preview_edges(sketch,container.sweep3d.thickness,
                    container.sweep3d.thin_mode,true,start);
            } catch (const std::exception&) {}
        }
        const std::string station_key=station.point_id+(station.incoming?":in":":out");
        for(auto edge:mesh.edges) {
            edge.reference.owner_id=container.id;
            edge.reference.semantic_key="curve:profile:"+station_key+":"+edge.reference.semantic_key;
            edge.display_owner_id=container.id;edge.overlay=true;
            result.edges.push_back(std::move(edge));
        }
        try {
            const auto mapping=sweep3d_profile_correspondence(sketch,profile.correspondence_start_point_id,container.sweep3d.result_type!=ProfileResultType::Solid,profile.correspondence_reversed);
            for(std::size_t i=0;i<mapping.positions.size();++i) {
                const zima::kernel::EdgeReference ref{container.id,
                    "profile-point:"+station_key+":"+mapping.point_ids[i],{}};
                result.points.push_back({mapping.positions[i],{ref.owner_id,ref.semantic_key,ref.instance_path}});
                result.constraint_markers.push_back({mapping.positions[i],i==0?"1 – začátek":std::to_string(i+1),ref,{}});
            }
        } catch(const std::exception&) {
            // A partially edited Sketch remains visible even before it has a valid profile.
        }
    }
    return result;
}

bool PartDocument::reframe_sweep3d_profile(
    HistoryContainer& container, std::size_t profile_index) {
    if (container.feature_kind != FeatureKind::Sweep3D ||
        profile_index >= container.sweep3d.profiles.size()) return false;
    auto& path = container.sweep3d.path;
    auto& profile = container.sweep3d.profiles[profile_index];
    if (path.kind != ConstructionKind::Curve3D ||
        path.curve_points.size() < 2 || profile.sketch_serialized.empty()) {
        return false;
    }
    const auto found = std::find_if(path.curve_points.begin(),
        path.curve_points.end(), [&](const auto& point) {
            return point.id == profile.point_id;
        });
    if (found == path.curve_points.end()) return false;
    const auto length = [](const zima::kernel::Vec3& value) {
        return std::hypot(std::hypot(value.x, value.y), value.z);
    };
    const auto scale = [](const zima::kernel::Vec3& value, double factor) {
        return zima::kernel::Vec3{
            value.x * factor, value.y * factor, value.z * factor};
    };
    const auto subtract = [](const auto& first, const auto& second) {
        return zima::kernel::Vec3{first.x-second.x, first.y-second.y,
            first.z-second.z};
    };
    const auto route = curve3d_route(path);
    const auto station = std::ranges::find_if(route.stations, [&](const auto& value) {
        return value.point_id == profile.point_id && value.incoming == profile.incoming;
    });
    if (station == route.stations.end()) return profile.incoming;
    if (!station->active) return true;
    auto tangent = station->tangent;
    tangent = rotated_vector(tangent, path.rotation);
    tangent = rotated_vector(tangent, {
        container.placement.rotation_x, container.placement.rotation_y,
        container.placement.rotation_z});
    const double tangent_length = length(tangent);
    if (!std::isfinite(tangent_length) || tangent_length <= 1.0e-9) return false;
    const auto normal = scale(tangent, 1.0 / tangent_length);

    auto sketch = zima::sketcher::Sketch::from_serialized(
        profile.sketch_serialized);
    auto x_axis = sketch.resolved_x_axis;
    const auto dot = [](const auto& first, const auto& second) {
        return first.x*second.x + first.y*second.y + first.z*second.z;
    };
    // Reproject only when the plane actually changes. Repeated normalization
    // of an already valid frame changed its serialized doubles each pass,
    // preventing the document regeneration loop from reaching a fixed state.
    if (sketch.resolved_normal != normal ||
        std::abs(dot(x_axis, normal)) > 1e-12 ||
        std::abs(length(x_axis) - 1.0) > 1e-12) {
        x_axis = subtract(x_axis, scale(normal, dot(x_axis, normal)));
        if (length(x_axis) <= 1.0e-9) {
            x_axis = rotated_vector({1.0, 0.0, 0.0}, found->rotation);
            x_axis = rotated_vector(x_axis, path.rotation);
            x_axis = rotated_vector(x_axis, {
                container.placement.rotation_x, container.placement.rotation_y,
                container.placement.rotation_z});
            x_axis = subtract(x_axis, scale(normal, dot(x_axis, normal)));
        }
        if (length(x_axis) <= 1.0e-9) {
            const zima::kernel::Vec3 fallback =
                std::abs(normal.z) < 0.9 ? zima::kernel::Vec3{0,0,1}
                                        : zima::kernel::Vec3{0,1,0};
            x_axis = subtract(fallback, scale(normal, dot(fallback, normal)));
        }
        x_axis = scale(x_axis, 1.0 / length(x_axis));
    }
    const zima::kernel::Vec3 y_axis{
        normal.y*x_axis.z-normal.z*x_axis.y,
        normal.z*x_axis.x-normal.x*x_axis.z,
        normal.x*x_axis.y-normal.y*x_axis.x};

    auto origin = rotated_vector(station->origin, path.rotation);
    origin = {origin.x + path.origin.x, origin.y + path.origin.y,
        origin.z + path.origin.z};
    origin = rotated_vector(origin, {
        container.placement.rotation_x, container.placement.rotation_y,
        container.placement.rotation_z});
    origin = {origin.x + container.placement.x,
        origin.y + container.placement.y,
        origin.z + container.placement.z};
    sketch.id = profile.sketch_id.empty() ? sketch.id : profile.sketch_id;
    profile.sketch_id = sketch.id;
    sketch.owner_container_id = container.id;
    sketch.plane_reference_owner_id = "sweep3d:profile:" + profile.id;
    sketch.resolved_origin = origin;
    sketch.resolved_x_axis = x_axis;
    sketch.resolved_y_axis = y_axis;
    sketch.resolved_normal = normal;
    profile.sketch_serialized = sketch.serialized();
    return true;
}

HistoryContainer PartDocument::create_imported_step_container(
    std::filesystem::path source_path, std::string component_path,
    std::string component_name) {
    if (source_path.empty()) throw std::invalid_argument("STEP source path is empty");
    HistoryContainer container;
    container.id = make_id();
    container.feature_id = make_id();
    container.feature_parent_id = container.id;
    container.container_origin = create_container_origin(container.id);
    container.name = component_name.empty() ? source_path.stem().string()
                                            : std::move(component_name);
    container.feature_kind = FeatureKind::ImportedStep;
    container.imported_step.source_path = path_to_utf8(source_path);
    container.imported_step.component_path = std::move(component_path);
    return container;
}

void PartDocument::validate_body_ownership() const {
    validate_linked_sketch_sources(*this);
    body_history.validate();
    if (body_history.bodies().empty()) return;
    std::map<std::string, PartHistoryKind> expected;
    for (const auto& container : history) expected.emplace(container.id, PartHistoryKind::Feature);
    for (const auto& sketch : sketches)
        if (sketch.owner_container_id.empty()) expected.emplace(sketch.id, PartHistoryKind::Sketch);
    for (const auto& construction : constructions) expected.emplace(construction.id, PartHistoryKind::Construction);
    for (const auto& body : body_history.bodies()) {
        std::set<std::string> preceding;
        for (const auto& entry : body.entries) {
            if(const auto* copy=find_container(entry.id);copy&&copy->feature_kind==FeatureKind::DerivedCopy &&
                !(copy->derived_copy.source_ids.empty() && removed_reference_states.contains(copy->id))) {
                for(const auto& source:copy->derived_copy.source_ids) {
                    if(!preceding.contains(source))
                        throw std::invalid_argument("Every copy source must precede its copy in the same Body.");
                    if(!find_container(source))
                        throw std::invalid_argument("Copy sources must be solid features.");
                }
            }
            preceding.insert(entry.id);
            const auto found = expected.find(entry.id);
            if (found == expected.end() || found->second != entry.kind)
                throw std::invalid_argument("Body history references a missing or mismatched container");
            expected.erase(found);
        }
    }
    if (!expected.empty()) throw std::invalid_argument("Every Part container must belong to a body");
    for(const auto& body:body_history.bodies())if(body.cam) {
        const auto boundary=std::ranges::find(body_history.order(),body.scope.id);
        for(const auto& id:cam_input_sketch_ids(*body.cam)) {
            const auto sketch=std::ranges::find(sketches,id,&zima::sketcher::Sketch::id);
            if(sketch==sketches.end()) {
                if(find_container(id)||body_history.find(id)||body_history.find_boolean(id))
                    throw std::invalid_argument("CAM requires Sketch references.");
                continue; // Missing sources remain repairable in their authored setup.
            }
            const auto* owner=body_owner_for_object(id);
            if(!owner||owner->kind()!=BodyKind::Material||
               std::ranges::find(body_history.order(),owner->scope.id)>=boundary)
                throw std::invalid_argument("CAM Sketches must precede their setup.");
        }
    }
    std::vector<PartHistoryEntry> projection;
    for (const auto& body : body_history.bodies())
        projection.insert(projection.end(), body.entries.begin(), body.entries.end());
    if (projection != history_order)
        throw std::invalid_argument("Part history order must follow its body ownership");
}

void PartDocument::validate_sheet_from_body() const {
    std::set<std::string> owned_rip_sketches;
    for(const auto& conversion:history) {
        if(conversion.feature_kind!=FeatureKind::SheetFromBody)continue;
        const auto& definition=conversion.sheet_from_body;
        if(!definition.boundary_graph.empty()) {
            const auto graph=load_viewer_reference_geometry(nlohmann::json::parse(definition.boundary_graph));
            const auto valid=[&](const auto& reference) {
                return reference.owner_id==conversion.id&&reference.instance_path.empty()&&
                    reference.semantic_key.starts_with("generated:sheet-boundary:");
            };
            if(std::ranges::any_of(graph.triangle_references,[&](const auto& reference){return !valid(reference);})||
                    std::ranges::any_of(graph.edges,[&](const auto& edge){return !valid(edge.reference);})||
                    std::ranges::any_of(graph.points,[&](const auto& point){return !valid(point.reference);})||
                    std::ranges::any_of(graph.axes,[&](const auto& axis){return !valid(axis.reference);}))
                throw std::invalid_argument("Invalid Sheet from Body definition");
        }
        if(definition.source_body_id.empty()||
           !std::isfinite(definition.thickness)||
           definition.thickness<.001||definition.thickness>1000000||
           conversion.combine_mode!=CombineMode::Add||
           conversion.placement!=Placement{})
            throw std::invalid_argument(
                "Invalid Sheet from Body conversion marker");
        const auto* owner=body_owner_for_object(conversion.id);
        if(!owner)throw std::invalid_argument(
            "Sheet from Body must remain in one Body");
        const auto* source_body=body_history.find(definition.source_body_id);
        const bool pending=definition.child_bindings.empty()&&definition.source_face.reference.valid();
        const bool has_bound_children=pending||std::ranges::any_of(definition.child_bindings,
            [](const auto& binding){return !binding.detached;});
        if((!source_body&&has_bound_children)||(source_body&&
                (definition.replaces_body?source_body!=owner:
                    source_body==owner)))
            throw std::invalid_argument(
                "Invalid Sheet from Body source boundary");
        if(!definition.replaces_body&&source_body) {
            const auto& bodies=body_history.order();
            if(std::ranges::find(bodies,source_body->scope.id)>=
                    std::ranges::find(bodies,owner->scope.id))
                throw std::invalid_argument(
                    "Sheet from Body source Body must precede its target Body");
        }
        const auto boundary=std::ranges::find(owner->entries,conversion.id,
            &PartHistoryEntry::id);
        if(boundary==owner->entries.end())throw std::invalid_argument(
            "Sheet from Body is missing from Body history");
        std::set<std::string> generated(definition.generated_features.begin(),
            definition.generated_features.end());
        if(generated.size()!=definition.generated_features.size()||
                (!definition.child_bindings.empty()&&
                 definition.child_bindings.size()!=generated.size()))
            throw std::invalid_argument(
                "Sheet from Body must bind every generated feature once");
        std::set<std::string> bound_features;
        std::set<std::string> regions;
        std::size_t roots{};
        const auto boundary_order=std::ranges::find(history_order,
            conversion.id,&PartHistoryEntry::id);
        const auto before_boundary=[&](const std::string& id) {
            const auto entry=std::ranges::find(history_order,id,
                &PartHistoryEntry::id);
            return boundary_order!=history_order.end()&&
                entry!=history_order.end()&&entry<boundary_order;
        };
        const auto valid_source_owner=[&](const auto& reference,
                bool resolved) {
            if(!reference.valid()||!reference.instance_path.empty())
                return false;
            if(!resolved)return true;
            if(!definition.rip_sketches.empty()&&
                    reference.owner_id=="sheet-from-body:rip-analysis:"+
                        definition.source_body_id)
                return true;
            return body_owner_for_object(reference.owner_id)==source_body&&
                before_boundary(reference.owner_id);
        };
        const auto valid_face_definition=[&](
                const SheetFromBodyFaceBinding& face) {
            const auto& surface=face.last_valid_surface;
            const auto finite=[](kernel::Vec3 value) {
                return std::isfinite(value.x)&&std::isfinite(value.y)&&
                    std::isfinite(value.z);
            };
            return valid_source_owner(face.reference,has_bound_children)&&
                (face.side==1||face.side==-1)&&
                finite(surface.origin)&&finite(surface.axis)&&
                finite(surface.radial)&&
                surface.axis.x*surface.axis.x+
                    surface.axis.y*surface.axis.y+
                    surface.axis.z*surface.axis.z>1e-24&&
                std::isfinite(surface.radius)&&surface.radius>=0&&
                std::isfinite(surface.axial_min)&&
                std::isfinite(surface.axial_max)&&
                (surface.kind==kernel::SurfaceGeometry::Kind::Plane||
                 surface.kind==kernel::SurfaceGeometry::Kind::Cylinder);
        };
        const bool associative=pending||!definition.child_bindings.empty();
        if(associative) {
            if(!valid_face_definition(definition.source_face))
                throw std::invalid_argument(
                    "Invalid Sheet from Body root source face");
            std::set<std::tuple<std::string,std::string,std::string>>
                included_face_ids;
            for(const auto& face:definition.included_faces)
                if(!valid_face_definition(face)||
                        !included_face_ids.emplace(face.reference.owner_id,
                            face.reference.semantic_key,
                            face.reference.instance_path).second||
                        face.reference==definition.source_face.reference)
                    throw std::invalid_argument(
                        "Invalid Sheet from Body included source face");
            std::set<std::string> rip_ids;
            for(const auto& id:definition.rip_sketches) {
                const auto sketch=std::ranges::find(sketches,id,
                    &sketcher::Sketch::id);
                const auto* sketch_owner=sketch==sketches.end()?nullptr:
                    body_owner_for_object(sketch->owner_container_id);
                const auto* sketch_feature=sketch==sketches.end()?nullptr:find_container(sketch->owner_container_id);
                const bool owned=has_bound_children&&sketch_owner==owner&&sketch_feature&&
                    (sketch_feature->feature_kind==FeatureKind::Sketch||
                     (sketch_feature->feature_kind==FeatureKind::Feature&&sketch_feature->feature.type==FeatureType::Sketch));
                if(id.empty()||!rip_ids.insert(id).second||
                        (owned&&!owned_rip_sketches.insert(id).second)||
                        (has_bound_children&&(sketch==sketches.end()||sketch->suppressed||
                         (sketch_owner!=source_body&&sketch_owner!=owner)||
                         !before_boundary(sketch->owner_container_id))))
                    throw std::invalid_argument(
                        "Invalid Sheet from Body RIP Sketch reference");
            }
        } else if(definition.source_face.reference.valid()||
                !definition.included_faces.empty()||
                !definition.rip_sketches.empty()) {
            throw std::invalid_argument(
                "A non-associative Sheet from Body marker cannot own source bindings");
        }
        for(const auto& binding:definition.child_bindings) {
            if(binding.feature_id.empty()||binding.region_id.empty()||
                    !generated.contains(binding.feature_id)||
                    !bound_features.insert(binding.feature_id).second||
                    !regions.insert(binding.region_id).second||
                    binding.faces.empty())
                throw std::invalid_argument(
                    "Invalid Sheet from Body child binding");
            const auto* child=find_container(binding.feature_id);
            if(!child||body_owner_for_object(child->id)!=owner||
                    (binding.bend?child->feature_kind!=FeatureKind::Bend:
                        child->feature_kind!=FeatureKind::Flat))
                throw std::invalid_argument(
                    "Sheet from Body child kind or ownership is invalid: "+
                    binding.feature_id+" expected "+
                    (binding.bend?"Bend":"Flat")+" actual "+
                    (child?std::to_string(static_cast<int>(
                        child->feature_kind)):"missing"));
            if(binding.bend&&child->bend.conversion_base_extensions.has_value()==binding.detached)
                throw std::invalid_argument("Sheet from Body Bend correction basis is missing or inconsistent.");
            const auto child_entry=std::ranges::find(owner->entries,
                child->id,&PartHistoryEntry::id);
            if(child_entry==owner->entries.end()||child_entry<=boundary)
                throw std::invalid_argument(
                    "Sheet from Body child must follow its conversion");
            if(!binding.detached&&!binding.parent_feature_id.empty()) {
                const auto parent=std::ranges::find(owner->entries,binding.parent_feature_id,&PartHistoryEntry::id);
                if(parent==owner->entries.end()||parent<=boundary||parent>=child_entry||
                        !generated.contains(binding.parent_feature_id))
                    throw std::invalid_argument("Invalid Sheet from Body child binding");
            }
            if(!definition.boundary_graph.empty()&&!binding.detached&&!binding.root&&
                    (binding.parent_feature_id.empty()||binding.ordinary_attachment.size()!=3))
                throw std::invalid_argument("Invalid Sheet from Body child binding");
            if(binding.root)++roots;
            std::set<std::tuple<std::string,std::string,std::string,
                int,int,double,double,double,double,double,double,double,
                double,double,double,double,double,bool>> faces;
            for(const auto& face:binding.faces) {
                const auto& surface=face.last_valid_surface;
                const auto finite=[](kernel::Vec3 value) {
                    return std::isfinite(value.x)&&std::isfinite(value.y)&&
                        std::isfinite(value.z);
                };
                if(!valid_source_owner(face.reference,
                        binding.references_valid&&!binding.detached)||
                        (face.side!=1&&face.side!=-1)||
                        !finite(surface.origin)||!finite(surface.axis)||
                        !finite(surface.radial)||
                        surface.axis.x*surface.axis.x+
                            surface.axis.y*surface.axis.y+
                            surface.axis.z*surface.axis.z<=1e-24||
                        !std::isfinite(surface.radius)||surface.radius<0||
                        !std::isfinite(surface.axial_min)||
                        !std::isfinite(surface.axial_max)||
                        (surface.kind!=kernel::SurfaceGeometry::Kind::Plane&&
                         surface.kind!=
                            kernel::SurfaceGeometry::Kind::Cylinder)||
                        !faces.emplace(face.reference.owner_id,
                            face.reference.semantic_key,
                            face.reference.instance_path,
                            static_cast<int>(face.role),
                            static_cast<int>(surface.kind),
                            surface.origin.x,surface.origin.y,
                            surface.origin.z,surface.axis.x,surface.axis.y,
                            surface.axis.z,surface.radial.x,
                            surface.radial.y,surface.radial.z,
                            surface.radius,surface.axial_min,
                            surface.axial_max,
                            surface.reversed).second)
                    throw std::invalid_argument(
                        "Invalid Sheet from Body source face binding");
            }
            std::set<std::tuple<std::string,std::string,std::string>> edges;
            for(const auto& edge:binding.edges) {
                if(!valid_source_owner(edge.reference,
                        binding.references_valid&&!binding.detached)||
                        (edge.direction!=1&&edge.direction!=-1)||
                        !edges.emplace(edge.reference.owner_id,
                            edge.reference.semantic_key,
                            edge.reference.instance_path).second)
                    throw std::invalid_argument(
                        "Invalid Sheet from Body source edge binding");
                for(const auto point:edge.last_valid_endpoints)
                    if(!std::isfinite(point.x)||!std::isfinite(point.y)||
                            !std::isfinite(point.z))
                        throw std::invalid_argument(
                            "Invalid Sheet from Body source edge position");
            }
        }
        if(!definition.child_bindings.empty()&&
                (roots<1||
                 (definition.rip_sketches.empty()&&roots!=1)||
                 !definition.child_bindings.front().root||
                 definition.child_bindings.front().feature_id!=
                    definition.generated_features.front()))
            throw std::invalid_argument(
                "Sheet from Body must retain its root source regions");
    }
}

void PartDocument::validate_sheet_profiles() const {
    std::map<std::string,std::vector<const HistoryContainer*>> children;
    for(const auto& feature:history) {
        const auto& binding=feature.sheet_profile_binding;
        if(binding.parent_id.empty()) {
            if(!binding.curve_id.empty()||binding.reversed||binding.width)
                throw std::invalid_argument(
                    "Incomplete Sheet Profile child binding");
            continue;
        }
        const auto* parent=find_container(binding.parent_id);
        if(!parent||parent->feature_kind!=FeatureKind::SheetProfile||
           binding.curve_id.empty()||
           (feature.feature_kind!=FeatureKind::Flat&&
            feature.feature_kind!=FeatureKind::Bend))
            throw std::invalid_argument("Invalid Sheet Profile child binding");
        if(body_owner_for_object(parent->id)!=body_owner_for_object(feature.id))
            throw std::invalid_argument(
                "Sheet Profile children must remain in the owning Body");
        if(binding.width) {
            auto definition=parent->sheet_profile;
            definition.width=*binding.width;
            validate_sheet_profile_width(definition);
        }
        children[parent->id].push_back(&feature);
    }
    for(const auto& profile:history) {
        if(profile.feature_kind!=FeatureKind::SheetProfile)continue;
        const auto source=std::ranges::find(sketches,
            profile.sheet_profile.sketch_id,&zima::sketcher::Sketch::id);
        if(source==sketches.end()||source->owner_container_id!=profile.id)
            throw std::invalid_argument(
                "Sheet Profile must own its driving Sketch");
        const auto route=sheet_profile_route(
            *source,profile.sheet_profile.start_point_id);
        const auto bound=children.find(profile.id);
        if(bound==children.end()||bound->second.size()!=route.spans.size())
            throw std::invalid_argument(
                "Sheet Profile must own one feature for every path span");
        std::map<std::string,const HistoryContainer*> by_curve;
        for(const auto* child:bound->second)
            if(!by_curve.emplace(child->sheet_profile_binding.curve_id,child).second)
                throw std::invalid_argument(
                    "Sheet Profile path span has more than one child");
        std::string first_feature;
        for(const auto& span:route.spans) {
            const auto child=by_curve.find(span.curve_id);
            if(child==by_curve.end()||
               (span.kind==SheetProfileSpanKind::Flat&&
                    child->second->feature_kind!=FeatureKind::Flat)||
               (span.kind==SheetProfileSpanKind::Bend&&
                    child->second->feature_kind!=FeatureKind::Bend)||
               child->second->sheet_profile_binding.reversed!=span.reversed)
                throw std::invalid_argument(
                    "Sheet Profile child does not match its path span");
            if(first_feature.empty())first_feature=child->second->id;
        }
        if(first_feature.empty()||
           profile.sheet_profile.master_feature_id!=first_feature)
            throw std::invalid_argument(
                "Sheet Profile width must be driven by its first feature");
        const auto parent_order=std::ranges::find(history_order,profile.id,
            &PartHistoryEntry::id);
        if(parent_order==history_order.end())
            throw std::invalid_argument(
                "Sheet Profile is missing from Part history");
        // The parent and its ordinary executable children are one atomic
        // history group. Logical route order is stored by curve identity and
        // presented below the Profile in the Tree.
        std::set<std::string> remaining;
        for(const auto& [curve,child]:by_curve)remaining.insert(child->id);
        auto row=std::next(parent_order);
        while(row!=history_order.end()&&remaining.erase(row->id))++row;
        if(!remaining.empty())
            throw std::invalid_argument(
                "Sheet Profile children must remain one history group");
        const auto* owner=body_owner_for_object(profile.id);
        if(!owner)throw std::invalid_argument(
            "Sheet Profile must remain in one Body");
        const auto body_parent=std::ranges::find(owner->entries,profile.id,
            &PartHistoryEntry::id);
        if(body_parent==owner->entries.end())throw std::invalid_argument(
            "Sheet Profile is missing from Body history");
        const auto begin=static_cast<std::size_t>(
            body_parent-owner->entries.begin());
        const auto end=begin+1+route.spans.size();
        if(owner->cursor>begin&&owner->cursor<end)
            throw std::invalid_argument(
                "History insertion cannot split a Sheet Profile");
    }
}

const SheetFromBodyChildBinding*
PartDocument::sheet_from_body_binding_for_child(const std::string& id,
        const HistoryContainer** parent) const {
    if(parent)*parent=nullptr;
    for(const auto& candidate:history) {
        if(candidate.feature_kind!=FeatureKind::SheetFromBody)continue;
        const auto binding=std::ranges::find(
            candidate.sheet_from_body.child_bindings,id,
            &SheetFromBodyChildBinding::feature_id);
        if(binding==candidate.sheet_from_body.child_bindings.end()||
                binding->detached)
            continue;
        if(parent)*parent=&candidate;
        return &*binding;
    }
    return nullptr;
}

bool PartDocument::sheet_from_body_child_bound(
        const std::string& id) const {
    return sheet_from_body_binding_for_child(id)!=nullptr;
}

void PartDocument::erase_history_object(const std::string& id) {
    if (id.empty()) throw std::invalid_argument("Cannot delete an empty object ID");
    const auto erase_owned_textures=[](PartDocument& document,const std::set<std::string>& removed){
        std::set<std::string> symbols;
        for(const auto& feature:document.history)
            if(removed.contains(feature.id)&&feature.feature_kind==FeatureKind::MechKeyway){
                if(!feature.mech_keyway.walls_symbol_id.empty())symbols.insert(feature.mech_keyway.walls_symbol_id);
                if(!feature.mech_keyway.floor_symbol_id.empty())symbols.insert(feature.mech_keyway.floor_symbol_id);
            }
        std::erase_if(document.symbol_annotations,[&](const auto& value){return symbols.contains(value.symbol.id);});
    };
    if(body_history.find(id)||body_history.find_boolean(id)) {
        auto next=*this;
        std::set<std::string> removed{id};
        if(const auto* body=next.body_history.find(id))
            for(const auto& entry:body->entries)removed.insert(entry.id);
        auto graph=next.body_history;
        graph.erase_step(id);
        erase_owned_textures(next,removed);
        std::erase_if(next.history,[&](const auto& entry){return removed.contains(entry.id);});
        std::erase_if(next.constructions,[&](const auto& entry){return removed.contains(entry.id);});
        std::erase_if(next.sketches,[&](const auto& sketch){return removed.contains(sketch.id)||removed.contains(sketch.owner_container_id);});
        next.set_body_history(std::move(graph));
        *this=std::move(next);
        return;
    }
    auto next = *this;
    std::set<std::string> removed{id};
    if(const auto* selected=next.find_container(id)) {
        if(!selected->mechanics_binding().parent_id.empty())
            throw std::invalid_argument("Decompose the MECH feature before editing its children");
        if(is_mechanics_compound(selected->feature_kind))
            for(const auto& feature:next.history)
                if(feature.mechanics_binding().parent_id==selected->id)removed.insert(feature.id);
        if(!selected->sheet_profile_binding.parent_id.empty())
            throw std::invalid_argument(
                "Edit or delete this generated feature through its parent Profile.");
        if(selected->feature_kind==FeatureKind::SheetProfile)
            for(const auto& feature:next.history)
                if(feature.sheet_profile_binding.parent_id==selected->id)
                    removed.insert(feature.id);
    }
    for(auto& conversion:next.history) {
        if(conversion.feature_kind!=FeatureKind::SheetFromBody)continue;
        auto& definition=conversion.sheet_from_body;
        const auto binding=std::ranges::find(definition.child_bindings,id,
            &SheetFromBodyChildBinding::feature_id);
        if(binding!=definition.child_bindings.end()) {
            definition.child_bindings.erase(binding);
            std::erase(definition.generated_features,id);
            // Deleting the material root deliberately leaves the conversion
            // boundary active. It continues to exclude the source solid and
            // therefore publishes the established empty-material state.
            if(definition.child_bindings.empty()) {
                definition.source_face={};
                definition.included_faces.clear();
                definition.rip_sketches.clear();
            } else if(
                    std::ranges::none_of(definition.child_bindings,
                        &SheetFromBodyChildBinding::root))
                definition.child_bindings.front().root=true;
            continue;
        }
        for(auto& source:definition.child_bindings) {
            const bool lost_face=std::ranges::any_of(source.faces,
                [&](const auto& face) {
                    return removed.contains(face.reference.owner_id);
                });
            const bool lost_edge=std::ranges::any_of(source.edges,
                [&](const auto& edge) {
                    return removed.contains(edge.reference.owner_id);
                });
            if(lost_face||lost_edge)source.references_valid=false;
        }
    }
    erase_owned_textures(next,removed);
    std::erase_if(next.history, [&](const auto& entry) { return removed.contains(entry.id); });
    std::erase_if(next.constructions, [&](const auto& entry) { return removed.contains(entry.id); });
    std::erase_if(next.sketches, [&](const auto& sketch) {
        return removed.contains(sketch.id) || removed.contains(sketch.owner_container_id);
    });
    if (const auto* owner = next.body_history.owner(id)) {
        auto body = *owner;
        const auto old_entries=body.entries;
        std::erase_if(body.entries,[&](const auto& value) {
            return removed.contains(value.id);
        });
        const auto removed_before=std::ranges::count_if(
            old_entries.begin(),old_entries.begin()+
                static_cast<std::ptrdiff_t>(body.cursor),
            [&](const auto& value){return removed.contains(value.id);});
        body.cursor-=std::min(body.cursor,
            static_cast<std::size_t>(removed_before));
        auto graph = next.body_history;
        graph.update_body(std::move(body));
        next.set_body_history(std::move(graph));
    } else {
        const auto cursor = next.effective_history_cursor();
        const auto entry = std::ranges::find_if(next.history_order,
            [&](const auto& value) { return value.id == id; });
        const auto index = static_cast<std::size_t>(entry - next.history_order.begin());
        std::erase_if(next.history_order, [&](const auto& value) { return value.id == id; });
        next.set_history_cursor(cursor - (index < cursor ? 1U : 0U));
        next.validate_body_ownership();
    }
    *this = std::move(next);
}

void PartDocument::synchronize_derived_copy_sources() {
    for(auto& feature:history)if(feature.feature_kind==FeatureKind::DerivedCopy) {
        std::vector<const HistoryContainer*> sources;
        for(const auto& id:feature.derived_copy.source_ids)
            if(const auto* source=find_container(id))sources.push_back(source);
        if(sources.size()!=feature.derived_copy.source_ids.size()) {
            if(removed_reference_states.contains(feature.id))continue;
            throw std::runtime_error("Copy source feature is missing.");
        }
        feature.derived_copy.subtract_source=!sources.empty()&&
            std::ranges::all_of(sources,[](const auto* source) {
                return source->combine_mode==CombineMode::Subtract;
            });
        feature.combine_mode=feature.derived_copy.subtract_source?
            CombineMode::Subtract:CombineMode::Add;
    }
    const auto bodies=body_history.bodies();
    for(auto body:bodies)if(body.derived_copy) {
        const auto* source=body.derived_copy->source_ids.size()==1?
            find_container(body.derived_copy->source_ids.front()):nullptr;
        const bool subtract=source&&source->combine_mode==CombineMode::Subtract;
        if(body.derived_copy->subtract_source!=subtract) {
            body.derived_copy->subtract_source=subtract;body_history.update_body(std::move(body));
        }
    }
}

void PartDocument::set_body_history(BodyHistoryGraph graph) {
    auto next = *this;
    next.body_history = std::move(graph);
    next.synchronize_derived_copy_sources();
    next.history_order.clear();
    for (const auto& body : next.body_history.bodies())
        next.history_order.insert(next.history_order.end(), body.entries.begin(), body.entries.end());
    next.history_cursor = next.history_order.size();
    next.validate_body_ownership();
    *this = std::move(next);
}

HistoryContainer* PartDocument::find_container(const std::string& id) {
    const auto found = std::find_if(history.begin(), history.end(),
        [&](const HistoryContainer& container) { return container.id == id; });
    return found == history.end() ? nullptr : &*found;
}

std::size_t PartDocument::effective_history_cursor() const {
    if (const auto* active = body_history.find(body_history.active_body_id())) {
        std::size_t offset{};
        for (const auto& body : body_history.bodies()) {
            if (body.scope.id == active->scope.id) return offset + body.cursor;
            offset += body.entries.size();
        }
    }
    return std::min(history_cursor, history_order.size());
}

std::size_t PartDocument::body_operation_count_at_history_cursor() const {
    if (history_order.empty()) {
        return static_cast<std::size_t>(std::count_if(history.begin(),
            history.end(), [](const auto& container) {
                return container.feature_kind != FeatureKind::Sketch &&
                    container.feature_kind != FeatureKind::SheetProfile &&
                    !is_mechanics_compound(container.feature_kind);
            }));
    }
    std::size_t count{};
    const auto cursor = effective_history_cursor();
    for (std::size_t index = 0; index < cursor; ++index) {
        const auto& entry = history_order[index];
        if (entry.kind != PartHistoryKind::Feature) continue;
        const auto* container = find_container(entry.id);
        if (container != nullptr &&
            container->feature_kind != FeatureKind::Sketch &&
            container->feature_kind != FeatureKind::SheetProfile &&
            !is_mechanics_compound(container->feature_kind)) {
            ++count;
        }
    }
    return count;
}

void PartDocument::set_history_cursor(std::size_t cursor) {
    if (const auto* active = body_history.find(body_history.active_body_id())) {
        std::size_t offset{};
        for (const auto& body : body_history.bodies()) {
            if (body.scope.id == active->scope.id) break;
            offset += body.entries.size();
        }
        if (cursor < offset || cursor > offset + active->entries.size())
            throw std::invalid_argument("History cursor must remain in the active body");
        body_history.set_history_cursor(active->scope.id, cursor - offset);
    }
    history_cursor = std::min(cursor, history_order.size());
}

void PartDocument::insert_history_entry(PartHistoryKind kind, std::string id) {
    if (!body_history.bodies().empty()) {
        auto graph = body_history;
        graph.insert({kind, id});
        std::vector<PartHistoryEntry> order;
        for (const auto& body : graph.bodies())
            order.insert(order.end(), body.entries.begin(), body.entries.end());
        body_history = std::move(graph);
        history_order = std::move(order);
        history_cursor = effective_history_cursor();
        return;
    }
    const auto cursor = effective_history_cursor();
    history_order.insert(history_order.begin() + static_cast<std::ptrdiff_t>(cursor),
        PartHistoryEntry{kind, std::move(id)});
    history_cursor = cursor + 1;
}

const HistoryContainer* PartDocument::find_container(const std::string& id) const {
    const auto found = std::find_if(history.begin(), history.end(),
        [&](const HistoryContainer& container) { return container.id == id; });
    return found == history.end() ? nullptr : &*found;
}

std::string PartDocument::next_numbered_name(
    std::string_view prefix, std::string_view excluded_id) const {
    const auto has_number = [&](const std::string& name, std::size_t number) {
        if (!name.starts_with(prefix) || name.size() <= prefix.size() + 1 ||
            name[prefix.size()] != ' ') return false;
        const auto suffix = std::string_view(name).substr(prefix.size() + 1);
        std::size_t parsed{};
        const auto [end, error] = std::from_chars(
            suffix.data(), suffix.data() + suffix.size(), parsed);
        return error == std::errc{} && end == suffix.data() + suffix.size() &&
            parsed == number;
    };
    const auto used = [&](const std::string& candidate, std::size_t number) {
        return std::ranges::any_of(history, [&](const auto& item) {
                   return item.id != excluded_id &&
                       (item.name == candidate || has_number(item.name, number));
               }) ||
            std::ranges::any_of(constructions, [&](const auto& item) {
                return item.id != excluded_id &&
                    (item.name == candidate || has_number(item.name, number));
            }) ||
            std::ranges::any_of(body_history.bodies(), [&](const auto& item) {
                return item.scope.id != excluded_id &&
                    (item.name == candidate || has_number(item.name, number));
            }) ||
            std::ranges::any_of(body_history.booleans(), [&](const auto& item) {
                return item.id != excluded_id &&
                    (item.name == candidate || has_number(item.name, number));
            });
    };
    for (std::size_t number = 1;; ++number) {
        auto suffix = std::to_string(number);
        if (suffix.size() < 2) suffix.insert(0, 2 - suffix.size(), '0');
        auto candidate = std::string(prefix) + " " + suffix;
        if (!used(candidate, number)) return candidate;
    }
}

std::optional<std::size_t> PartDocument::history_index(
    const std::string& id) const {
    const auto found = std::find_if(history.begin(), history.end(),
        [&](const HistoryContainer& container) { return container.id == id; });
    if (found == history.end()) return std::nullopt;
    return static_cast<std::size_t>(std::distance(history.begin(), found));
}

namespace {
ExtrusionParameters::EndTarget resolved_extrusion_end_target(const PartDocument& part,
    const HistoryContainer& container,const ExtrusionParameters::EndTarget& target,bool external_snapshot,bool allow_point,
    bool* native_point) {
    if(native_point)*native_point=false;
    if(target.kind==EndTargetKind::Point&&!allow_point)throw std::runtime_error("Extrusion end references require a plane or an original face.");
    if(!target.reference.valid())throw std::runtime_error("Extrusion end reference is missing.");
    if(target.kind==EndTargetKind::Point) {
        if(target.external_source) {
            // The workspace refreshes this exact, identity-bearing source
            // packet on explicit regeneration. It is already in Part space;
            // apply the owning Body frame just as for external planar limits.
            auto geometry=part.construction_reference_geometry_for(container.id,
                target.external_source->source_face->mesh.original_references);
            const auto resolved=resolve_profile_target(target,geometry);
            if(!resolved)throw std::runtime_error("Extrusion end reference is missing.");
            return *resolved;
        }
        auto geometry=part.sketch_placement_reference_geometry(container.id);
        append_reference_geometry(geometry,part.origin_viewer_mesh().original_references);
        append_reference_geometry(geometry,part.body_origin_reference_geometry());
        append_reference_geometry(geometry,part.history_origin_reference_geometry_before(container.id));
        append_reference_geometry(geometry,part.construction_viewer_mesh().original_references);
        geometry=part.construction_reference_geometry_for(container.id,std::move(geometry));
        const auto resolved=resolve_profile_target(target,geometry);
        if(resolved)return *resolved;
        // A material vertex is resolved by the kernel from its current original
        // operand, after preceding operations have been evaluated. The saved
        // position remains display/repair data and must not define that cap.
        if(target.reference.instance_path.empty()&&part.find_container(target.reference.owner_id)) {
            if(native_point)*native_point=true;
            return target;
        }
        throw std::runtime_error("Extrusion end reference is missing.");
    }
    if(!profile_target_is_datum(target.reference) || (external_snapshot && !target.reference.instance_path.empty()))return target;
    auto geometry=part.origin_viewer_mesh().original_references;
    append_reference_geometry(geometry,part.body_origin_reference_geometry());
    append_reference_geometry(geometry,part.history_origin_reference_geometry_before(container.id));
    append_reference_geometry(geometry,part.construction_viewer_mesh().original_references);
    geometry=part.construction_reference_geometry_for(container.id,std::move(geometry));
    const auto resolved=resolve_profile_target(target,geometry);
    if(!resolved)throw std::runtime_error("Extrusion end reference is missing.");
    return *resolved;
}

zima::kernel::Sweep3DRequest twisted_sheet_request(
        const HistoryContainer& container, double tolerance) {
    const auto& p = container.twisted_sheet;
    const double width_sign=p.sheet_attachment&&container.placement.references.size()>=3&&
        container.placement.references[2].flip?-1.0:1.0;
    require_positive(p.width, "Twisted sheet width");
    require_positive(p.length, "Twisted sheet length");
    require_positive(p.thickness, "Twisted sheet thickness");
    if (!std::isfinite(p.angle_degrees) || p.angle_degrees <= 0.0 ||
        p.angle_degrees > 36000.0)
        throw std::invalid_argument("Twisted sheet angle must be between 0 and 36000 degrees.");

    zima::kernel::Sweep3DRequest request;
    request.linear_tolerance = tolerance;
    request.separate_segments = false;
    request.smooth_loft = true;
    const double signed_angle = (p.reverse ? -1.0 : 1.0) *
        p.angle_degrees * std::numbers::pi / 180.0;
    const double across_center=p.sheet_attachment?p.width/2.0:0.0;
    const double through_center=p.sheet_attachment?p.thickness/2.0:0.0;
    // A fixed angular ceiling keeps the approximation identities stable for
    // ordinary parameter edits.  It also limits the chord deviation of a
    // 100 mm strip to about 0.05 mm without asking OCCT to solve one large
    // highly twisted ruled face.
    const int stations = std::clamp(
        static_cast<int>(std::ceil(std::abs(p.angle_degrees) / 5.0)), 1, 720);
    const zima::kernel::Vec3 translation{container.placement.x,
        container.placement.y, container.placement.z};
    const zima::kernel::Vec3 rotation{container.placement.rotation_x,
        container.placement.rotation_y, container.placement.rotation_z};
    const auto world = [&](zima::kernel::Vec3 point) {
        point = rotated_vector(point, rotation);
        return zima::kernel::Vec3{point.x + translation.x,
            point.y + translation.y, point.z + translation.z};
    };
    const auto station_id = [&](int index) {
        if (index == 0) return std::string("twist:path:start");
        if (index == stations) return std::string("twist:path:end");
        // Every transient approximation station belongs to the same authored
        // interior material region. Never turn a sample index into persistent
        // topology identity.
        return std::string("twist:path:interior");
    };
    for (int index = 0; index <= stations; ++index) {
        const double fraction = static_cast<double>(index) / stations;
        const double angle = signed_angle *
            zima::kernel::sheet_material::twist_progress(fraction);
        const double c = std::cos(angle), s = std::sin(angle);
        const auto point = [&](double across, double through) {
            across-=across_center;through-=through_center;
            const double twisted_across=across*c-through*s;
            const double twisted_through=across*s+through*c;
            return world(p.sheet_attachment
                ? zima::kernel::Vec3{p.attachment_material_side*(-through_center-twisted_through),
                    width_sign*(across_center+twisted_across),p.length*fraction}
                : zima::kernel::Vec3{across_center+twisted_across,
                    through_center+twisted_through,p.length*fraction});
        };
        const auto center = world(p.sheet_attachment
            ? zima::kernel::Vec3{-p.attachment_material_side*through_center,width_sign*across_center,p.length*fraction}
            : zima::kernel::Vec3{across_center,through_center,p.length*fraction});
        const auto point_id = station_id(index);
        request.path_points.push_back(center);
        request.path_point_ids.push_back(point_id);
        if (index > 0 && index < stations)
            request.canonical_station_ids.insert(point_id);

        zima::kernel::Sweep3DRequest::Section section;
        section.profile_id = "twist:profile";
        section.point_id = point_id;
        section.point_index = static_cast<std::size_t>(index);
        section.profile_normal = rotated_vector({0.0, 0.0, 1.0}, rotation);
        section.profile.region_id = "twist:region";
        section.profile.outer_boundary_id = "twist:boundary";
        section.profile.outer_edge_source_ids = {
            "twist:outer:from:width", "twist:thickness:from:right",
            "twist:inner:from:width", "twist:thickness:from:left"};
        section.profile.outer_vertex_source_ids = {
            "twist:point:left:outer", "twist:point:right:outer",
            "twist:point:right:inner", "twist:point:left:inner"};
        section.profile.outer_profile =
            zima::kernel::ExtrusionRequest::PolygonProfile{{
                point(p.sheet_attachment?0:-p.width/2,
                    p.sheet_attachment?p.thickness:p.thickness/2),
                point(p.sheet_attachment?p.width:p.width/2,
                    p.sheet_attachment?p.thickness:p.thickness/2),
                point(p.sheet_attachment?p.width:p.width/2,
                    p.sheet_attachment?0:-p.thickness/2),
                point(p.sheet_attachment?0:-p.width/2,
                    p.sheet_attachment?0:-p.thickness/2)}};
        request.sections.push_back(std::move(section));
        if (index < stations) {
            const double next_fraction=static_cast<double>(index+1)/stations;
            const auto next_center=world(p.sheet_attachment
                ?zima::kernel::Vec3{-p.attachment_material_side*through_center,width_sign*across_center,p.length*next_fraction}
                :zima::kernel::Vec3{across_center,through_center,p.length*next_fraction});
            request.path_segments.push_back({
                "twist:path:span", center,next_center});
        }
    }
    return request;
}
}

#include "projection.inc"
#include "wrapping.inc"

std::vector<zima::kernel::HistoryOperation> PartDocument::kernel_operations(
    bool allow_persisted_external_target, bool recover_errors) const {
    std::vector<zima::kernel::HistoryOperation> operations;
    operations.reserve(history.size());
    std::map<std::string,std::size_t> sheet_carriers;
    const double boolean_tolerance = std::max(1.0e-7,
        precision_value(document_precision, "linear_tolerance", 0.001));
    const double mesh_deflection = precision_value(document_precision, "mesh_deflection", 0.1);
    if (mesh_deflection <= 0)
        throw std::invalid_argument("Odchylka triangulace musí být kladná");
    std::vector<const HistoryContainer*> ordered_history;
    ordered_history.reserve(history.size());
    if (history_order.empty()) {
        for (const auto& container : history) {
            ordered_history.push_back(&container);
        }
    } else {
        for (const auto& entry : history_order) {
            if (entry.kind != PartHistoryKind::Feature) continue;
            if (const auto* container = find_container(entry.id)) {
                ordered_history.push_back(container);
            }
        }
    }
    for (const auto* ordered_container : ordered_history) {
        if(!operations.empty()&&operations.back().sheet_material)
            sheet_carriers.emplace(operations.back().owner_id,operations.size()-1);
        const auto& container = *ordered_container;
        if (container.feature_kind == FeatureKind::Sketch ||
            container.feature_kind == FeatureKind::SheetProfile ||
            is_mechanics_compound(container.feature_kind)) continue;
        if (container.feature_kind == FeatureKind::SheetFromBody) {
            kernel::FeatureGroupRequest marker;
            marker.allow_empty = true;
            operations.push_back({container.id, std::move(marker),
                kernel::BooleanOperation::Add, container.suppressed,
                boolean_tolerance, mesh_deflection});
            operations.back().replaces_body =
                container.sheet_from_body.replaces_body;
            if(container.sheet_from_body.child_bindings.empty()&&
                    container.sheet_from_body.source_face.reference.valid()) {
                operations.back().input_error="Sheet from Body is unresolved. Edit its references or regenerate.";
                operations.back().replaces_body=false;
            }
            continue;
        }
        const bool retained_frame_geometry=
            !container.suppressed&&
            (removed_reference_states.contains(container.id)||
             (!container.placement.references.empty()&&
              !container.placement.reference_valid));
        if(removed_reference_states.contains(container.id)&&
                (container.feature_kind==FeatureKind::Fillet||
                    container.feature_kind==FeatureKind::Chamfer)) {
            zima::kernel::HistoryOperation failed{container.id,
                zima::kernel::FeatureGroupRequest{},
                zima::kernel::BooleanOperation::Add,false,
                boolean_tolerance,mesh_deflection};
            failed.input_error=
                "A source reference was deleted. Select replacement references in Properties.";
            operations.push_back(std::move(failed));continue;
        }
        if(!container.suppressed)if(const auto error=reference_errors.find(container.id);error!=reference_errors.end()) {
            zima::kernel::HistoryOperation failed{container.id,zima::kernel::FeatureGroupRequest{},
                zima::kernel::BooleanOperation::Add,false,boolean_tolerance,mesh_deflection};
            failed.input_error=error->second;operations.push_back(std::move(failed));continue;
        }
        if(container.feature_kind==FeatureKind::Bend&&retained_frame_geometry) {
            kernel::HistoryOperation failed{container.id,kernel::FeatureGroupRequest{},
                kernel::BooleanOperation::Add,false,boolean_tolerance,mesh_deflection};
            failed.input_error="Bend placement references cannot be resolved.";
            operations.push_back(std::move(failed));continue;
        }
        try {
            if(!container.suppressed&&
                    !retained_frame_geometry&&
                    !container.placement.references.empty()&&
                    !container.placement.reference_valid)
                throw std::runtime_error(
                    "Navržené reference umístění prvku nelze vyřešit.");
        if(container.is_surface_result() && container.combine_mode==CombineMode::Subtract)
            throw std::runtime_error("A surface cannot subtract material.");
        if(container.feature_kind==FeatureKind::BoundarySurface) {
            require_default_sketch_feature_placement(container.placement);
            operations.push_back({container.id,boundary_surface_request(*this,container),
                kernel::BooleanOperation::Add,container.suppressed,boolean_tolerance,mesh_deflection});
            continue;
        }
        if(container.feature_kind==FeatureKind::SurfaceTrim) {
            require_default_sketch_feature_placement(container.placement);
            operations.push_back({container.id,surface_trim_request(*this,container),
                kernel::BooleanOperation::Add,container.suppressed,boolean_tolerance,mesh_deflection});continue;
        }
        if(container.feature_kind==FeatureKind::SurfaceIntersection) {
            require_default_sketch_feature_placement(container.placement);
            operations.push_back({container.id,surface_intersection_request(*this,container),
                kernel::BooleanOperation::Add,container.suppressed,boolean_tolerance,mesh_deflection});continue;
        }
        if(container.feature_kind==FeatureKind::SheetForm) {
            auto operation=sheet_form_operation(*this,container);
            operation.boolean_tolerance=boolean_tolerance;operation.mesh_deflection=mesh_deflection;
            operations.push_back(std::move(operation));continue;
        }
        if(container.feature_kind==FeatureKind::SurfaceThicken) {
            require_default_sketch_feature_placement(container.placement);
            operations.push_back({container.id,surface_thicken_request(*this,container),
                kernel::BooleanOperation::Add,container.suppressed,boolean_tolerance,mesh_deflection});continue;
        }
        if(container.feature_kind==FeatureKind::SurfaceSewing) {
            require_default_sketch_feature_placement(container.placement);
            operations.push_back({container.id,surface_sewing_request(*this,container),
                kernel::BooleanOperation::Add,container.suppressed,boolean_tolerance,mesh_deflection});
            continue;
        }
        if(container.feature_kind==FeatureKind::Loft) {
            operations.push_back({container.id,loft_request(*this,container),
                container.combine_mode==CombineMode::Subtract?kernel::BooleanOperation::Subtract:kernel::BooleanOperation::Add,
                container.suppressed,boolean_tolerance,mesh_deflection});
            continue;
        }
        if(container.feature_kind==FeatureKind::GeneralSurface) {
            operations.push_back({container.id,general_surface_request(*this,container),
                kernel::BooleanOperation::Add,container.suppressed,boolean_tolerance,mesh_deflection});
            continue;
        }
        if(container.feature_kind==FeatureKind::SheetTransition) {
            auto operation=sheet_transition_operation(*this,container);
            // Preserve the transition's tighter joining budget at its small
            // converging trims instead of using the broader document tolerance.
            operation.boolean_tolerance=std::min(boolean_tolerance,operation.boolean_tolerance);operation.mesh_deflection=mesh_deflection;
            operations.push_back(std::move(operation));continue;
        }
        const auto profile_id = container.feature_kind == FeatureKind::Feature
            ? container.feature.sketch_id : container.feature_kind == FeatureKind::Extrusion
            ? container.extrusion.sketch_id
            : container.feature_kind == FeatureKind::Revolution
                ? container.revolution.sketch_id : std::string{};
        if (!profile_id.empty() && std::ranges::none_of(sketches,
                [&](const auto& sketch) { return sketch.id == profile_id; })) {
            if (recover_errors && !container.suppressed)
                throw std::runtime_error("Chybí zdrojová skica profilu: " + profile_id);
            // Retain a boundary for the broken feature without manufacturing
            // replacement geometry. Its persisted profile ID remains repairable.
            operations.push_back({container.id, zima::kernel::FeatureGroupRequest{},
                zima::kernel::BooleanOperation::Add, true,
                boolean_tolerance, mesh_deflection});
            continue;
        }
        zima::kernel::Vec3 translation{
            container.placement.x, container.placement.y, container.placement.z};
        zima::kernel::Vec3 rotation{
            container.placement.rotation_x, container.placement.rotation_y,
            container.placement.rotation_z};
        if(container.feature_kind==FeatureKind::DerivedCopy) {
            auto parameters=container.derived_copy;
            resolve_copy_reference(parameters,container.id,container.placement,{});
            zima::kernel::HistoryOperation operation;operation.owner_id=container.id;
            operation.suppressed=container.suppressed;operation.boolean_tolerance=boolean_tolerance;operation.mesh_deflection=mesh_deflection;
            kernel::BodyHistoryScope copy;
            for(const auto& source_id:parameters.source_ids) {
                const auto* source=find_container(source_id);
                if(!source)throw std::runtime_error(
                    "Copy source feature is missing.");
                if(is_mechanics_compound(source->feature_kind)){
                    // The logical MECH owner contributes its existing native
                    // operands. The ordinary copy evaluator retains the exact
                    // cut and edge-treatment material phases and ancestry.
                    for(const auto& child:history)if(child.mechanics_binding().parent_id==source_id&&!child.suppressed&&
                            child.feature_kind!=FeatureKind::Sketch)
                        copy.copy_sources.push_back({{},child.id,child.combine_mode==CombineMode::Subtract?
                            kernel::BooleanOperation::Subtract:kernel::BooleanOperation::Add});
                    continue;
                }
                copy.copy_sources.push_back({{},source_id,
                    source->combine_mode==CombineMode::Subtract?
                        kernel::BooleanOperation::Subtract:
                        kernel::BooleanOperation::Add});
            }
            if(copy.copy_sources.empty())throw std::runtime_error(
                "Copy source is missing.");
            copy.source_feature_id=copy.copy_sources.front().feature_id;
            operation.operation=copy.copy_sources.size()==1?
                copy.copy_sources.front().operation:
                kernel::BooleanOperation::Add;
            copy.combination=parameters.pattern?kernel::BodyCombination::Pattern:kernel::BodyCombination::Mirror;
            copy.mirror_plane=parameters.resolved_plane;if(parameters.pattern)copy.pattern=*parameters.pattern;
            operation.feature_copy=std::move(copy);operations.push_back(std::move(operation));continue;
        }
        zima::kernel::PrimitiveRequest primitive;
        if (container.feature_kind == FeatureKind::Flat) {
            const auto sketch=std::ranges::find(sketches,container.flat.sketch_id,&zima::sketcher::Sketch::id);
            if(sketch==sketches.end())throw std::runtime_error("Flat source Sketch is missing.");
            if(sketch->suppressed)continue;
            primitive=flat_request(container,*sketch,sheet_metal_defaults(*this));
        } else if (container.feature_kind == FeatureKind::Bend) {
            const auto sketch=std::ranges::find(sketches,container.bend.sketch_id,&zima::sketcher::Sketch::id);
            if(sketch==sketches.end())throw std::runtime_error("Bend source Sketch is missing.");
            primitive=bend_request(container,*sketch,sheet_metal_defaults(*this));
        } else if (container.feature_kind == FeatureKind::LineBend) {
            const auto sketch=std::ranges::find(sketches,
                container.line_bend.sketch_id,&zima::sketcher::Sketch::id);
            if(sketch==sketches.end())throw std::runtime_error(
                "Line Bend source Sketch is missing.");
            primitive=line_bend_request(container,*sketch,
                sheet_metal_defaults(*this));
        } else if (container.feature_kind == FeatureKind::Holes) {
            const auto sketch = std::ranges::find(sketches, container.holes.sketch_id, &zima::sketcher::Sketch::id);
            if (sketch == sketches.end()) throw std::runtime_error("Otvory nemají zdrojovou skicu.");
            primitive = holes_request(container, *sketch);
        } else if (container.feature_kind == FeatureKind::Hole) {
            if (!std::isfinite(container.hole.diameter) ||
                container.hole.diameter <= 0.0 ||
                !std::isfinite(container.hole.bore_length) ||
                container.hole.bore_length <= 0.0) {
                throw std::runtime_error("Průměr a délka otvoru musí být kladné");
            }
            if (container.hole.thread_enabled &&
                (!std::isfinite(container.hole.thread_length) ||
                 container.hole.thread_length <= 0.0 ||
                 container.hole.thread_length > container.hole.bore_length)) {
                throw std::runtime_error(
                    "Délka závitu se musí vejít do válcové části otvoru");
            }
            if (container.hole.bore_end_condition == EndCondition::UpTo &&
                (container.hole.bore_end_targets.empty() ||
                 !container.hole.bore_end_targets.front().reference.valid())) {
                throw std::runtime_error(
                    "Pro ukončení otvoru Až k vyberte cílovou rovinu nebo plochu");
            }
            auto sketch = zima::sketcher::Sketch::from_serialized(
                container.hole.sketch_serialized);
            if (sketch.id != container.hole.sketch_id ||
                sketch.owner_container_id != container.id) {
                throw std::runtime_error(
                    "Otvor vlastní neplatnou profilovou skicu");
            }
            const auto circle = std::find_if(sketch.circles.begin(),
                sketch.circles.end(), [&](const auto& value) {
                    return value.id == container.hole.circle_id;
                });
            if (circle == sketch.circles.end() || circle->construction) {
                throw std::runtime_error(
                    "Profilová skica otvoru neobsahuje uloženou kružnici");
            }
            const auto* center = sketch.find_point(circle->center_point_id);
            if (center == nullptr) {
                throw std::runtime_error("Kružnice otvoru nemá středový bod");
            }
            zima::kernel::FeatureGroupRequest group;
            // A Hole is an owned profile feature.  Its first planar
            // placement reference is FRONT, hence its normal is local +Y.
            // Use XZ for the circular profile so the actual extrusion starts
            // on that selected plane instead of retaining the unrelated
            // default XY/+Z primitive direction.
            const bool referenced_work_plane = std::any_of(
                container.placement.references.begin(),
                container.placement.references.end(), [](const auto& reference) {
                    return !reference.orientation_only &&
                        reference.supports_offset && !reference.perpendicular_distance &&
                        !reference.owner_id.empty();
                });
            if (referenced_work_plane) {
                sketch.plane = zima::sketcher::SketchPlane::XZ;
                sketch.refresh_default_frame();
            }
            auto bore = extrusion_request(sketch, container.hole.bore_length,
                ExtrusionDirection::Forward);
            std::optional<ExtrusionParameters::EndTarget> resolved_bore_target;
            if(container.hole.bore_end_condition==EndCondition::UpTo) {
                if(container.hole.bore_end_targets.size()!=1)
                    throw std::runtime_error("Select exactly one opening end reference.");
                resolved_bore_target=resolved_extrusion_end_target(*this,container,container.hole.bore_end_targets.front(),allow_persisted_external_target);
                const bool datum=profile_target_is_datum(resolved_bore_target->reference)||
                    (allow_persisted_external_target&&!resolved_bore_target->reference.instance_path.empty());
                if(!datum&&std::ranges::none_of(operations,[&](const auto& prior){return prior.owner_id==resolved_bore_target->reference.owner_id;}))
                    throw std::runtime_error("The opening target must be an earlier object or an available Origin.");
            }
            const auto* bore_target=resolved_bore_target?&*resolved_bore_target:nullptr;
            bore.extent = container.hole.bore_end_condition == EndCondition::ThroughAll
                ? zima::kernel::ExtrusionRequest::Extent::ThroughAll
                : container.hole.bore_end_condition == EndCondition::UpTo &&
                        bore_target != nullptr &&
                        bore_target->kind == EndTargetKind::Plane
                    ? zima::kernel::ExtrusionRequest::Extent::UpToPlane
                : container.hole.bore_end_condition == EndCondition::UpTo
                    ? zima::kernel::ExtrusionRequest::Extent::UpToSurface
                    : zima::kernel::ExtrusionRequest::Extent::Blind;
            if (bore_target != nullptr) {
                bore.target_face = bore_target->reference;
                if (allow_persisted_external_target) {
                    bore.target_face.instance_path.clear();
                }
                bore.target_is_datum = profile_target_is_datum(bore_target->reference)||
                    (allow_persisted_external_target&&!bore_target->reference.instance_path.empty());
                bore.target_plane_origin = bore_target->fallback_origin;
                bore.target_plane_normal = bore_target->fallback_normal;
                bore.target_surface_triangles = bore_target->fallback_triangles;
            }
            apply_container_placement(bore, container.placement);
            group.children.emplace_back(std::move(bore));

            if (container.hole.entrance_chamfer > 0.0) {
                auto chamfer_sketch =
                    zima::sketcher::Sketch::from_serialized(
                        container.hole.chamfer_sketch_serialized);
                if (referenced_work_plane) {
                    // XY contains local +Y, the bore/revolution axis.
                    chamfer_sketch.plane = zima::sketcher::SketchPlane::XY;
                    chamfer_sketch.refresh_default_frame();
                }
                auto chamfer = revolution_request(chamfer_sketch,
                    container.hole.chamfer_axis_segment_id, 360.0);
                apply_container_placement(chamfer, container.placement);
                group.children.emplace_back(std::move(chamfer));
            }
            if (container.hole.drill_point_enabled ||
                container.hole.exit_chamfer_enabled) {
                auto tip_sketch = zima::sketcher::Sketch::from_serialized(
                    container.hole.tip_sketch_serialized);
                if (referenced_work_plane) {
                    tip_sketch.plane = zima::sketcher::SketchPlane::XY;
                    tip_sketch.refresh_default_frame();
                }
                auto tip = revolution_request(tip_sketch,
                    container.hole.tip_axis_segment_id, 360.0);
                apply_container_placement(tip, container.placement);
                group.children.emplace_back(std::move(tip));
            }
            if(container.hole.thread_enabled && container.hole.thread_modeled) {
                const auto& placed_bore=std::get<kernel::ExtrusionRequest>(group.children.front());
                const auto& profile=std::get<kernel::ExtrusionRequest::CircleProfile>(placed_bore.outer_profile);
                const auto direction=placed_bore.direction;
                const double depth=std::hypot(direction.x,direction.y,direction.z);
                kernel::ThreadSurfaceRequest thread;
                thread.modeled=true;thread.left_hand=container.hole.left_hand_thread;
                thread.pitch=container.hole.thread_pitch;
                thread.profile=container.hole.type==HoleType::WhitworthThread||container.hole.type==HoleType::PipeThread
                    ?kernel::ThreadSurfaceRequest::Profile::Whitworth:kernel::ThreadSurfaceRequest::Profile::Metric;
                thread.nominal_radius=container.hole.thread_nominal_diameter*.5;
                thread.root_radius=profile.radius;thread.origin=profile.center;
                thread.axis_direction={direction.x/depth,direction.y/depth,direction.z/depth};
                thread.radial_direction=rotated_vector({1,0,0},rotation);
                thread.side=kernel::ThreadSurfaceRequest::Side::Internal;
                thread.length=container.hole.thread_length;
                thread.runout_end=0;
                auto before=std::make_shared<kernel::FeatureGroupRequest>();
                before->children.push_back(std::move(group.children.front()));
                group.children.erase(group.children.begin());
                thread.cuts_before=std::move(before);
                thread.cuts_after=std::make_shared<kernel::FeatureGroupRequest>(std::move(group));
                primitive=std::move(thread);
            } else primitive = std::move(group);
        } else if (container.feature_kind == FeatureKind::Thread) {
            const bool referenced_work_plane = opening_uses_front_work_plane(container.placement);
            auto axis = rotated_vector(referenced_work_plane
                    ? zima::kernel::Vec3{0.0, -1.0, 0.0}
                    : zima::kernel::Vec3{0.0, 0.0, 1.0}, rotation);
            auto radial = rotated_vector({1.0, 0.0, 0.0}, rotation);
            if (container.thread.direction == ExtrusionDirection::Reverse) {
                axis = {-axis.x, -axis.y, -axis.z};
            }
            const double axis_length = std::hypot(
                std::hypot(axis.x, axis.y), axis.z);
            const double radial_length = std::hypot(
                std::hypot(radial.x, radial.y), radial.z);
            if (axis_length <= 1.0e-12 || radial_length <= 1.0e-12) {
                throw std::runtime_error("Závit má degenerovanou osu");
            }
            axis = {axis.x / axis_length, axis.y / axis_length,
                axis.z / axis_length};
            radial = {radial.x / radial_length, radial.y / radial_length,
                radial.z / radial_length};
            zima::kernel::ThreadSurfaceRequest thread;
            thread.modeled=container.thread.modeled;thread.left_hand=container.thread.left_hand;
            thread.pitch=container.thread.pitch;
            thread.profile=container.thread.standard==ThreadStandard::Metric
                ?kernel::ThreadSurfaceRequest::Profile::Metric:kernel::ThreadSurfaceRequest::Profile::Whitworth;
            thread.nominal_radius = container.thread.nominal_diameter * 0.5;
            thread.root_radius = container.thread.profile_diameter * 0.5;
            thread.origin = translation;
            thread.axis_direction = axis;
            thread.radial_direction = radial;
            thread.side = zima::kernel::ThreadSurfaceRequest::Side::Internal;
            thread.enabled = container.thread.enabled;
            require_positive(container.thread.bore_length, "Hloubka otvoru");
            require_positive(container.thread.length_forward, "Délka závitu");
            require_positive(container.thread.profile_diameter, "Průměr otvoru");
            require_positive(container.thread.nominal_diameter, "Jmenovitý průměr");
            if (thread.enabled && thread.root_radius >= thread.nominal_radius)
                throw std::runtime_error("Průměr předvrtání musí být menší než jmenovitý průměr závitu");
            if (container.thread.extent_mode != ProfileExtentMode::OneSide)
                throw std::runtime_error("Otvor se vytváří pouze jedním směrem");
            const bool thread_up_to=container.thread.enabled &&
                container.thread.length_end_condition == EndCondition::UpTo;
            if (thread_up_to && (container.thread.length_end_targets.empty() ||
                !container.thread.length_end_targets.front().reference.valid() ||
                container.thread.length_end_targets.front().kind != EndTargetKind::Plane))
                throw std::runtime_error("Vyberte cílovou rovinu závitu Až k");
            const auto resolve_target=[&](const auto& values) {
                if(values.size()!=1)throw std::runtime_error("Select exactly one opening end reference.");
                auto target=resolved_extrusion_end_target(*this,container,values.front(),allow_persisted_external_target);
                const bool datum=profile_target_is_datum(target.reference) ||
                    (allow_persisted_external_target && !target.reference.instance_path.empty());
                if(!datum && std::ranges::none_of(operations,[&](const auto& prior){return prior.owner_id==target.reference.owner_id;}))
                    throw std::runtime_error("The opening target must be an earlier object or an available Origin.");
                return target;
            };
            std::optional<ExtrusionParameters::EndTarget> thread_target;
            if(thread_up_to)thread_target=resolve_target(container.thread.length_end_targets);
            const bool thread_face=thread_target && !profile_target_is_datum(thread_target->reference) &&
                !(allow_persisted_external_target && !thread_target->reference.instance_path.empty());
            const double cylinder_length=thread_target && !thread_face
                ? opening_target_depth(*thread_target,translation,axis) : container.thread.length_forward;
            require_positive(cylinder_length,"Délka závitu Až k");
            const double runout = container.thread.enabled && !thread_up_to
                ? container.thread.runout_pitch_factor * container.thread.pitch : 0.0;
            if (!std::isfinite(runout) || runout < 0.0)
                throw std::runtime_error("Neplatná délka výběhu závitu");
            thread.length = cylinder_length + runout;
            thread.runout_end = runout;
            double bore_length = container.thread.bore_length;
            const auto condition = container.thread.end_condition_forward;
            auto targets = container.thread.end_targets_forward;
            if(condition == EndCondition::UpTo)targets={resolve_target(targets)};
            const bool bore_face=condition == EndCondition::UpTo && !profile_target_is_datum(targets.front().reference) &&
                !(allow_persisted_external_target && !targets.front().reference.instance_path.empty());
            if (condition == EndCondition::UpTo) {
                if (targets.empty() || !targets.front().reference.valid())
                    throw std::runtime_error("Vyberte cíl otvoru Až k");
                if(!bore_face)bore_length = opening_target_depth(targets.front(),translation,axis);
                require_positive(bore_length, "Hloubka otvoru Až k");
            }
            if (thread.enabled && !thread_face && !bore_face && condition != EndCondition::ThroughAll &&
                thread.length > bore_length + 1.0e-7)
                throw std::runtime_error("Závit včetně výběhu přesahuje válcovou hloubku otvoru");
            if (thread_up_to) {
                const auto& target=*thread_target;
                if(thread_face)thread.end_plane_reference=target.reference;
                thread.end_plane_origin=target.fallback_origin;
                thread.end_plane_normal=target.fallback_normal;
                const auto& n=target.fallback_normal;
                const double normal_axis=n.x*axis.x+n.y*axis.y+n.z*axis.z;
                const double amplitude=thread.nominal_radius*std::sqrt(std::max(0.0,
                    (n.x*n.x+n.y*n.y+n.z*n.z)/(normal_axis*normal_axis)-1.0));
                if (!thread_face && condition == EndCondition::Length && cylinder_length+amplitude>bore_length+1e-7)
                    throw std::runtime_error("Cíl závitu přesahuje hloubku otvoru");
                thread.length=cylinder_length+amplitude+1.0;
            }
            const double radius = (thread.enabled ? container.thread.profile_diameter
                : container.thread.nominal_diameter) * 0.5;
            auto before = std::make_shared<zima::kernel::FeatureGroupRequest>();
            auto after = std::make_shared<zima::kernel::FeatureGroupRequest>();
            auto bore_sketch = zima::sketcher::Sketch::from_serialized(
                container.hole.sketch_serialized);
            for (auto& circle : bore_sketch.circles)
                if (circle.id == container.hole.circle_id) circle.radius = radius;
            if (referenced_work_plane) {
                bore_sketch.plane = zima::sketcher::SketchPlane::XZ;
                bore_sketch.refresh_default_frame();
            }
            // XZ's in-plane Y is -Z and its normal is +Y. The opening
            // consumes the existing Thread FRONT direction (-Y).
            const auto bore_direction = referenced_work_plane
                ? container.thread.direction == ExtrusionDirection::Reverse
                    ? ExtrusionDirection::Forward : ExtrusionDirection::Reverse
                : container.thread.direction;
            auto bore = extrusion_request(bore_sketch, bore_length, bore_direction);
            bore.extent = condition == EndCondition::ThroughAll
                ? zima::kernel::ExtrusionRequest::Extent::ThroughAll
                : condition == EndCondition::UpTo && targets.front().kind != EndTargetKind::Point
                    ? targets.front().kind == EndTargetKind::Plane
                        ? zima::kernel::ExtrusionRequest::Extent::UpToPlane
                        : zima::kernel::ExtrusionRequest::Extent::UpToSurface
                    : zima::kernel::ExtrusionRequest::Extent::Blind;
            if (condition == EndCondition::UpTo) {
                const auto& target = targets.front();
                bore.target_face = target.reference;
                if (allow_persisted_external_target) bore.target_face.instance_path.clear();
                bore.target_is_datum = target.kind == EndTargetKind::Plane &&
                    (profile_target_is_datum(target.reference) ||
                     (allow_persisted_external_target && !target.reference.instance_path.empty()));
                bore.target_plane_origin = target.fallback_origin;
                bore.target_plane_normal = target.fallback_normal;
                bore.target_surface_triangles = target.fallback_triangles;
            }
            apply_container_placement(bore, container.placement);
            before->children.emplace_back(std::move(bore));
            const double axial_sign = -1.0 *
                (container.thread.direction == ExtrusionDirection::Reverse ? -1.0 : 1.0);
            const auto axial_cut = [&](const std::string& serialized,
                    const std::array<std::string, 3>& ids, const std::string& axis_id,
                    const std::array<std::array<double, 2>, 3>& triangle) {
                auto sketch = zima::sketcher::Sketch::from_serialized(serialized);
                for (std::size_t i = 0; i < ids.size(); ++i) {
                    auto* point = sketch.find_point(ids[i]);
                    if (!point) throw std::runtime_error("Chybí bod profilu otvoru");
                    point->x = triangle[i][0];
                    point->y = axial_sign * triangle[i][1];
                }
                if (referenced_work_plane) {
                    sketch.plane = zima::sketcher::SketchPlane::XY;
                    sketch.refresh_default_frame();
                }
                auto cut = revolution_request(sketch, axis_id, 360.0);
                apply_container_placement(cut, container.placement);
                return cut;
            };
            if (container.hole.drill_point_enabled && condition == EndCondition::Length) {
                const double angle = container.hole.drill_point_angle_degrees;
                if (!std::isfinite(angle) || angle <= 0.0 || angle >= 180.0)
                    throw std::runtime_error("Neplatný vrcholový úhel špičky");
                const double depth = radius / std::tan(angle * std::numbers::pi / 360.0);
                before->children.emplace_back(axial_cut(container.hole.tip_sketch_serialized,
                    container.hole.tip_point_ids, container.hole.tip_axis_segment_id,
                    {{{0.0, bore_length}, {radius, bore_length}, {0.0, bore_length+depth}}}));
            }
            if (container.thread.chamfer_enabled) {
                const double depth = container.thread.chamfer_depth;
                const double angle = container.thread.chamfer_angle_degrees;
                require_positive(depth, "Hloubka sražení");
                if (!std::isfinite(angle) || angle <= 0.0 || angle >= 180.0)
                    throw std::runtime_error("Neplatný vrcholový úhel sražení");
                const double width = depth * std::tan(angle * std::numbers::pi / 360.0);
                if (condition != EndCondition::ThroughAll && depth > bore_length)
                    throw std::runtime_error("Sražení přesahuje hloubku otvoru");
                after->children.emplace_back(axial_cut(container.hole.chamfer_sketch_serialized,
                    container.hole.chamfer_point_ids, container.hole.chamfer_axis_segment_id,
                    {{{radius, 0.0}, {radius+width, 0.0}, {radius, depth}}}));
            }
            thread.cuts_before = std::move(before);
            thread.cuts_after = std::move(after);
            primitive = thread;
        } else if (container.feature_kind == FeatureKind::MechVPulley) {
            if(container.mech_v_pulley.section.empty())
                throw std::invalid_argument("V-pulley requires a resolved section");
            const auto section=sketcher::Sketch::from_serialized(container.mech_v_pulley.section);
            primitive=revolution_request(section,section.id+":axis",360.);
        } else if (container.feature_kind == FeatureKind::MechGroove) {
            if(container.combine_mode!=CombineMode::Subtract||container.mech_groove.section.empty())
                throw std::invalid_argument("Groove requires a resolved subtractive section");
            const auto section=sketcher::Sketch::from_serialized(container.mech_groove.section);
            primitive=revolution_request(section,section.id+":axis",360.);
        } else if (container.feature_kind == FeatureKind::ShaftThread) {
            primitive=shaft_thread_request(container);
        } else if (container.feature_kind == FeatureKind::DrillPoint) {
            zima::kernel::DrillPointRequest point;
            point.bottom_faces = container.drill_point.bottom_faces;
            point.included_angle_degrees =
                container.drill_point.included_angle_degrees;
            primitive = point;
        } else if (container.feature_kind == FeatureKind::Feature && container.feature.type==FeatureType::Projection) {
            if(container.feature.linked_sketch&&!container.feature.linked_sketch->available)
                throw std::runtime_error("The source Sketch is unavailable.");
            primitive=projection_request(*this,container,boolean_tolerance);
        } else if (container.feature_kind == FeatureKind::Feature && container.feature.type==FeatureType::Wrapping) {
            if(container.feature.linked_sketch&&!container.feature.linked_sketch->available)
                throw std::runtime_error("The source Sketch is unavailable.");
            primitive=wrapping_request(*this,container,boolean_tolerance);
        } else if (container.feature_kind == FeatureKind::Feature) {
            const auto& p=container.feature;
            validate_feature_parameters(p);
            if(p.uses_sketch()&&p.linked_sketch&&!p.linked_sketch->available)
                throw std::runtime_error("The source Sketch is unavailable.");
            if(p.type==FeatureType::Axis && feature_result_mesh(container).original_references.axes.empty())
                throw std::invalid_argument("Axis end target is missing or outside the selected direction.");
            const auto sketch=std::ranges::find_if(sketches,[&](const auto& item){return item.id==p.sketch_id;});
            if(sketch==sketches.end())throw std::runtime_error("Extrusion references a missing Sketch");
            zima::kernel::FeatureGroupRequest group;
            group.allow_empty=p.sketch_only();
            std::array<double,2> rotation_angles{};
            std::array<std::optional<kernel::ViewerAxis>,2> resolved_rotation_axes;
            const auto status=(group.allow_empty||p.planar_surface())?
                profile_status(*sketch):ProfileStatus::Closed;
            const auto prepare=[&](auto request,std::size_t side) {
                if(sketch->owner_container_id!=container.id)apply_container_placement(request,container.placement);
                request.centerlines={p.type==FeatureType::Modeling&&p.origin_centerline,p.type==FeatureType::Modeling&&p.centroid_centerline,
                    sketch->world_point(0,0),sketch->normal(),container.container_origin.id,sketch->id};
                request.centerlines.individual_centroids_enabled=
                    p.type==FeatureType::Modeling&&p.individual_centroid_centerlines;
                if(sketch->owner_container_id!=container.id) {
                    const auto rotation=placement_rotation_matrix_from_euler_degrees({container.placement.rotation_x,container.placement.rotation_y,container.placement.rotation_z});
                    request.centerlines.origin=placement_transform_point(rotation,{container.placement.x,container.placement.y,container.placement.z},request.centerlines.origin);
                    request.centerlines.normal=placement_transform_direction(rotation,request.centerlines.normal);
                }
                return zima::kernel::feature_side_request(std::move(request),container.feature_id,
                    side==0?zima::kernel::FeatureSide::End:zima::kernel::FeatureSide::Start);
            };
            const auto ordered_limit=[&](const FeatureSideParameters& settings,bool angular,zima::kernel::Vec3 direction) {
                zima::kernel::OrderedUpToLimit limit;
                limit.path_correction=angular?settings.up_to.angle_correction_degrees:settings.up_to.length_correction;
                limit.from_target_surface=!angular&&p.result_type==ProfileResultType::Solid&&settings.up_to.from_target_surface;
                limit.primary_cap_source=settings.up_to.primary_cap_source;
                for(std::size_t row=0;row<settings.targets.size();++row) {
                    const auto& source=settings.targets[row];
                    if(settings.targets.size()>1&&source.kind==EndTargetKind::Point)
                        throw std::runtime_error("Invalid Feature definition.");
                    bool native_point=false;
                    const auto target=resolved_extrusion_end_target(*this,container,source,allow_persisted_external_target,!angular,&native_point);
                    zima::kernel::OrderedUpToPatch patch;patch.source_reference=source.reference;
                    patch.target={target.kind!=EndTargetKind::Face,target.reference,
                        (target.kind==EndTargetKind::Point&&!native_point)||(target.kind==EndTargetKind::Plane&&(profile_target_is_datum(target.reference)||
                            (allow_persisted_external_target&&!target.reference.instance_path.empty()))),
                        target.fallback_origin,target.kind==EndTargetKind::Point?direction:target.fallback_normal,target.fallback_triangles,native_point};
                    if(allow_persisted_external_target)patch.target.reference.instance_path.clear();
                    if(source.external_source) {
                        const auto& external=*source.external_source;
                        patch.target.datum=source.kind==EndTargetKind::Point||profile_target_is_datum(source.reference);
                        patch.target.reference.instance_path.clear();
                        if(!patch.target.datum) {
                            if(external.source_face->kernel_shape.empty())throw std::runtime_error("The original extrusion target is unavailable.");
                            auto local=source.reference;local.instance_path.clear();
                            patch.native_source=std::make_shared<const zima::kernel::OrderedUpToSource>(
                                zima::kernel::OrderedUpToSource{external.source_face,local,external.source_to_body});
                        }
                    }
                    if(!patch.target.datum&&!allow_persisted_external_target&&
                            !patch.native_source&&
                            std::ranges::none_of(operations,[&](const auto& prior){return prior.owner_id==target.reference.owner_id;}))
                        throw std::runtime_error("Extrusion target must belong to prior history or a datum plane");
                    if(row)patch.keep_previous_positive=settings.up_to.retained_side(source.reference,settings.targets[row-1].reference);
                    if(row+1<settings.targets.size())patch.keep_next_positive=settings.up_to.retained_side(source.reference,settings.targets[row+1].reference);
                    limit.patches.push_back(std::move(patch));
                }
                return limit;
            };
            if(p.type==FeatureType::Modeling&&!p.symmetric) {
                const auto& first=p.effective_side(0);
                const auto& second=p.effective_side(1);
                const auto extrusion_up_to=[](const FeatureSideParameters& side) {
                    return side.operation==FeatureSideOperation::Extrusion&&
                        side.extrusion_extent==EndCondition::UpTo&&!side.targets.empty();
                };
                if(extrusion_up_to(first)&&extrusion_up_to(second)) {
                    auto profile_origin=sketch->world_point(0,0);
                    auto profile_normal=sketch->normal();
                    if(sketch->owner_container_id!=container.id) {
                        const auto rotation=placement_rotation_matrix_from_euler_degrees(
                            {container.placement.rotation_x,container.placement.rotation_y,
                             container.placement.rotation_z});
                        profile_origin=placement_transform_point(rotation,
                            {container.placement.x,container.placement.y,
                             container.placement.z},profile_origin);
                        profile_normal=placement_transform_direction(rotation,profile_normal);
                    }
                    const auto half_space=[&](const FeatureSideParameters& side)
                            ->std::optional<int> {
                        std::optional<int> result;
                        for(const auto& authored:side.targets) {
                            bool native_point=false;
                            const auto target=resolved_extrusion_end_target(*this,container,
                                authored,allow_persisted_external_target,true,&native_point);
                            // Its current position is available only after
                            // evaluating the preceding original operand.
                            if(native_point)return std::nullopt;
                            const auto current=profile_target_half_space(
                                profile_origin,profile_normal,target);
                            if(!current||(result&&*result!=*current))return std::nullopt;
                            result=current;
                        }
                        return result;
                    };
                    const auto first_half=half_space(first);
                    const auto second_half=half_space(second);
                    if(first_half&&second_half&&*first_half==*second_half)
                        throw std::invalid_argument(
                            "Cíle obou větví Až k musí ležet na opačných stranách roviny skici.");
                }
            }
            const auto* gear=find_container(container.mech_gear_binding.parent_id);
            const bool worm=gear&&gear->feature_kind==FeatureKind::MechGear&&gear->mech_gear.kind==gear_geometry::Kind::Worm;
            if(gear&&gear->feature_kind==FeatureKind::MechGear&&gear_geometry::is_face_milled(gear->mech_gear.kind)&&
                    container.mech_gear_binding.role=="blank") {
                zima::kernel::Sweep3DRequest request;request.linear_tolerance=boolean_tolerance;
                auto& law=request.face_milled_gear.emplace();const auto& g=gear->mech_gear;
                law.parameters=gear_geometry::face_milled_parameters(g);law.member=g.face_milled_wheel?1:0;
                law.left_hand=g.helix_degrees<0;
                const auto& placement=gear->placement;
                const auto frame=zima::kernel::annotation_frame({placement.x,placement.y,placement.z},
                    {placement.rotation_x,placement.rotation_y,placement.rotation_z});
                law.origin=frame.origin;law.x_axis=frame.axes[0];law.normal=frame.axes[2];
                law.positive_width=gear->feature.sides[0].operation==FeatureSideOperation::None?0:gear->feature.sides[0].length;
                law.negative_width=gear->feature.sides[1].operation==FeatureSideOperation::None?0:gear->feature.sides[1].length;
                law.surface_tolerance=std::min(.00025,.000125*g.module);
                group.children.push_back(std::move(request));
            }else if(gear&&gear->feature_kind==FeatureKind::MechGear&&gear_geometry::uses_cnc_herringbone(gear->mech_gear)&&
                    container.mech_gear_binding.role=="blank") {
                zima::kernel::Sweep3DRequest request;request.linear_tolerance=boolean_tolerance;
                auto& law=request.cnc_herringbone.emplace();const auto& g=gear->mech_gear;
                law.parameters=gear_geometry::cnc_herringbone_parameters(g);
                const auto& placement=gear->placement;
                const auto frame=zima::kernel::annotation_frame({placement.x,placement.y,placement.z},
                    {placement.rotation_x,placement.rotation_y,placement.rotation_z});
                law.origin=frame.origin;law.x_axis=frame.axes[0];law.normal=frame.axes[2];
                law.width=gear->feature.sides[0].length+gear->feature.sides[1].length;
                law.surface_tolerance=std::min(.00025,.000125*g.module);
                group.children.push_back(std::move(request));
            }else if(gear&&gear->feature_kind==FeatureKind::MechGear&&gear->mech_gear.kind==gear_geometry::Kind::WormWheel&&
                    container.mech_gear_binding.role=="cut") {
                zima::kernel::Sweep3DRequest request;request.linear_tolerance=boolean_tolerance;
                const auto& g=gear->mech_gear;
                const auto width=[&](unsigned side){return p.sides[side].operation==FeatureSideOperation::None?0.:p.sides[side].length;};
                request.worm_wheel=zima::kernel::Sweep3DRequest::WormWheel{
                    {g.module,g.worm_diameter_quotient,g.pressure_degrees,g.worm_starts,g.teeth,g.worm_hand,
                        g.cutter_depth,g.cutter_radius,g.thickness_reduction},
                    sketch->world_point(0,0),sketch->resolved_x_axis,sketch->normal(),-width(1),width(0),
                    std::min(.00025,.000125*g.module),sketch->id};
                group.children.push_back(std::move(request));
            } else if(gear&&gear->feature_kind==FeatureKind::MechGear&&
                    ((container.mech_gear_binding.role=="cut"&&gear->mech_gear.helix_degrees!=0)||
                     (worm&&container.mech_gear_binding.role=="blank"))) {
                auto profile=prepare(body_profile_request(*sketch,1.,ExtrusionDirection::Forward,
                    ProfileResultType::Solid,p.thin_thickness,p.thin_mode),0);
                zima::kernel::Sweep3DRequest screw;
                screw.linear_tolerance=boolean_tolerance;
                zima::kernel::Sweep3DRequest::Section section;
                section.profile_id=sketch->id;section.point_id="gear:screw:origin";
                section.profile_normal=sketch->normal();
                section.profile.region_id=profile.profile_region_id;
                section.profile.outer_boundary_id=profile.outer_boundary_id;
                section.profile.outer_profile=profile.outer_profile;
                section.profile.outer_edge_source_ids=profile.outer_edge_source_ids;
                section.profile.outer_vertex_source_ids=profile.outer_vertex_source_ids;
                screw.sections.push_back(std::move(section));
                const auto& g=gear->mech_gear;
                const double beta=g.helix_degrees*std::numbers::pi/180.;
                const double radius=worm?.5*g.module*g.worm_diameter_quotient:.5*g.module*g.teeth/std::cos(beta);
                const auto width=[&](unsigned side){return p.sides[side].operation==FeatureSideOperation::None?0.:p.sides[side].length;};
                screw.gear_screw=zima::kernel::Sweep3DRequest::GearScrew{sketch->world_point(0,0),
                    width(0),width(1),worm?g.worm_hand/(g.module*g.worm_starts/2):std::tan(beta)/radius,
                    radius+g.module*(worm?1:1+g.shift-g.tip_shortening),worm?0:g.module*.05,
                    worm?std::min(5e-6,5e-6*g.module):std::min(.001,.0005*g.module)*.25,!worm};
                screw.gear_screw->double_helix=g.kind==gear_geometry::Kind::Herringbone;
                if(g.kind==gear_geometry::Kind::InternalHelical) {
                    // The internal cutter is already bounded by its authored
                    // root and mouth. An external tip-cylinder clip would
                    // remove the intended root envelope.
                    screw.gear_screw->clip_to_tip=false;screw.gear_screw->overrun=0;
                }
                group.children.push_back(std::move(screw));
            } else if(p.planar_surface()) {
                auto request=extrusion_request(*sketch,1.,
                    ExtrusionDirection::Forward,true);
                request.surface_result=true;
                request.planar_profile=true;
                if(sketch->owner_container_id!=container.id)
                    apply_container_placement(request,container.placement);
                group.children.push_back(std::move(request));
            } else if(p.type==FeatureType::Modeling || p.type==FeatureType::Sketch)
            for(std::size_t side=0;side<2;++side) {
                const auto& settings=p.effective_side(side);
                if(group.allow_empty && (status==ProfileStatus::Empty || status==ProfileStatus::Invalid)) {
                    // An unfinished sketch is a valid datum Feature. Preserve
                    // its origin path without inventing a profile or centroid.
                    zima::kernel::ExtrusionRequest seed;
                    seed.direction=sketch->normal();
                    auto request=prepare(std::move(seed),side);
                    request.centerlines.centroid_enabled=false;
                    auto refs=zima::kernel::profile_centerlines::stationary(request,container.id);
                    group.axes.insert(group.axes.end(),refs.axes.begin(),refs.axes.end());
                    group.reference_points.insert(group.reference_points.end(),refs.points.begin(),refs.points.end());
                    continue;
                }
                if(settings.operation==FeatureSideOperation::Twist) {
                    auto profile=prepare(body_profile_request(*sketch,settings.length,
                        p.side_direction_reversed(side)?ExtrusionDirection::Reverse:ExtrusionDirection::Forward,ProfileResultType::Solid,p.thin_thickness,p.thin_mode),side);
                    zima::kernel::Sweep3DRequest twist;
                    twist.linear_tolerance=boolean_tolerance;
                    twist.twist=zima::kernel::Sweep3DRequest::Twist{settings.length,
                        settings.twist_reverse?-settings.angle_degrees:settings.angle_degrees,settings.twist_smooth};
                    twist.twist->centerlines=profile.centerlines;
                    if(!profile.additional_profile_regions.empty()) {
                        twist.twist->axis_point=zima::kernel::profile_centerlines::centroid(profile);
                    }
                    zima::kernel::Sweep3DRequest::Section section;
                    section.profile_id=sketch->id;section.point_id="twist:path:start";
                    section.profile_normal=profile.direction;
                    const double magnitude=std::sqrt(section.profile_normal.x*section.profile_normal.x+
                        section.profile_normal.y*section.profile_normal.y+section.profile_normal.z*section.profile_normal.z);
                    section.profile_normal={section.profile_normal.x/magnitude,section.profile_normal.y/magnitude,section.profile_normal.z/magnitude};
                    section.profile.region_id=profile.profile_region_id;
                    section.profile.outer_boundary_id=profile.outer_boundary_id;section.profile.inner_boundary_ids=profile.inner_boundary_ids;
                    section.profile.outer_profile=profile.outer_profile;section.profile.inner_profiles=profile.inner_profiles;
                    section.profile.outer_edge_source_ids=profile.outer_edge_source_ids;section.profile.inner_edge_source_ids=profile.inner_edge_source_ids;
                    section.profile.outer_vertex_source_ids=profile.outer_vertex_source_ids;section.profile.inner_vertex_source_ids=profile.inner_vertex_source_ids;
                    auto primary=std::move(section.profile);
                    bool primary_region=true;
                    const auto append_region=[&](zima::kernel::ExtrusionRequest::ProfileRegion region) {
                        auto child=twist;
                        if(!primary_region)child.twist->centerlines.origin_enabled=child.twist->centerlines.centroid_enabled=false;
                        primary_region=false;
                        auto station=section;station.profile=std::move(region);
                        child.sections.push_back(std::move(station));
                        group.children.push_back(std::move(child));
                    };
                    append_region(std::move(primary));
                    for(auto& region:profile.additional_profile_regions) {
                        append_region(std::move(region));
                    }
                } else if(settings.operation==FeatureSideOperation::Revolution) {
                    if(settings.rotation_axis&&!settings.rotation_axis->available)
                        throw std::runtime_error("The rotation axis reference is unavailable.");
                    const auto referenced_axis=feature_axis_in_profile(container,*sketch,settings);
                    auto request=revolution_request(*sketch,p.axis_segment_id,
                        settings.rotation_extent==FeatureRotationExtent::Full?360.:settings.angle_degrees,
                        p.result_type,p.thin_thickness,p.thin_mode,referenced_axis?&*referenced_axis:nullptr);
                    request.feature_direction_reversed=p.reversed_sides;
                    if(side==1) {
                        request.first_cap_is_start=false;
                        request.axis_direction={-request.axis_direction.x,-request.axis_direction.y,-request.axis_direction.z};
                    }
                    auto prepared=prepare(std::move(request),side);
                    if(const auto* parent=find_container(container.mech_spline_binding.parent_id);
                            parent&&parent->feature_kind==FeatureKind::MechSpline&&parent->mech_spline.trim_runout) {
                        const auto& spline=parent->mech_spline;
                        prepared.cylindrical_tool_boundary=zima::kernel::CylindricalToolBoundary{
                            sketch->world_point(0,0),sketch->normal(),
                            .5*spline.support_diameter.value_or(spline.internal?spline.minor_diameter:spline.major_diameter),
                            !spline.internal};
                    }
                    if(settings.rotation_extent==FeatureRotationExtent::UpTo) {
                        if(settings.targets.empty())throw std::runtime_error("Select at least one Feature end reference.");
                        const auto target=resolved_extrusion_end_target(*this,container,settings.targets.front(),allow_persisted_external_target);
                        auto axis=prepared.axis_direction;
                        if(zima::kernel::feature_rotation_reversed(prepared)!=p.side_direction_reversed(side))axis={-axis.x,-axis.y,-axis.z};
                        if(p.symmetric&&side==1)axis={-axis.x,-axis.y,-axis.z};
                        if(settings.targets.size()==1&&feature_rotation_has_uniform_end(prepared.axis_point,axis,target))
                            prepared.angle_degrees=feature_rotation_limit_angle(prepared.axis_point,axis,prepared.profile_normal,target)+settings.up_to.angle_correction_degrees;
                        else if(settings.targets.size()>1||settings.up_to.angle_correction_degrees!=0) {
                            prepared.ordered_end_limit=ordered_limit(settings,true,{});
                            prepared.mirror_end_limit=p.symmetric&&side==1;prepared.angle_degrees=360.;
                        }
                        else {
                            prepared.end_limit=zima::kernel::ExtrusionLimit{target.kind==EndTargetKind::Plane,target.reference,
                                target.kind==EndTargetKind::Plane&&profile_target_is_datum(target.reference),
                                target.fallback_origin,target.fallback_normal,target.fallback_triangles};
                            if(allow_persisted_external_target)prepared.end_limit->reference.instance_path.clear();
                            prepared.mirror_end_limit=p.symmetric&&side==1;
                            prepared.angle_degrees=360.; // Exact calculation resolves the per-point end.
                        }
                    }
                    rotation_angles[side]=(prepared.end_limit||prepared.ordered_end_limit)?0.:prepared.angle_degrees;
                    resolved_rotation_axes[side]=kernel::ViewerAxis{prepared.axis_point,prepared.axis_direction};
                    if(feature_sides_share_rotation_axis(p)||(resolved_rotation_axes[0]&&resolved_rotation_axes[1]&&
                        same_rotation_axis(resolved_rotation_axes[0]->point,resolved_rotation_axes[0]->direction,
                            resolved_rotation_axes[1]->point,resolved_rotation_axes[1]->direction)))
                        validate_feature_rotation_span(rotation_angles[0],rotation_angles[1]);
                    group.children.push_back(std::move(prepared));
                } else {
                    const bool inactive=settings.operation==FeatureSideOperation::None;
                    // Thin offsets belong to the authored profile/winding.
                    // Reverse travel after building that same logical side,
                    // rather than exchanging its inside/outside wall offset.
                    const bool thin=p.result_type==ProfileResultType::Thin;
                    auto request=body_profile_request(*sketch,inactive?1.:settings.length,
                        (thin?side==1:p.side_direction_reversed(side))?ExtrusionDirection::Reverse:ExtrusionDirection::Forward,
                        group.allow_empty&&status==ProfileStatus::Open?ProfileResultType::Surface:
                            p.type==FeatureType::Sketch?ProfileResultType::Solid:p.result_type,p.thin_thickness,p.thin_mode);
                    if(thin&&p.reversed_sides) {
                        request.direction={-request.direction.x,-request.direction.y,-request.direction.z};
                        request.first_cap_is_start=!request.first_cap_is_start;
                    }
                    request.draft_angle_degrees=inactive?0:settings.draft_angle_degrees;
                    if(!inactive&&settings.extrusion_extent==EndCondition::ThroughAll) {
                        if(container.combine_mode!=CombineMode::Subtract)throw std::runtime_error("Invalid Feature definition.");
                        request.extent=zima::kernel::ExtrusionRequest::Extent::ThroughAll;
                        request.through_all_forward=true;
                    } else if(!inactive&&settings.extrusion_extent==EndCondition::UpTo) {
                        request.mirror_forward_limit=p.symmetric&&side==1;
                        if(settings.targets.empty())throw std::runtime_error("Select at least one Feature end reference.");
                        if(settings.targets.size()>1||settings.up_to.length_correction!=0||
                            (p.result_type==ProfileResultType::Solid&&settings.up_to.from_target_surface)||
                            std::ranges::any_of(settings.targets,[](const auto& t){return t.external_source.has_value();}))
                            request.ordered_end_limit=ordered_limit(settings,false,request.direction);
                        else {
                        bool native_point=false;
                        const auto target=resolved_extrusion_end_target(*this,container,settings.targets.front(),allow_persisted_external_target,true,&native_point);
                        request.extent=target.kind!=EndTargetKind::Face?zima::kernel::ExtrusionRequest::Extent::UpToPlane:zima::kernel::ExtrusionRequest::Extent::UpToSurface;
                        request.target_face=target.reference;
                        request.target_is_point=native_point;
                        request.target_is_datum=(target.kind==EndTargetKind::Point&&!native_point)||(target.kind==EndTargetKind::Plane&&
                            (profile_target_is_datum(target.reference)||(allow_persisted_external_target&&!target.reference.instance_path.empty())));
                        if(allow_persisted_external_target)request.target_face.instance_path.clear();
                        if(!request.target_is_datum&&!allow_persisted_external_target&&
                           std::ranges::none_of(operations,[&](const auto& prior){return prior.owner_id==target.reference.owner_id;}))
                            throw std::runtime_error("Extrusion target must belong to prior history or a datum plane");
                        request.target_plane_origin=target.fallback_origin;request.target_plane_normal=target.kind==EndTargetKind::Point?request.direction:target.fallback_normal;
                        request.target_surface_triangles=target.fallback_triangles;
                        }
                    }
                    auto prepared=prepare(std::move(request),side);
                    if(group.allow_empty&&status==ProfileStatus::Open) {
                        prepared.centerlines.centroid_enabled=false;
                        prepared.centerlines.individual_centroids_enabled=false;
                    }
                    if(inactive)group.reference_profiles.push_back(std::move(prepared));
                    else group.children.push_back(std::move(prepared));
                }
            }
            if(status==ProfileStatus::Closed&&!p.axis_segment_id.empty()&&
                    std::ranges::none_of(group.children,[](const auto& child) {
                        return std::holds_alternative<
                            zima::kernel::RevolutionRequest>(child);
                    })) {
                auto axis=prepare(revolution_request(*sketch,
                    p.axis_segment_id,360.,p.result_type,p.thin_thickness,
                    p.thin_mode),0);
                zima::kernel::profile_centerlines::endpoints(
                    group.reference_points,container.id,"axis:primary",
                    axis.axis_point,axis.axis_point);
            }
            primitive=std::move(group);
        } else if (container.feature_kind == FeatureKind::Extrusion) {
            const auto sketch = std::find_if(sketches.begin(), sketches.end(),
                [&](const auto& value) {
                    return value.id == container.extrusion.sketch_id;
                });
            if (sketch == sketches.end()) {
                throw std::runtime_error("Extrusion references a missing Sketch");
            }
            const auto& parameters = container.extrusion;
            const bool legacy_definition = parameters.extent != ExtrusionExtent::Blind ||
                (parameters.height != 10.0 && parameters.length_forward == 10.0 &&
                 parameters.extent_mode == ProfileExtentMode::OneSide &&
                 parameters.end_condition_forward == EndCondition::Length &&
                 parameters.end_targets_forward.empty());
            const double forward = legacy_definition ? parameters.height
                                                      : parameters.length_forward;
            const double reverse = legacy_definition ? 0.0
                : parameters.extent_mode == ProfileExtentMode::OneSide
                ? 0.0
                : parameters.extent_mode == ProfileExtentMode::Symmetric
                    ? forward
                    : parameters.length_reverse;
            auto extrusion = body_profile_request(
                *sketch, forward + reverse, parameters.direction, parameters.result_type,
                parameters.thin_thickness, parameters.thin_mode);
            extrusion.start_offset = -reverse;
            const auto condition = legacy_definition
                ? parameters.extent == ExtrusionExtent::ThroughAll
                    ? EndCondition::ThroughAll
                    : parameters.extent == ExtrusionExtent::Blind
                        ? EndCondition::Length : EndCondition::UpTo
                : parameters.end_condition_forward;
            const auto reverse_condition = legacy_definition ||
                    parameters.extent_mode == ProfileExtentMode::OneSide
                ? EndCondition::Length
                : parameters.extent_mode==ProfileExtentMode::Symmetric
                    ? parameters.end_condition_forward : parameters.end_condition_reverse;
            const bool legacy_plane = legacy_definition &&
                parameters.extent == ExtrusionExtent::UpToPlane;
            extrusion.extent = condition == EndCondition::UpTo &&
                    (legacy_plane || (!parameters.end_targets_forward.empty() &&
                     parameters.end_targets_forward.front().kind != EndTargetKind::Face))
                ? zima::kernel::ExtrusionRequest::Extent::UpToPlane
                : condition == EndCondition::UpTo
                    ? zima::kernel::ExtrusionRequest::Extent::UpToSurface
                : condition == EndCondition::ThroughAll ||
                        reverse_condition == EndCondition::ThroughAll
                    ? zima::kernel::ExtrusionRequest::Extent::ThroughAll
                    : zima::kernel::ExtrusionRequest::Extent::Blind;
            extrusion.symmetric_limit=parameters.extent_mode==ProfileExtentMode::Symmetric && condition==EndCondition::UpTo;
            extrusion.through_all_forward =
                condition == EndCondition::ThroughAll;
            extrusion.through_all_reverse =
                reverse_condition == EndCondition::ThroughAll;
            std::optional<ExtrusionParameters::EndTarget> resolved_forward;
            bool forward_native_point=false;
            const ExtrusionParameters::EndTarget* target = parameters.end_targets_forward.empty()?nullptr:&parameters.end_targets_forward.front();
            if(condition==EndCondition::UpTo && !legacy_definition) {
                if(parameters.end_targets_forward.size()!=1)throw std::runtime_error("Select exactly one extrusion end reference.");
                resolved_forward=resolved_extrusion_end_target(*this,container,*target,allow_persisted_external_target,true,&forward_native_point);
                target=&*resolved_forward;
            }
            extrusion.target_face = legacy_definition ? parameters.target_face
                : target ? target->reference : zima::kernel::FaceReference{};
            if (allow_persisted_external_target) {
                extrusion.target_face.instance_path.clear();
            }
            extrusion.target_is_point=forward_native_point;
            extrusion.target_is_datum = legacy_plane || (target && ((target->kind==EndTargetKind::Point&&!forward_native_point) || (target->kind==EndTargetKind::Plane &&
                (profile_target_is_datum(target->reference) || (allow_persisted_external_target && !target->reference.instance_path.empty())))));
            if (condition == EndCondition::UpTo && (target || legacy_definition) &&
                !extrusion.target_is_datum &&
                !allow_persisted_external_target &&
                std::none_of(operations.begin(), operations.end(), [&](const auto& prior) {
                    return prior.owner_id == extrusion.target_face.owner_id;
                })) {
                throw std::runtime_error(
                    "Extrusion target must belong to prior history or a datum plane");
            }
            if (legacy_definition) {
                extrusion.target_plane_origin = parameters.target_plane_origin;
                extrusion.target_plane_normal = parameters.target_plane_normal;
                extrusion.target_surface_triangles = parameters.target_surface_triangles;
            } else if (target) {
                extrusion.target_plane_origin = target->fallback_origin;
                extrusion.target_plane_normal = target->kind==EndTargetKind::Point?extrusion.direction:target->fallback_normal;
                extrusion.target_surface_triangles = target->fallback_triangles;
            }
            if(reverse_condition==EndCondition::UpTo && parameters.extent_mode==ProfileExtentMode::TwoSides) {
                if(parameters.end_targets_reverse.size()!=1)throw std::runtime_error("Select exactly one extrusion end reference.");
                bool reverse_native_point=false;
                const auto reverse_target=resolved_extrusion_end_target(*this,container,parameters.end_targets_reverse.front(),allow_persisted_external_target,true,&reverse_native_point);
                zima::kernel::ExtrusionLimit limit;
                limit.planar=reverse_target.kind!=EndTargetKind::Face;limit.reference=reverse_target.reference;
                limit.native_point=reverse_native_point;
                limit.datum=(reverse_target.kind==EndTargetKind::Point&&!reverse_native_point) || (limit.planar && (profile_target_is_datum(limit.reference) || (allow_persisted_external_target && !limit.reference.instance_path.empty())));
                if(allow_persisted_external_target)limit.reference.instance_path.clear();
                if(!limit.datum && !allow_persisted_external_target && std::ranges::none_of(operations,[&](const auto& prior){return prior.owner_id==limit.reference.owner_id;}))
                    throw std::runtime_error("Extrusion target must belong to prior history or a datum plane");
                limit.origin=reverse_target.fallback_origin;limit.normal=reverse_target.kind==EndTargetKind::Point?extrusion.direction:reverse_target.fallback_normal;limit.triangles=reverse_target.fallback_triangles;
                extrusion.reverse_limit=std::move(limit);
            }
            // An owned Sketch is resolved into the owning container's absolute
            // frame by resolve_constructions().  Its generated profile and
            // normal therefore already contain the complete placement.
            // Applying the same placement here would move and rotate the
            // calculated solid a second time, away from the visible Sketch.
            if (sketch->owner_container_id != container.id) {
                apply_container_placement(extrusion, container.placement);
            }
            extrusion.sheet_cut = parameters.sheet_cut;
            extrusion.sheet_cut_clearance = parameters.sheet_cut_clearance;
            if(parameters.sheet_cut)extrusion.sheet_cut_tolerance=sheet_cut_tolerance(document_precision);
            extrusion.centerlines={parameters.origin_centerline,parameters.centroid_centerline,
                sketch->world_point(0,0),sketch->normal(),container.container_origin.id,sketch->id};
            extrusion.centerlines.individual_centroids_enabled=parameters.individual_centroid_centerlines;
            if(sketch->owner_container_id!=container.id) {
                const auto rotation=placement_rotation_matrix_from_euler_degrees({container.placement.rotation_x,container.placement.rotation_y,container.placement.rotation_z});
                extrusion.centerlines.origin=placement_transform_point(rotation,{container.placement.x,container.placement.y,container.placement.z},extrusion.centerlines.origin);
                extrusion.centerlines.normal=placement_transform_direction(rotation,extrusion.centerlines.normal);
            }
            primitive = std::move(extrusion);
        } else if (container.feature_kind == FeatureKind::Revolution) {
            const auto sketch = std::find_if(sketches.begin(), sketches.end(),
                [&](const auto& value) {
                    return value.id == container.revolution.sketch_id;
                });
            if (sketch == sketches.end()) {
                throw std::runtime_error("Revolution references a missing Sketch");
            }
            const auto& parameters = container.revolution;
            validate_sheet_revolution(container,*sketch);
            const double reverse = parameters.extent_mode ==
                    ProfileExtentMode::OneSide
                ? 0.0
                : parameters.extent_mode == ProfileExtentMode::Symmetric
                    ? parameters.angle_degrees : parameters.angle_reverse;
            auto revolution = revolution_request(
                *sketch, parameters.axis_segment_id,
                parameters.angle_degrees + reverse, parameters.result_type,
                parameters.thin_thickness, parameters.thin_mode);
            revolution.start_angle_degrees = -reverse;
            if (parameters.direction == ExtrusionDirection::Reverse) {
                revolution.first_cap_is_start = false;
                revolution.axis_direction.x = -revolution.axis_direction.x;
                revolution.axis_direction.y = -revolution.axis_direction.y;
                revolution.axis_direction.z = -revolution.axis_direction.z;
            }
            if (sketch->owner_container_id != container.id) {
                apply_container_placement(revolution, container.placement);
            }
            revolution.centerlines={parameters.origin_centerline,parameters.centroid_centerline,
                sketch->world_point(0,0),sketch->normal(),container.container_origin.id,sketch->id};
            revolution.centerlines.individual_centroids_enabled=parameters.individual_centroid_centerlines;
            if(sketch->owner_container_id!=container.id) {
                const auto rotation=placement_rotation_matrix_from_euler_degrees({container.placement.rotation_x,container.placement.rotation_y,container.placement.rotation_z});
                revolution.centerlines.origin=placement_transform_point(rotation,{container.placement.x,container.placement.y,container.placement.z},revolution.centerlines.origin);
                revolution.centerlines.normal=placement_transform_direction(rotation,revolution.centerlines.normal);
            }
            primitive = std::move(revolution);
        } else if (container.feature_kind == FeatureKind::TwistedSheet) {
            primitive = twisted_sheet_request(container, boolean_tolerance);
        } else if (container.feature_kind == FeatureKind::Sweep2D) {
            if(!container.sweep2d.reference_valid)throw std::runtime_error("Neplatné reference 2D tažení");
            primitive = sweep2d_request(container, container.sweep_precision.effective());
        } else if (container.feature_kind == FeatureKind::HelicalSweep) {
            if(!container.helical.reference_valid)throw std::runtime_error("Neplatné reference šroubovicového tažení");
            if (container.helical.curve_only) {
                kernel::FeatureGroupRequest datum;
                datum.allow_empty=true;
                primitive=std::move(datum);
            } else {
                primitive=helical_sweep_request(container, container.sweep_precision.effective());
            }
        } else if (container.feature_kind == FeatureKind::Sweep3D) {
            auto resolved_container = container;
            auto& path = resolved_container.sweep3d.path;
            if (path.kind != ConstructionKind::Curve3D ||
                path.curve_points.size() < 2) {
                throw std::runtime_error(
                    "Sweep/Loft requires an ordinary 3D Curve with at least two Points");
            }
            if (resolved_container.sweep3d.profiles.empty()) {
                throw std::runtime_error("Sweep/Loft requires at least one profile Sketch");
            }
            for (std::size_t profile_index = 0;
                 profile_index < resolved_container.sweep3d.profiles.size();
                 ++profile_index) {
                if (!reframe_sweep3d_profile(resolved_container, profile_index)) {
                    throw std::runtime_error(
                        "Sweep/Loft profile references a missing or degenerate path Point");
                }
            }
            zima::kernel::Sweep3DRequest sweep;
            sweep.make_solid=container.sweep3d.result_type!=ProfileResultType::Surface;
            sweep.attachment_endpoints=true;
            sweep.separate_segments = path.curve_type == Curve3DType::Polyline &&
                !path.curve_rounding_enabled;
            sweep.linear_tolerance = container.sweep_precision.effective();
            const auto& thin = container.sweep3d;
            if (thin.result_type == ProfileResultType::Thin) {
                require_positive(thin.thickness, "Tloušťka Sweep/Loftu");
                sweep.thin = true;
                sweep.thin_first = thin.thin_mode == ThinMode::OneSide ? 0.0
                    : thin.thin_mode == ThinMode::OtherSide ? -thin.thickness : -thin.thickness/2;
                sweep.thin_second = thin.thin_mode == ThinMode::OtherSide ? 0.0
                    : thin.thin_mode == ThinMode::OneSide ? thin.thickness : thin.thickness/2;
            }
            const auto path_rotation = path.rotation;
            const auto container_rotation = zima::kernel::Vec3{
                container.placement.rotation_x,
                container.placement.rotation_y,
                container.placement.rotation_z};
            const auto world_point = [&](zima::kernel::Vec3 point) {
                point = rotated_vector(point, path_rotation);
                point = {point.x + path.origin.x, point.y + path.origin.y,
                    point.z + path.origin.z};
                point = rotated_vector(point, container_rotation);
                return zima::kernel::Vec3{
                    point.x + container.placement.x,
                    point.y + container.placement.y,
                    point.z + container.placement.z};
            };
            const auto route = curve3d_route(path);
            for (const auto& station : route.stations) {
                if (!station.active) continue;
                sweep.path_points.push_back(world_point(station.origin));
                sweep.path_point_ids.push_back(station.point_id + (station.incoming ? ":in" : ":out"));
            }
            for (auto segment : route.segments) {
                segment.start=world_point(segment.start);
                segment.end=world_point(segment.end);
                for(auto& point:segment.bezier_control_points)point=world_point(point);
                if(segment.arc_midpoint)segment.arc_midpoint=world_point(*segment.arc_midpoint);
                sweep.path_segments.push_back(std::move(segment));
            }
            fill_sweep_sections(sweep,resolved_container.sweep3d.profiles);
            primitive = std::move(sweep);
        } else if (container.feature_kind == FeatureKind::ImportedStep) {
            zima::kernel::StepRequest step{
                container.imported_step.source_path,
                container.imported_step.component_path,
                container.imported_step.frozen_brep,
                {}, container.id, container.imported_step.topology};
            step.translation = translation;
            step.rotation_degrees = rotation;
            step.allow_invalid_geometry = container.imported_step.allow_invalid_geometry;
            primitive = std::move(step);
        } else if (container.feature_kind == FeatureKind::Fillet) {
            require_default_sketch_feature_placement(container.placement);
            const auto mode = container.edge_treatment.fillet_mode ==
                    EdgeTreatmentParameters::FilletMode::Linear
                ? zima::kernel::FilletRequest::Mode::Linear
                : zima::kernel::FilletRequest::Mode::Constant;
            std::vector<zima::kernel::VertexReference> contour_starts;
            std::vector<zima::kernel::EdgeReference> calculation_edges;
            std::vector<std::size_t> route_edge_counts;
            std::vector<zima::kernel::EdgeTreatmentRouteEndFaces>
                route_end_faces;
            for (std::size_t route = 0;
                 route < container.edge_treatment.routes.size(); ++route) {
                const auto selected_route=actual_edge_treatment_intervals(
                    container.edge_treatment.routes[route]);
                const auto start = route <
                        container.edge_treatment.route_start_vertices.size()
                    ? container.edge_treatment.route_start_vertices[route]
                    : zima::kernel::VertexReference{};
                calculation_edges.insert(calculation_edges.end(),
                    selected_route.begin(),selected_route.end());
                route_edge_counts.push_back(selected_route.size());
                contour_starts.insert(contour_starts.end(),
                    selected_route.size(), start);
                const auto& ends=route<
                        container.edge_treatment.route_end_faces.size()
                    ?container.edge_treatment.route_end_faces[route]
                    :EdgeTreatmentParameters::RouteEndFaces{};
                route_end_faces.push_back({
                    ends.first_vertex,ends.last_vertex,
                    kernel_route_end_mode(ends.first_mode),
                    kernel_route_end_mode(ends.last_mode),
                    ends.first,ends.last});
            }
            primitive = zima::kernel::FilletRequest{
                std::move(calculation_edges),
                mode,
                container.edge_treatment.primary_size,
                container.edge_treatment.secondary_size,
                container.edge_treatment.reverse,
                std::move(contour_starts),
                kernel_calculation_method(
                    container.edge_treatment.calculation_method),
                std::move(route_edge_counts),
                std::move(route_end_faces)};
        } else if (container.feature_kind == FeatureKind::Chamfer) {
            require_default_sketch_feature_placement(container.placement);
            const auto mode = container.edge_treatment.chamfer_mode ==
                    EdgeTreatmentParameters::ChamferMode::TwoDistances
                ? zima::kernel::ChamferRequest::Mode::TwoDistances
                : container.edge_treatment.chamfer_mode ==
                        EdgeTreatmentParameters::ChamferMode::DistanceAngle
                    ? zima::kernel::ChamferRequest::Mode::DistanceAngle
                    : zima::kernel::ChamferRequest::Mode::EqualDistance;
            std::vector<zima::kernel::EdgeReference> calculation_edges;
            std::vector<std::size_t> route_edge_counts;
            std::vector<zima::kernel::EdgeTreatmentRouteEndFaces>
                route_end_faces;
            for(std::size_t route_index=0;
                    route_index<container.edge_treatment.routes.size();
                    ++route_index) {
                const auto& route=container.edge_treatment.routes[route_index];
                const auto selected_route=
                    actual_edge_treatment_intervals(route);
                calculation_edges.insert(calculation_edges.end(),
                    selected_route.begin(),selected_route.end());
                route_edge_counts.push_back(selected_route.size());
                const auto& ends=route_index<
                        container.edge_treatment.route_end_faces.size()
                    ?container.edge_treatment.route_end_faces[route_index]
                    :EdgeTreatmentParameters::RouteEndFaces{};
                route_end_faces.push_back({
                    ends.first_vertex,ends.last_vertex,
                    kernel_route_end_mode(ends.first_mode),
                    kernel_route_end_mode(ends.last_mode),
                    ends.first,ends.last});
            }
            primitive = zima::kernel::ChamferRequest{
                std::move(calculation_edges),
                mode,
                container.edge_treatment.primary_size,
                container.edge_treatment.secondary_size,
                container.edge_treatment.angle_degrees * std::numbers::pi / 180.0,
                container.edge_treatment.flip,
                kernel_calculation_method(
                    container.edge_treatment.calculation_method),
                std::move(route_edge_counts),
                std::move(route_end_faces)};
        } else if (is_solid_state(container.feature_kind)) {
            require_default_sketch_feature_placement(container.placement);
            if(container.combine_mode!=CombineMode::Add)throw std::invalid_argument("Solid state requires an additive history operation.");
            primitive=kernel::SolidStateRequest{container.feature_kind==FeatureKind::RestoreShape,
                container.solid_state.all,container.solid_state.coefficient,container.solid_state.owners};
        } else if (is_sheet_state(container.feature_kind)) {
            require_default_sketch_feature_placement(container.placement);
            if(container.combine_mode!=CombineMode::Add)throw std::invalid_argument("Sheet state is a body history operation.");
            primitive=kernel::SheetStateRequest{container.feature_kind==FeatureKind::Unbend,
                container.sheet_state.all,container.sheet_state.owners,sheet_cut_tolerance(document_precision)};
        } else if (container.feature_kind == FeatureKind::Shell) {
            require_default_sketch_feature_placement(container.placement);
            primitive = zima::kernel::ShellRequest{
                container.shell.selected_faces, container.shell.thickness,container.shell.source_body};
        } else {
            throw std::logic_error("Unsupported Part history feature");
        }
        const double feature_mesh_deflection = container.feature_kind == FeatureKind::ImportedStep
            ? container.imported_step.mesh_deflection.value_or(mesh_deflection) : mesh_deflection;
        if (!std::isfinite(feature_mesh_deflection) || feature_mesh_deflection <= 0)
            throw std::runtime_error("Import mesh deflection must be positive");
        operations.push_back({
            container.id,
            std::move(primitive),
            container.combine_mode == CombineMode::Subtract
                ? zima::kernel::BooleanOperation::Subtract
                : zima::kernel::BooleanOperation::Add,
            container.suppressed ||
                (container.feature_kind==FeatureKind::Bend &&
                    container.bend.angle_degrees==0)||
                (container.feature_kind==FeatureKind::LineBend&&
                    container.line_bend.angle_degrees==0),
            boolean_tolerance,
            feature_mesh_deflection,
        });
        if(container.feature_kind==FeatureKind::Flat) {
            operations.back().sheet_operation=kernel::SheetOperation::Flat;
            operations.back().sheet_thickness=flat_thickness(container,sheet_metal_defaults(*this));
        } else if(container.feature_kind==FeatureKind::Bend) {
            operations.back().sheet_operation=kernel::SheetOperation::Bend;
            operations.back().sheet_thickness=resolved_bend_parameters(container,sheet_metal_defaults(*this)).thickness;
        } else if(container.feature_kind==FeatureKind::LineBend) {
            operations.back().sheet_operation=kernel::SheetOperation::Bend;
            operations.back().sheet_thickness=
                container.line_bend.thickness_override?
                    container.line_bend.thickness:
                    sheet_metal_defaults(*this).thickness_mm.value_or(1.);
        } else if(container.feature_kind==FeatureKind::Revolution&&container.revolution.sheet_metal) {
            operations.back().sheet_operation=kernel::SheetOperation::Revolution;
            operations.back().sheet_thickness=container.revolution.thin_thickness;
        } else if(container.feature_kind==FeatureKind::TwistedSheet) {
            // The generated broad faces carry explicit outer/inner semantic
            // ancestry, so the kernel can classify boundary edges without
            // inferring them from OCCT face order.
            operations.back().sheet_operation=kernel::SheetOperation::Bend;
            operations.back().sheet_thickness=container.twisted_sheet.thickness;
        }
        if(operations.back().sheet_operation!=kernel::SheetOperation::None) {
            kernel::SheetMaterialDefinition material;
            if(container.feature_kind==FeatureKind::TwistedSheet) {
                const auto& p=container.twisted_sheet;
                const double width_sign=p.sheet_attachment&&container.placement.references.size()>=3&&
                    container.placement.references[2].flip?-1.0:1.0;
                material.kind=kernel::SheetMaterialDefinition::Kind::Twist;
                material.owner_id=container.id;material.thickness=p.thickness;
                material.formed_length=p.length;
                material.developed_length=twisted_sheet_developed_length(p);
                material.angle=std::abs(p.angle_degrees)*std::numbers::pi/180;
                material.signed_twist_angle=(p.reverse?-1.0:1.0)*material.angle;
                const kernel::Vec3 rotation{container.placement.rotation_x,
                    container.placement.rotation_y,container.placement.rotation_z};
                material.along=rotated_vector(
                    p.sheet_attachment?kernel::Vec3{0,width_sign,0}:kernel::Vec3{1,0,0},rotation);
                material.tangent=rotated_vector({0,0,1},rotation);
                material.radial=rotated_vector(
                    p.sheet_attachment?kernel::Vec3{-static_cast<double>(p.attachment_material_side),0,0}:kernel::Vec3{0,1,0},rotation);
                const auto center=rotated_vector(p.sheet_attachment
                    ?kernel::Vec3{-p.attachment_material_side*p.thickness/2,width_sign*p.width/2,0}
                    :kernel::Vec3{0,0,0},rotation);
                material.origin={center.x+container.placement.x,
                    center.y+container.placement.y,center.z+container.placement.z};
            } else if(container.feature_kind==FeatureKind::LineBend) {
                const auto sketch=std::ranges::find(sketches,
                    container.line_bend.sketch_id,&sketcher::Sketch::id);
                material=line_bend_material_definition(container,*sketch,
                    sheet_metal_defaults(*this));
            } else {
                const auto sketch_id=container.feature_kind==FeatureKind::Flat?container.flat.sketch_id:
                    container.feature_kind==FeatureKind::Bend?container.bend.sketch_id:container.revolution.sketch_id;
                const auto sketch=std::ranges::find(sketches,sketch_id,&sketcher::Sketch::id);
                material=sheet_material_definition(container,*sketch,operations.back().primitive,sheet_metal_defaults(*this));
            }
            for(const auto& reference:container.placement.references) {
                const auto* parent=find_container(reference.owner_id);
                if(parent&&(parent->feature_kind==FeatureKind::Flat||
                        parent->feature_kind==FeatureKind::Bend||
                        parent->feature_kind==FeatureKind::LineBend||
                        parent->feature_kind==FeatureKind::TwistedSheet||
                        (parent->feature_kind==FeatureKind::Revolution&&parent->revolution.sheet_metal))) {
                    material.parent_owner_id=parent->id;break;
                }
                if(parent&&is_sheet_state(parent->feature_kind)) {
                    // The ordinary reference still belongs to the new state
                    // object. Its persisted child ancestry identifies which
                    // authored material region carries this attachment.
                    for(const auto& previous:operations)if(previous.owner_id!=container.id&&previous.sheet_material&&
                        reference.semantic_key.starts_with("sheet-state:from:"+previous.owner_id+":")) {
                        material.parent_owner_id=previous.owner_id;break;
                    }
                    if(!material.parent_owner_id.empty())break;
                }
            }
            if(material.parent_owner_id.empty())
                for(const auto& owner:history)
                    if(owner.feature_kind==FeatureKind::SheetFromBody)
                        for(const auto& binding:owner.sheet_from_body.child_bindings)
                            if(!binding.detached&&binding.feature_id==container.id)
                                material.parent_owner_id=binding.parent_feature_id;
            if(material.parent_owner_id.empty()&&
                    !container.sheet_profile_binding.parent_id.empty()) {
                const auto* profile=find_container(
                    container.sheet_profile_binding.parent_id);
                const auto driver=profile?std::ranges::find(sketches,
                    profile->sheet_profile.sketch_id,&sketcher::Sketch::id):
                    sketches.end();
                if(profile&&driver!=sketches.end()) {
                    const auto route=sheet_profile_route(*driver,
                        profile->sheet_profile.start_point_id);
                    const auto current=std::ranges::find(route.spans,
                        container.sheet_profile_binding.curve_id,
                        &SheetProfileSpan::curve_id);
                    const auto* master=find_container(
                        profile->sheet_profile.master_feature_id);
                    const auto master_span=master?std::ranges::find(
                        route.spans,master->sheet_profile_binding.curve_id,
                        &SheetProfileSpan::curve_id):route.spans.end();
                    if(current!=route.spans.end()&&
                            master_span!=route.spans.end()&&
                            current!=master_span) {
                        const auto adjacent=current<master_span?
                            std::next(current):std::prev(current);
                        const auto sibling=std::ranges::find_if(history,
                            [&](const auto& candidate) {
                                return candidate.sheet_profile_binding.parent_id==
                                        profile->id&&
                                    candidate.sheet_profile_binding.curve_id==
                                        adjacent->curve_id;
                            });
                        if(sibling!=history.end())
                            material.parent_owner_id=sibling->id;
                    }
                }
            }
            operations.back().sheet_material=std::move(material);
        }
        else if(!sheet_carriers.empty()&&operations.back().operation==kernel::BooleanOperation::Add&&
                !container.is_surface_result()&&
                ((container.feature_kind==FeatureKind::Feature&&container.feature.type==FeatureType::Modeling)||
                 container.feature_kind==FeatureKind::Extrusion||container.feature_kind==FeatureKind::Revolution)) {
            // Ordinary material attached to a sheet region follows that
            // region rigidly during Unbend/Bend Back. Derive this disposable
            // carrier from the resolved placement and native reference; do
            // not re-solve or rewrite the authored container placement.
            std::string parent;
            for(const auto& reference:container.placement.references) {
                if(!reference.instance_path.empty())continue;
                auto carrier=sheet_carriers.find(reference.owner_id);
                if(carrier==sheet_carriers.end()) {
                    const auto* source=find_container(reference.owner_id);
                    if(source&&is_sheet_state(source->feature_kind)) {
                        carrier=std::ranges::find_if(sheet_carriers,[&](const auto& entry) {
                            return reference.semantic_key.starts_with("sheet-state:from:"+entry.first+":");
                        });
                    }
                }
                if(carrier!=sheet_carriers.end()) {
                    const auto& previous=operations[carrier->second];
                    if(!previous.suppressed&&previous.input_error.empty()&&
                            body_history.owner(previous.owner_id)==body_history.owner(container.id))
                        parent=previous.sheet_material->owner_id;
                }
                if(!parent.empty())break;
            }
            if(!parent.empty()) {
                kernel::SheetMaterialDefinition material;
                material.kind=kernel::SheetMaterialDefinition::Kind::Rigid;
                material.owner_id=container.id;material.parent_owner_id=std::move(parent);
                material.origin={container.placement.x,container.placement.y,container.placement.z};
                const kernel::Vec3 rotation{container.placement.rotation_x,
                    container.placement.rotation_y,container.placement.rotation_z};
                material.along=rotated_vector({1,0,0},rotation);
                material.tangent=rotated_vector({0,1,0},rotation);
                material.radial=rotated_vector({0,0,1},rotation);
                operations.back().sheet_material=std::move(material);
            }
        }
        } catch (const std::exception& error) {
            if (!recover_errors) throw;
            zima::kernel::HistoryOperation failed{container.id,
                zima::kernel::FeatureGroupRequest{}, zima::kernel::BooleanOperation::Add,
                container.suppressed, boolean_tolerance, mesh_deflection};
            failed.input_error = error.what();
            operations.push_back(std::move(failed));
        }
    }
    for(auto& operation:operations) {
        const auto* container=find_container(operation.owner_id);
        if(!operation.suppressed&&operation.input_error.empty()&&container&&
                removed_reference_states.contains(operation.owner_id)) {
            const std::string message=
                "A source reference was deleted. Select replacement references in Properties.";
            // A copy has no independent authored operand once its source is
            // removed. Do not pass that structurally incomplete operation to
            // Body-graph validation. Other features are allowed to calculate
            // from their owned definition and last valid frame; any real
            // geometry dependency that is still indispensable will fail at
            // its ordinary operation boundary and recover there.
            if(container->feature_kind==FeatureKind::DerivedCopy&&
                    operation.feature_copy&&
                    operation.feature_copy->source_feature_id.empty()) {
                operation.feature_copy.reset();
                operation.primitive=kernel::FeatureGroupRequest{};
                operation.input_error=message;
            } else operation.reported_error=message;
        }
    }
    if (!body_history.bodies().empty()) {
        validate_body_ownership();
        std::map<std::string, zima::kernel::HistoryOperation> local;
        for (auto& operation : operations) local.emplace(operation.owner_id, std::move(operation));
        auto compiled = body_history.compile([&](const PartHistoryEntry& entry)
                -> std::optional<zima::kernel::HistoryOperation> {
            if (entry.kind != PartHistoryKind::Feature) return std::nullopt;
            const auto* container = find_container(entry.id);
            if (container->feature_kind == FeatureKind::Sketch ||
                container->feature_kind == FeatureKind::SheetProfile ||
                is_mechanics_compound(container->feature_kind))
                return std::nullopt;
            return local.at(entry.id);
        });
        for (auto& operation : compiled) {
            const auto* feature=find_container(operation.owner_id);
            operation.boolean_tolerance = feature&&feature->feature_kind==FeatureKind::SheetTransition
                ? std::min(boolean_tolerance,operation.boolean_tolerance) : boolean_tolerance;
            if (!local.contains(operation.owner_id)) operation.mesh_deflection = mesh_deflection;
        }
        kernel::sheet_branch::assign(compiled);
        return compiled;
    }
    kernel::sheet_branch::assign(operations);
    return operations;
}

namespace {

std::string curve_tangent_key(Curve3DTangentMode mode) {
    switch (mode) {
        case Curve3DTangentMode::PositiveX: return "+x";
        case Curve3DTangentMode::NegativeX: return "-x";
        case Curve3DTangentMode::PositiveY: return "+y";
        case Curve3DTangentMode::NegativeY: return "-y";
        case Curve3DTangentMode::PositiveZ: return "+z";
        case Curve3DTangentMode::NegativeZ: return "-z";
        case Curve3DTangentMode::Automatic: return "automatic";
    }
    return "automatic";
}

Curve3DTangentMode curve_tangent_from_key(const std::string& key) {
    if (key == "+x") return Curve3DTangentMode::PositiveX;
    if (key == "-x") return Curve3DTangentMode::NegativeX;
    if (key == "+y") return Curve3DTangentMode::PositiveY;
    if (key == "-y") return Curve3DTangentMode::NegativeY;
    if (key == "+z") return Curve3DTangentMode::PositiveZ;
    if (key == "-z") return Curve3DTangentMode::NegativeZ;
    if (key == "automatic") return Curve3DTangentMode::Automatic;
    throw std::runtime_error("Invalid 3D-Curve tangent mode");
}

ConstructionObject deserialize_curve_point(
    const nlohmann::json& source, const std::string& parent_id,
    std::unordered_set<std::string>& construction_ids) {
    ConstructionObject point;
    point.id = source.at("id").get<std::string>();
    point.value_locks = source.value("value_locks", std::set<std::string>{});
    point.entity_id = source.at("entity_id").get<std::string>();
    point.entity_parent_id = source.at("entity_parent_id").get<std::string>();
    point.parent_construction_id =
        source.at("parent_construction_id").get<std::string>();
    point.name = source.at("name").get<std::string>();
    if (source.at("type").get<std::string>() != "point" ||
        point.parent_construction_id != parent_id) {
        throw std::runtime_error("3D-Curve children must be Point containers");
    }
    point.kind = ConstructionKind::Point;
    const auto& serialized_origin = source.at("container_origin");
    point.container_origin.id = serialized_origin.at("id").get<std::string>();
    point.container_origin.parent_id =
        serialized_origin.at("parent_id").get<std::string>();
    point.container_origin.name = serialized_origin.at("name").get<std::string>();
    point.container_origin.locked = serialized_origin.at("locked").get<bool>();
    for (const auto& serialized_child : serialized_origin.at("children")) {
        const auto kind = serialized_child.at("kind").get<std::string>();
        point.container_origin.children.push_back({
            serialized_child.at("id").get<std::string>(),
            serialized_child.at("parent_id").get<std::string>(),
            serialized_child.at("name").get<std::string>(),
            kind == "point" ? OriginChildKind::Point
                : kind == "axis" ? OriginChildKind::Axis
                : kind == "plane" ? OriginChildKind::Plane
                : throw std::runtime_error(
                      "Invalid Container Origin child kind"),
            serialized_child.at("key").get<std::string>(),
            serialized_child.at("locked").get<bool>()});
    }
    point.origin = {source.at("x").get<double>(),
                    source.at("y").get<double>(),
                    source.at("z").get<double>()};
    point.rotation = {source.at("rotation_x").get<double>(),
                      source.at("rotation_y").get<double>(),
                      source.at("rotation_z").get<double>()};
    point.rotation_offset_x = source.value("rotation_offset_x", 0.0);
    point.rotation_offset_y = source.value("rotation_offset_y", 0.0);
    point.rotation_offset_z = source.value("rotation_offset_z", 0.0);
    point.absolute_rotation = {
        source.value("absolute_rotation_x", point.rotation.x),
        source.value("absolute_rotation_y", point.rotation.y),
        source.value("absolute_rotation_z", point.rotation.z)};
    point.orientation_back = source.value("orientation_back", false);
    point.orientation_quarter_turns =
        source.value("orientation_quarter_turns", 0);
    point.direction = {source.value("direction_x", 0.0),
                       source.value("direction_y", 0.0),
                       source.value("direction_z", 1.0)};
    point.direction_axis = source.value("direction_axis", "y");
    point.display_size = source.value("display_size", 100.0);
    point.definition = ConstructionDefinition::Absolute;
    const auto definition = source.value("definition", "absolute");
    point.definition = definition == "absolute" ? ConstructionDefinition::Absolute
        : definition == "point_reference"
            ? ConstructionDefinition::PointReference
        : definition == "two_point_axis" ? ConstructionDefinition::TwoPointAxis
        : definition == "axis_reference" ? ConstructionDefinition::AxisReference
        : definition == "three_point_plane"
            ? ConstructionDefinition::ThreePointPlane
        : definition == "plane_reference" ? ConstructionDefinition::PlaneReference
        : throw std::runtime_error("Invalid construction definition");
    point.offset = source.value("offset", 0.0);
    point.reference_valid = source.value("reference_valid", true);
    point.suppressed = source.value("suppressed", false);
    point.curve_tangent = curve_tangent_from_key(
        source.value("curve_tangent", "automatic"));
    point.curve_radius = source.at("curve_radius").get<double>();
    point.curve_tangent_enabled = source.at(
        "curve_tangent_enabled").get<bool>();
    for (const auto& serialized : source.at("references")) {
        point.references.push_back(serialized.get<ConstructionReference>());
    }
    if (point.id.empty() || point.name.empty() ||
        !construction_ids.insert(point.id).second ||
        point.container_origin != create_container_origin(point.id) ||
        point.entity_id != point.container_origin.id + ":point" ||
        point.entity_parent_id != point.container_origin.id ||
        !std::isfinite(point.origin.x) || !std::isfinite(point.origin.y) ||
        !std::isfinite(point.origin.z)) {
        throw std::runtime_error("Invalid 3D-Curve Point container");
    }
    return point;
}

nlohmann::json serialize_curve_point(
    const ConstructionObject& point, const std::string& parent_id,
    std::unordered_set<std::string>& construction_ids) {
    if (point.kind != ConstructionKind::Point ||
        point.parent_construction_id != parent_id || point.id.empty() ||
        point.name.empty() || !construction_ids.insert(point.id).second ||
        point.container_origin != create_container_origin(point.id) ||
        point.entity_id != point.container_origin.id + ":point" ||
        point.entity_parent_id != point.container_origin.id) {
        throw std::runtime_error("Invalid 3D-Curve Point container");
    }
    nlohmann::json origin_children = nlohmann::json::array();
    for (const auto& child : point.container_origin.children) {
        origin_children.push_back({
            {"id", child.id}, {"parent_id", child.parent_id},
            {"name", child.name},
            {"kind", child.kind == OriginChildKind::Point ? "point"
                : child.kind == OriginChildKind::Axis ? "axis" : "plane"},
            {"key", child.key}, {"locked", child.locked}});
    }
    nlohmann::json references = nlohmann::json::array();
    for (const auto& reference : point.references) {
        references.push_back(reference);
    }
    const auto definition = point.definition == ConstructionDefinition::Absolute
        ? "absolute" : point.definition == ConstructionDefinition::PointReference
            ? "point_reference"
        : point.definition == ConstructionDefinition::TwoPointAxis
            ? "two_point_axis"
        : point.definition == ConstructionDefinition::AxisReference
            ? "axis_reference"
        : point.definition == ConstructionDefinition::ThreePointPlane
            ? "three_point_plane" : "plane_reference";
    return {{"id", point.id}, {"value_locks", point.value_locks}, {"entity_id", point.entity_id},
        {"entity_parent_id", point.entity_parent_id},
        {"parent_construction_id", point.parent_construction_id},
        {"name", point.name}, {"type", "point"},
        {"container_origin", {{"id", point.container_origin.id},
            {"parent_id", point.container_origin.parent_id},
            {"name", point.container_origin.name},
            {"locked", point.container_origin.locked},
            {"children", std::move(origin_children)}}},
        {"x", point.origin.x}, {"y", point.origin.y}, {"z", point.origin.z},
        {"rotation_x", point.rotation.x},
        {"rotation_y", point.rotation.y},
        {"rotation_z", point.rotation.z},
        {"rotation_offset_x", point.rotation_offset_x},
        {"rotation_offset_y", point.rotation_offset_y},
        {"rotation_offset_z", point.rotation_offset_z},
        {"absolute_rotation_x", point.absolute_rotation.x},
        {"absolute_rotation_y", point.absolute_rotation.y},
        {"absolute_rotation_z", point.absolute_rotation.z},
        {"orientation_back", point.orientation_back},
        {"orientation_quarter_turns", point.orientation_quarter_turns},
        {"direction_x", point.direction.x},
        {"direction_y", point.direction.y},
        {"direction_z", point.direction.z},
        {"direction_axis", point.direction_axis},
        {"display_size", point.display_size}, {"definition", definition},
        {"references", std::move(references)}, {"offset", point.offset},
        {"reference_valid", point.reference_valid},
        {"suppressed", point.suppressed},
        {"curve_tangent", curve_tangent_key(point.curve_tangent)},
        {"curve_radius", point.curve_radius},
        {"curve_tangent_enabled", point.curve_tangent_enabled}};
}

}  // namespace

std::vector<ConstructionObject> deserialize_construction_objects(
    std::string_view serialized) {
    const auto sources = nlohmann::json::parse(serialized);
    if (!sources.is_array()) {
        throw std::runtime_error("Construction objects must be an array");
    }
    std::vector<ConstructionObject> objects;
    std::unordered_set<std::string> construction_ids;
    for (const auto& source : sources) {
        ConstructionObject object;
        object.id = source.at("id").get<std::string>();
    object.value_locks = source.value("value_locks", std::set<std::string>{});
        object.entity_id = source.at("entity_id").get<std::string>();
        object.entity_parent_id =
            source.at("entity_parent_id").get<std::string>();
        object.parent_construction_id =
            source.value("parent_construction_id", std::string{});
        object.name = source.at("name").get<std::string>();
        const auto type = source.at("type").get<std::string>();
        object.kind = type == "point" ? ConstructionKind::Point
            : type == "curve3d" ? ConstructionKind::Curve3D
            : type == "axis" ? ConstructionKind::Axis
            : type == "plane" ? ConstructionKind::Plane
                               : throw std::runtime_error(
                                     "Invalid construction type");
        const auto& serialized_origin = source.at("container_origin");
        object.container_origin.id =
            serialized_origin.at("id").get<std::string>();
        object.container_origin.parent_id =
            serialized_origin.at("parent_id").get<std::string>();
        object.container_origin.name =
            serialized_origin.at("name").get<std::string>();
        object.container_origin.locked =
            serialized_origin.at("locked").get<bool>();
        for (const auto& serialized_child :
             serialized_origin.at("children")) {
            const auto kind = serialized_child.at("kind").get<std::string>();
            object.container_origin.children.push_back({
                serialized_child.at("id").get<std::string>(),
                serialized_child.at("parent_id").get<std::string>(),
                serialized_child.at("name").get<std::string>(),
                kind == "point" ? OriginChildKind::Point
                    : kind == "axis" ? OriginChildKind::Axis
                    : kind == "plane" ? OriginChildKind::Plane
                    : throw std::runtime_error(
                          "Invalid Container Origin child kind"),
                serialized_child.at("key").get<std::string>(),
                serialized_child.at("locked").get<bool>()});
        }
        if (object.container_origin != create_container_origin(object.id) ||
            object.entity_id.empty() || object.entity_id == object.id ||
            (object.kind == ConstructionKind::Point &&
             object.entity_id != object.container_origin.id + ":point") ||
            (object.kind != ConstructionKind::Point &&
             object.entity_id != object.id + ":entity") ||
            object.entity_parent_id != (object.kind == ConstructionKind::Point
                ? object.container_origin.id : object.id)) {
            throw std::runtime_error("Invalid construction Container Origin");
        }
        object.origin = {source.at("x").get<double>(),
                         source.at("y").get<double>(),
                         source.at("z").get<double>()};
        object.rotation = {source.at("rotation_x").get<double>(),
                           source.at("rotation_y").get<double>(),
                           source.at("rotation_z").get<double>()};
        object.rotation_offset_x = source.value("rotation_offset_x", 0.0);
        object.rotation_offset_y = source.value("rotation_offset_y", 0.0);
        object.rotation_offset_z = source.value("rotation_offset_z", 0.0);
        object.absolute_rotation = {
            source.value("absolute_rotation_x", object.rotation.x),
            source.value("absolute_rotation_y", object.rotation.y),
            source.value("absolute_rotation_z", object.rotation.z)};
        object.orientation_back = source.value("orientation_back", false);
        object.orientation_quarter_turns = source.value(
            "orientation_quarter_turns", 0);
        object.direction = {source.at("direction_x").get<double>(),
                            source.at("direction_y").get<double>(),
                            source.at("direction_z").get<double>()};
        object.direction_axis = source.value("direction_axis", "y");
        if (object.direction_axis != "x" && object.direction_axis != "y" &&
            object.direction_axis != "z") {
            throw std::runtime_error("Invalid construction direction_axis");
        }
        object.display_size = source.at("display_size").get<double>();
        const auto axis_mode = source.at("axis_extent_mode").get<std::string>();
        object.axis_extent_mode = axis_mode == "one_side" ? AxisExtentMode::OneSide
            : axis_mode == "two_sides" ? AxisExtentMode::TwoSides
            : axis_mode == "symmetric" ? AxisExtentMode::Symmetric
            : throw std::runtime_error("Invalid construction axis extent mode");
        object.axis_reverse_length = source.at("axis_reverse_length").get<double>();
        if (!std::isfinite(object.axis_reverse_length) || object.axis_reverse_length < 0.0)
            throw std::runtime_error("Invalid construction axis reverse length");
        for (std::size_t i=0; i<2; ++i) {
            const auto& end = source.at("axis_ends").at(i);
            auto& value = object.axis_ends[i];
            value.up_to = end.at("up_to").get<bool>();
            value.resolved_length = end.at("resolved_length").get<double>();
            value.target = {end.at("instance_path").get<std::string>(),
                end.at("owner_id").get<std::string>(), end.at("semantic_key").get<std::string>()};
            if (!std::isfinite(value.resolved_length) || value.resolved_length <= 0)
                throw std::runtime_error("Invalid construction axis reverse length");
        }
        const auto& endpoints = source.at("axis_endpoints");
        if (object.kind == ConstructionKind::Axis &&
            (endpoints.at("parent_id") != object.entity_id ||
             endpoints.at("start") != "axis:point:start" ||
             endpoints.at("end") != "axis:point:end"))
            throw std::runtime_error("Invalid construction axis endpoint ancestry");
        object.base_plane_auto = source.at("base_plane_auto").get<bool>();
        const auto base_plane = source.value("base_plane", "yz");
        object.base_plane = base_plane == "xy" ? LocalDatumPlane::XY
            : base_plane == "xz" ? LocalDatumPlane::XZ
            : base_plane == "yz" ? LocalDatumPlane::YZ
            : throw std::runtime_error("Invalid construction base_plane");
        const auto definition = source.at("definition").get<std::string>();
        object.definition = definition == "absolute"
            ? ConstructionDefinition::Absolute
            : definition == "point_reference"
                ? ConstructionDefinition::PointReference
            : definition == "two_point_axis"
                ? ConstructionDefinition::TwoPointAxis
            : definition == "axis_reference"
                ? ConstructionDefinition::AxisReference
            : definition == "three_point_plane"
                ? ConstructionDefinition::ThreePointPlane
            : definition == "plane_reference"
                ? ConstructionDefinition::PlaneReference
            : throw std::runtime_error("Invalid construction definition");
        object.offset = source.at("offset").get<double>();
        // The entity center is derived from persisted calculated data. Restore
        // it without resolving references or discarding a missing-reference
        // diagnostic when a native document is opened or queried by the CLI.
        if (object.kind == ConstructionKind::Plane) {
            object.entity_origin = object.origin;
            if (std::abs(object.offset) > 1.0e-12)
                object.entity_origin = {object.origin.x + object.direction.x * object.offset,
                    object.origin.y + object.direction.y * object.offset,
                    object.origin.z + object.direction.z * object.offset};
        }
        object.reference_valid = source.at("reference_valid").get<bool>();
        object.suppressed = source.at("suppressed").get<bool>();
        for (const auto& value : source.at("references")) {
            object.references.push_back(value.get<ConstructionReference>());
        }
        if (object.kind == ConstructionKind::Curve3D) {
            object.curve_rounding_enabled = source.at("curve_rounding_enabled").get<bool>();
        }
        const auto curve_type = source.value("curve_type", "polyline");
        object.curve_type = curve3d_type_from_key(curve_type);
        if(object.curve_type==Curve3DType::Arc) {
            const auto& n=source.at("curve_start_normal");
            object.curve_start_normal={n.at(0).get<double>(),n.at(1).get<double>(),n.at(2).get<double>()};
        }
        object.curve_tangent = curve_tangent_from_key(
            source.value("curve_tangent", "automatic"));
        for (const auto& point :
             source.value("curve_points", nlohmann::json::array())) {
            object.curve_points.push_back(deserialize_curve_point(
                point, object.id, construction_ids));
        }

        const double direction_length = std::sqrt(
            object.direction.x * object.direction.x +
            object.direction.y * object.direction.y +
            object.direction.z * object.direction.z);
        if (object.id.empty() || object.entity_id.empty() ||
            object.entity_id == object.id || object.name.empty() ||
            !object.parent_construction_id.empty() ||
            !construction_ids.insert(object.id).second ||
            !std::isfinite(object.origin.x) || !std::isfinite(object.origin.y) ||
            !std::isfinite(object.origin.z) ||
            !std::isfinite(object.rotation.x) ||
            !std::isfinite(object.rotation.y) ||
            !std::isfinite(object.rotation.z) ||
            !std::isfinite(object.absolute_rotation.x) ||
            !std::isfinite(object.absolute_rotation.y) ||
            !std::isfinite(object.absolute_rotation.z) ||
            object.orientation_quarter_turns < 0 ||
            object.orientation_quarter_turns > 3 ||
            !std::isfinite(direction_length) ||
            ((object.kind == ConstructionKind::Axis ||
              object.kind == ConstructionKind::Plane) &&
             direction_length <= 0.0) ||
            !object.valid_display_extent() ||
            (object.axis_extent_mode != AxisExtentMode::OneSide &&
             object.axis_extent_mode != AxisExtentMode::TwoSides &&
             object.axis_extent_mode != AxisExtentMode::Symmetric)) {
            throw std::runtime_error("Invalid construction object");
        }
        if (object.kind != ConstructionKind::Curve3D &&
            !object.curve_points.empty()) {
            throw std::runtime_error(
                "Only a 3D-Curve may own nested Point containers");
        }


        objects.push_back(std::move(object));
    }
    return objects;
}

std::string serialize_construction_objects(
    const std::vector<ConstructionObject>& objects) {
    nlohmann::json serialized = nlohmann::json::array();
    std::unordered_set<std::string> construction_ids;
    for (const auto& object : objects) {
        const double direction_length = std::sqrt(
            object.direction.x * object.direction.x +
            object.direction.y * object.direction.y +
            object.direction.z * object.direction.z);
        if (object.id.empty() || object.entity_id.empty() || object.name.empty() ||
            !object.parent_construction_id.empty() ||
            !construction_ids.insert(object.id).second ||
            !std::isfinite(object.origin.x) || !std::isfinite(object.origin.y) ||
            !std::isfinite(object.origin.z) ||
            !std::isfinite(object.rotation.x) ||
            !std::isfinite(object.rotation.y) ||
            !std::isfinite(object.rotation.z) ||
            !std::isfinite(object.absolute_rotation.x) ||
            !std::isfinite(object.absolute_rotation.y) ||
            !std::isfinite(object.absolute_rotation.z) ||
            object.orientation_quarter_turns < 0 ||
            object.orientation_quarter_turns > 3 ||
            !std::isfinite(direction_length) ||
            ((object.kind == ConstructionKind::Axis ||
              object.kind == ConstructionKind::Plane) &&
             direction_length <= 0.0) ||
            !object.valid_display_extent() ||
            (object.axis_extent_mode != AxisExtentMode::OneSide &&
             object.axis_extent_mode != AxisExtentMode::TwoSides &&
             object.axis_extent_mode != AxisExtentMode::Symmetric)) {
            throw std::runtime_error("Invalid construction object");
        }
        if (object.kind != ConstructionKind::Curve3D &&
            !object.curve_points.empty()) {
            throw std::runtime_error(
                "Only a 3D-Curve may own nested Point containers");
        }

        if (object.container_origin != create_container_origin(object.id) ||
            (object.kind == ConstructionKind::Point &&
             object.entity_id != object.container_origin.id + ":point") ||
            (object.kind != ConstructionKind::Point &&
             object.entity_id != object.id + ":entity") ||
            object.entity_parent_id != (object.kind == ConstructionKind::Point
                ? object.container_origin.id : object.id)) {
            throw std::runtime_error("Invalid construction Container Origin");
        }
        nlohmann::json origin_children = nlohmann::json::array();
        for (const auto& child : object.container_origin.children) {
            origin_children.push_back({
                {"id", child.id}, {"parent_id", child.parent_id},
                {"name", child.name},
                {"kind", child.kind == OriginChildKind::Point ? "point"
                    : child.kind == OriginChildKind::Axis ? "axis" : "plane"},
                {"key", child.key}, {"locked", child.locked}});
        }
        nlohmann::json references = nlohmann::json::array();
        for (const auto& reference : object.references) {
            if (reference.owner_id.empty() || reference.semantic_key.empty()) {
                throw std::runtime_error("Invalid construction reference");
            }
            references.push_back(reference);
        }
        nlohmann::json axis_ends = nlohmann::json::array();
        for (const auto& end : object.axis_ends)
            axis_ends.push_back({{"up_to",end.up_to},{"resolved_length",end.resolved_length},
                {"instance_path",end.target.instance_path},{"owner_id",end.target.owner_id},
                {"semantic_key",end.target.semantic_key}});
        nlohmann::json curve_points = nlohmann::json::array();
        for (const auto& point : object.curve_points) {
            curve_points.push_back(serialize_curve_point(
                point, object.id, construction_ids));
        }
        const auto definition = object.definition ==
                ConstructionDefinition::Absolute ? "absolute"
            : object.definition == ConstructionDefinition::PointReference
                ? "point_reference"
            : object.definition == ConstructionDefinition::TwoPointAxis
                ? "two_point_axis"
            : object.definition == ConstructionDefinition::AxisReference
                ? "axis_reference"
            : object.definition == ConstructionDefinition::ThreePointPlane
                ? "three_point_plane" : "plane_reference";
        serialized.push_back({
            {"id", object.id}, {"value_locks", object.value_locks}, {"entity_id", object.entity_id},
            {"entity_parent_id", object.entity_parent_id},
            {"parent_construction_id", object.parent_construction_id},
            {"name", object.name},
            {"type", object.kind == ConstructionKind::Point ? "point"
                : object.kind == ConstructionKind::Curve3D ? "curve3d"
                : object.kind == ConstructionKind::Axis ? "axis" : "plane"},
            {"container_origin", {
                {"id", object.container_origin.id},
                {"parent_id", object.container_origin.parent_id},
                {"name", object.container_origin.name},
                {"locked", object.container_origin.locked},
                {"children", std::move(origin_children)}}},
            {"x", object.origin.x}, {"y", object.origin.y},
            {"z", object.origin.z},
            {"rotation_x", object.rotation.x},
            {"rotation_y", object.rotation.y},
            {"rotation_z", object.rotation.z},
            {"rotation_offset_x", object.rotation_offset_x},
            {"rotation_offset_y", object.rotation_offset_y},
            {"rotation_offset_z", object.rotation_offset_z},
            {"absolute_rotation_x", object.absolute_rotation.x},
            {"absolute_rotation_y", object.absolute_rotation.y},
            {"absolute_rotation_z", object.absolute_rotation.z},
            {"orientation_back", object.orientation_back},
            {"orientation_quarter_turns", object.orientation_quarter_turns},
            {"direction_x", object.direction.x},
            {"direction_y", object.direction.y},
            {"direction_z", object.direction.z},
            {"direction_axis", object.direction_axis},
            {"base_plane_auto", object.base_plane_auto},
            {"base_plane", object.base_plane == LocalDatumPlane::XY ? "xy"
                : object.base_plane == LocalDatumPlane::XZ ? "xz" : "yz"},
            {"display_size", object.display_size}, {"definition", definition},
            {"axis_extent_mode", object.axis_extent_mode == AxisExtentMode::TwoSides ? "two_sides"
                : object.axis_extent_mode == AxisExtentMode::Symmetric ? "symmetric" : "one_side"},
            {"axis_reverse_length", object.axis_reverse_length},
            {"axis_ends", std::move(axis_ends)},
            {"axis_endpoints", {{"parent_id", object.entity_id},
                {"start", "axis:point:start"}, {"end", "axis:point:end"}}},
            {"references", std::move(references)}, {"offset", object.offset},
            {"reference_valid", object.reference_valid},
            {"suppressed", object.suppressed},
            {"curve_rounding_enabled", object.curve_rounding_enabled},
            {"curve_type", curve3d_type_key(object.curve_type)},
            {"curve_tangent", curve_tangent_key(object.curve_tangent)},
            {"curve_points", std::move(curve_points)}});
        if(object.curve_type==Curve3DType::Arc)serialized.back()["curve_start_normal"]=
            {object.curve_start_normal.x,object.curve_start_normal.y,object.curve_start_normal.z};
    }
    return serialized.dump();
}

PartDocument PartDocument::load(
    const std::filesystem::path& path,
    std::vector<zima::kernel::BodyResult>* calculated_boundaries,
    NativeCalculatedCachePtr* native_cache) {
    NativeIoProfile profile("Part load");
    NativeReadCapture::observe(path);profile.phase("read capture");
    std::optional<NativeCalculatedCache> cached;
    CacheStorageSharedStrings shared_strings;
    CacheStorageSharedArrays shared_arrays;
    auto root=read_part_ini(path,native_cache?&cached:nullptr,&shared_strings,&shared_arrays);
    profile.phase("read native data");
    std::vector<zima::kernel::BodyResult> private_boundaries;
    auto* loaded=calculated_boundaries?calculated_boundaries:
        native_cache?&private_boundaries:nullptr;
    const CacheStorageStringScope cache_strings_scope(&shared_strings,&shared_arrays);
    auto document=from_serialized(root,loaded);profile.phase("reconstruction and validation");
    if(native_cache) {
        if(cached&&loaded&&!loaded->empty()) {
            cached->operation_count=loaded->size();
            cached->final_source_fingerprint=loaded->back().source_fingerprint;
            *native_cache=std::make_shared<const NativeCalculatedCache>(
                std::move(*cached));
        } else native_cache->reset();
    }
    return document;
}
PartDocument PartDocument::from_serialized(const nlohmann::json& root,
    std::vector<zima::kernel::BodyResult>* calculated_boundaries) {
    if (root.value("format","")!="zima-cad-cpp" || root.value("type","")!="part")
        throw std::runtime_error("Unsupported ZIMA-CAD Part document format");
    const auto conversion=PartFormatConversion::plan(root);
    NativeIoProfile profile("Part reconstruction");
    const auto& calculated_cache=root.at("calculated_boundaries");
    if (!calculated_cache.empty() && root.at("calculation_definition_fingerprint") !=
            calculation_definition_fingerprint(root)) {
        throw std::runtime_error("Calculated history boundary does not match its parameters");
    }
    conversion.validate_source(root);
    profile.phase("definition fingerprint");
    PartDocument document;
    std::set<std::string> failed_containers;
    const auto collect_failed=[&](const nlohmann::json& boundary) {
        for(const auto& [owner,error]:boundary.value("calculation_errors",std::map<std::string,std::string>{}))
            failed_containers.insert(owner);
    };
    if(calculated_cache.is_array())for(const auto& boundary:calculated_cache)collect_failed(boundary);
    else if(calculated_cache.is_object()&&known_final_body_cache_format(
            calculated_cache.value("format",std::string{})))
        collect_failed(calculated_cache.at("final"));
    document.document_id = root.at("document_id").get<std::string>();
    document.name = root.at("name").get<std::string>();
    if(root.contains("bending_tool_default")&&!root.at("bending_tool_default").is_null())
        document.bending_tool_default=parse_bending_tool(root.at("bending_tool_default").dump());
    document.reference_errors=root.at("reference_errors").get<decltype(document.reference_errors)>();
    document.removed_reference_states=root.value("removed_reference_states",decltype(document.removed_reference_states){});
    document.body_history = BodyHistoryGraph::from_serialized(root.at("body_history").dump());
    document.user_parameters =
        root.at("user_parameters").get<std::map<std::string, std::string>>();
    document.user_parameter_order =
        root.at("user_parameter_order").get<std::vector<std::string>>();
    document.user_parameter_labels = root.at("user_parameter_labels").get<
        decltype(document.user_parameter_labels)>();
    document.user_parameter_values = root.at("user_parameter_values").get<
        decltype(document.user_parameter_values)>();
    document.relations = root.at("relations").get<std::string>();
    static_cast<void>(RelationProgram(document.relations));
    document.document_units = root.at("document_units").get<decltype(document.document_units)>();
    document.document_precision = root.at("document_precision").get<decltype(document.document_precision)>();
    document.physical_parameters = root.at("physical_parameters").get<decltype(document.physical_parameters)>();
    document.physical_parameter_units = root.at("physical_parameter_units").get<decltype(document.physical_parameter_units)>();
    document.material_parameter_descriptions = root.at("material_parameter_descriptions").get<decltype(document.material_parameter_descriptions)>();
    document.family=family_document_from_json(root.at("family"));
    document.family_table = root.at("family_table").get<std::string>();
    document.named_views = root.value("named_views", std::string("[]"));
    document.sketch_views = parse_sketch_views(root.value("sketch_views", std::string("{}")));
    static_cast<void>(zima::document::parse_named_views(document.named_views));
    document.sections = parse_sections(root.value("sections",nlohmann::json::array()).dump());
    document.measurements = parse_measurements(root.value("measurements",nlohmann::json::array()).dump());
    document.symbol_annotations=symbols::placements_from_json(root.value("symbol_annotations",nlohmann::json::array()));
    if(const auto definition=root.value("symbol_editor_definition",nlohmann::json{});!definition.is_null())
        document.symbol_editor_definition=definition.get<std::string>();
    document.form_outward=root.value("form_outward",false);
    document.form_corner_finish=root.value("form_corner_finish",false);
    document.body_properties = parse_body_properties(root.at("body_properties").dump());
    document.flexibility=flexibility_definitions_from_json(root.at("flexibility"));
    document.dimension_layouts=zima::document::dimension_layouts_from_json(root.value("dimension_layouts",nlohmann::json::array()));
    document.dimension_identifiers = DimensionIdentifiers::from_serialized(root.at("dimension_identifiers").dump());
    document.body_color = root.at("body_color").get<std::string>();
    document.appearance = deserialize_appearance(root.value("appearance",std::string("{}")));
    document.face_colors = root.value("face_colors",
        std::map<std::string, std::string>{});
    document.surface_wire_visibility = root.value("surface_wire_visibility",
        std::map<std::string, bool>{});
    const auto& source_history = root.at("history");
    if (!source_history.is_array()) {
        throw std::runtime_error("Document history must be an array");
    }
    std::unordered_set<std::string> container_ids;
    std::unordered_set<std::string> construction_ids;
    for (const auto& source : source_history) {
        const std::string type = source.at("type").get<std::string>();
        if (type != "sketch" && type != "extrusion" && type != "feature" &&
            type != "revolution" && type != "sweep3d" && type != "helical_sweep" && type != "sweep2d" &&
            type != "imported_step" &&
            type != "fillet" && type != "chamfer" &&
            type != "derived_copy" && type != "shell" && type != "twisted_sheet" && type != "sheet_transition" && type != "boundary_surface" && type != "surface_sewing" && type != "surface_thicken" && type != "surface_intersection" && type != "surface_trim" && type != "general_surface" && type != "unbend" && type != "bend_back" && type != "straighten" && type != "restore_shape" &&
            type != "flat" && type != "sheet_from_body" && type != "sheet_profile" && type != "bend" && type != "line_bend" && type != "holes" && type != "hole" && type != "thread" && type != "shaft_thread" &&
            type != "drill_point" && type != "sheet_form" && type != "loft" && type != "mech_keyway" && type != "mech_groove" && type != "mech_spline" && type != "mech_gear" && type != "mech_v_pulley") {
            throw std::runtime_error("Unsupported history feature type");
        }
        HistoryContainer container;
        container.feature_kind = type == "sketch" ? FeatureKind::Sketch
            : type == "feature" ? FeatureKind::Feature
            : type == "extrusion" ? FeatureKind::Extrusion
            : type == "revolution" ? FeatureKind::Revolution
            : type == "sweep2d" ? FeatureKind::Sweep2D
            : type == "helical_sweep" ? FeatureKind::HelicalSweep
            : type == "sweep3d" ? FeatureKind::Sweep3D
            : type == "imported_step" ? FeatureKind::ImportedStep
            : type == "fillet" ? FeatureKind::Fillet
            : type == "chamfer" ? FeatureKind::Chamfer
            : type == "shell" ? FeatureKind::Shell
            : type == "twisted_sheet" ? FeatureKind::TwistedSheet
            : type == "sheet_transition" ? FeatureKind::SheetTransition
            : type == "boundary_surface" ? FeatureKind::BoundarySurface
            : type == "sheet_form" ? FeatureKind::SheetForm
            : type == "surface_thicken" ? FeatureKind::SurfaceThicken
            : type == "surface_sewing" ? FeatureKind::SurfaceSewing
            : type == "surface_trim" ? FeatureKind::SurfaceTrim
            : type == "surface_intersection" ? FeatureKind::SurfaceIntersection
            : type == "loft" ? FeatureKind::Loft
            : type == "general_surface" ? FeatureKind::GeneralSurface
            : type == "flat" ? FeatureKind::Flat
            : type == "sheet_from_body" ? FeatureKind::SheetFromBody
            : type == "sheet_profile" ? FeatureKind::SheetProfile
            : type == "mech_keyway" ? FeatureKind::MechKeyway
            : type == "mech_v_pulley" ? FeatureKind::MechVPulley
            : type == "mech_groove" ? FeatureKind::MechGroove
            : type == "mech_spline" ? FeatureKind::MechSpline
            : type == "mech_gear" ? FeatureKind::MechGear
            : type == "unbend" ? FeatureKind::Unbend
            : type == "straighten" ? FeatureKind::Straighten
            : type == "restore_shape" ? FeatureKind::RestoreShape
            : type == "derived_copy" ? FeatureKind::DerivedCopy
            : type == "bend_back" ? FeatureKind::BendBack
            : type == "bend" ? FeatureKind::Bend
            : type == "line_bend" ? FeatureKind::LineBend
            : type == "holes" ? FeatureKind::Holes
            : type == "hole" ? FeatureKind::Hole
            : type == "shaft_thread" ? FeatureKind::ShaftThread
            : type == "thread" ? FeatureKind::Thread
            : FeatureKind::DrillPoint;
        if(container.feature_kind==FeatureKind::DerivedCopy)container.derived_copy=source.at("derived_copy").get<DerivedCopyParameters>();
        container.id = source.at("id").get<std::string>();
        container.value_locks = source.value("value_locks", std::set<std::string>{});
        container.feature_id = source.at("feature_id").get<std::string>();
        container.feature_parent_id =
            source.at("feature_parent_id").get<std::string>();
        container.name = source.at("name").get<std::string>();
        container.origin_point_visible=source.at("origin_point_visible").get<bool>();
        container.origin_text_visible=source.at("origin_text_visible").get<bool>();
        if(container.feature_kind==FeatureKind::Sweep2D || container.feature_kind==FeatureKind::Sweep3D || container.feature_kind==FeatureKind::HelicalSweep || container.feature_kind==FeatureKind::Loft) {
            const auto& precision=source.at("sweep_precision");
            container.sweep_precision.default_tolerance=precision.at("default_mm").get<double>();
            if(!precision.at("custom_mm").is_null())container.sweep_precision.custom_tolerance=precision.at("custom_mm").get<double>();
            static_cast<void>(container.sweep_precision.effective());
        }
        if (container.id.empty() || !container_ids.insert(container.id).second) {
            throw std::runtime_error("History container IDs must be non-empty and unique");
        }
        if (container.name.empty()) {
            throw std::runtime_error("History container name must not be empty");
        }
        if (container.feature_id.empty() || container.feature_id == container.id ||
            container.feature_parent_id != container.id) {
            throw std::runtime_error("History feature ID must be distinct and non-empty");
        }
        const auto& serialized_origin = source.at("container_origin");
        container.container_origin.id =
            serialized_origin.at("id").get<std::string>();
        container.container_origin.parent_id =
            serialized_origin.at("parent_id").get<std::string>();
        container.container_origin.name =
            serialized_origin.at("name").get<std::string>();
        container.container_origin.locked =
            serialized_origin.at("locked").get<bool>();
        for (const auto& child : serialized_origin.at("children")) {
            const std::string kind = child.at("kind").get<std::string>();
            container.container_origin.children.push_back({
                child.at("id").get<std::string>(),
                child.at("parent_id").get<std::string>(),
                child.at("name").get<std::string>(),
                kind == "point" ? OriginChildKind::Point
                    : kind == "axis" ? OriginChildKind::Axis
                    : kind == "plane" ? OriginChildKind::Plane
                    : throw std::runtime_error("Invalid history Container Origin child kind"),
                child.at("key").get<std::string>(),
                child.at("locked").get<bool>()});
        }
        if (container.container_origin != create_container_origin(container.id)) {
            throw std::runtime_error("Invalid history Container Origin");
        }
        const std::string combine = source.value("combine", "add");
        if (combine != "add" && combine != "subtract") {
            throw std::runtime_error("Invalid history combination mode");
        }
        container.combine_mode = combine == "subtract"
            ? CombineMode::Subtract : CombineMode::Add;
        container.suppressed = source.at("suppressed").get<bool>();
        if(source.contains("mech_keyway_binding")) {
            const auto& binding=source.at("mech_keyway_binding");
            container.mech_keyway_binding.parent_id=binding.at("parent_id");
            container.mech_keyway_binding.role=binding.at("role");
            if(container.mech_keyway_binding.parent_id.empty()||container.mech_keyway_binding.role.empty())
                throw std::runtime_error("Invalid MECH child binding");
        }
        if(container.feature_kind==FeatureKind::MechKeyway)
            container.mech_keyway=load_mech_keyway(source.at("mech_keyway"));
        if(container.feature_kind==FeatureKind::MechVPulley)
            container.mech_v_pulley=load_mech_v_pulley(source.at("mech_v_pulley"));
        if(container.feature_kind==FeatureKind::MechGroove)
            container.mech_groove=load_mech_groove(source.at("mech_groove"));
        if(source.contains("mech_spline_binding")) {
            const auto& binding=source.at("mech_spline_binding");
            container.mech_spline_binding.parent_id=binding.at("parent_id");
            container.mech_spline_binding.role=binding.at("role");
            if(container.mech_spline_binding.parent_id.empty()||container.mech_spline_binding.role.empty()||
                    !container.mech_keyway_binding.parent_id.empty())
                throw std::runtime_error("Invalid MECH child binding");
        }
        if(container.feature_kind==FeatureKind::MechSpline) {
            container.mech_spline=load_mech_spline(source.at("mech_spline"));
            container.feature=load_feature_parameters(source.at("spline_tool"));
        }
        if(source.contains("mech_gear_binding")) {
            const auto& binding=source.at("mech_gear_binding");
            container.mech_gear_binding.parent_id=binding.at("parent_id");
            container.mech_gear_binding.role=binding.at("role");
            if(container.mech_gear_binding.parent_id.empty()||container.mech_gear_binding.role.empty()||
                    !container.mech_keyway_binding.parent_id.empty()||!container.mech_spline_binding.parent_id.empty())
                throw std::runtime_error("Invalid MECH child binding");
        }
        if(container.feature_kind==FeatureKind::MechGear) {
            container.mech_gear=load_mech_gear(source.at("mech_gear"));
            container.feature=load_feature_parameters(source.at("gear_widths"));
        }
        if (const auto binding = source.value(
                "sheet_profile_binding", nlohmann::json{});
                !binding.empty()) {
            container.sheet_profile_binding.parent_id =
                binding.at("parent_id").get<std::string>();
            container.sheet_profile_binding.curve_id =
                binding.at("curve_id").get<std::string>();
            container.sheet_profile_binding.reversed =
                binding.at("reversed").get<bool>();
            if(!binding.at("width").is_null())
                container.sheet_profile_binding.width=load_feature_parameters(binding.at("width"));
            if (container.sheet_profile_binding.parent_id.empty() ||
                container.sheet_profile_binding.curve_id.empty() ||
                (container.feature_kind != FeatureKind::Flat &&
                 container.feature_kind != FeatureKind::Bend)) {
                throw std::runtime_error(
                    "Invalid Sheet Profile child binding");
            }
        }
        if(container.feature_kind==FeatureKind::DerivedCopy) {
            // The copy codec above owns these parameters.
        } else if (container.feature_kind == FeatureKind::Sketch) {
            // Sketch geometry is persisted in PartDocument::sketches and
            // linked through Sketch::owner_container_id.
        } else if (is_solid_state(container.feature_kind)) {
            const auto& definition=source.at("solid_state");
            container.solid_state.all=definition.at("all");
            container.solid_state.coefficient=definition.at("coefficient");
            container.solid_state.owners=definition.at("owners").get<std::vector<std::string>>();
        } else if (is_sheet_state(container.feature_kind)) {
            const auto& definition=source.at("sheet_state");
            container.sheet_state.all=definition.at("all");
            container.sheet_state.owners=definition.at("owners").get<std::vector<std::string>>();
        } else if (container.feature_kind == FeatureKind::SheetFromBody) {
            const auto& definition=source.at("sheet_from_body");
            if(definition.value("version",0)!=2)
                throw std::runtime_error("Invalid Sheet from Body definition");
            container.sheet_from_body.boundary_source_inputs=
                definition.at("boundary_source_inputs").get<std::string>();
            if(!definition.at("boundary_graph").is_null()) {
                static_cast<void>(load_viewer_reference_geometry(definition.at("boundary_graph")));
                container.sheet_from_body.boundary_graph=definition.at("boundary_graph").dump();
            }
            container.sheet_from_body.generated_features=
                definition.at("generated_features").get<std::vector<std::string>>();
            for(const auto& binding:definition.at("child_bindings"))
                container.sheet_from_body.child_bindings.push_back(
                    load_sheet_source_binding(binding));
            if(container.sheet_from_body.boundary_graph.empty()&&
                    std::ranges::any_of(container.sheet_from_body.child_bindings,[](const auto& binding) {
                        return !binding.detached&&!binding.root;
                    }))throw std::runtime_error("Invalid Sheet from Body definition");
            container.sheet_from_body.source_body_id=
                definition.at("source_body_id").get<std::string>();
            container.sheet_from_body.source_face=
                load_sheet_source_face_binding(definition.at("source_face"));
            for(const auto& face:definition.at("included_faces"))
                container.sheet_from_body.included_faces.push_back(
                    load_sheet_source_face_binding(face));
            container.sheet_from_body.rip_sketches=
                definition.at("rip_sketches").get<std::vector<std::string>>();
            container.sheet_from_body.thickness=
                definition.at("thickness").get<double>();
            container.sheet_from_body.thickness_override=
                definition.at("thickness_override").get<bool>();
            container.sheet_from_body.replaces_body=
                definition.at("replaces_body").get<bool>();
            if(container.sheet_from_body.source_body_id.empty()||
               !std::isfinite(container.sheet_from_body.thickness)||
               container.sheet_from_body.thickness<.001||
               container.sheet_from_body.thickness>1000000)
                throw std::runtime_error(
                    "Invalid Sheet from Body definition");
        } else if (is_mechanics_compound(container.feature_kind) || container.feature_kind == FeatureKind::MechGroove || container.feature_kind == FeatureKind::MechVPulley) {
            // The typed MECH codec above owns this compound definition.
        } else if (container.feature_kind == FeatureKind::SheetProfile) {
            const auto& definition = source.at("sheet_profile");
            auto& profile = container.sheet_profile;
            profile.sketch_id = definition.at("sketch_id").get<std::string>();
            profile.start_point_id =
                definition.at("start_point_id").get<std::string>();
            profile.master_feature_id =
                definition.at("master_feature_id").get<std::string>();
            profile.width = load_feature_parameters(definition.at("width"));
            profile.thickness = definition.at("thickness").get<double>();
            profile.thickness_override =
                definition.at("thickness_override").get<bool>();
            profile.material_side = definition.at("material_side").get<int>();
            profile.sheet_attachment =
                definition.at("sheet_attachment").get<bool>();
            if (profile.sketch_id.empty() || profile.start_point_id.empty() ||
                !std::isfinite(profile.thickness) ||
                profile.thickness < .001 || profile.thickness > 1000000 ||
                (profile.material_side != 1 && profile.material_side != -1)) {
                throw std::runtime_error("Invalid Sheet Profile definition");
            }
            validate_sheet_profile_width(profile);
        } else if (container.feature_kind == FeatureKind::Flat) {
            const auto& f=source.at("flat");auto& p=container.flat;
            p.sheet_attachment=f.at("sheet_attachment");
            p.sketch_id=f.at("sketch_id");p.thickness=f.at("thickness");p.thickness_override=f.at("thickness_override");
            const auto direction=f.at("direction").get<std::string>();
            if(direction!="forward"&&direction!="reverse"&&direction!="symmetric")throw std::runtime_error("Invalid Flat direction.");
            p.direction=direction=="forward"?ExtrusionDirection::Forward:direction=="reverse"?ExtrusionDirection::Reverse:ExtrusionDirection::Symmetric;
            static_cast<void>(flat_thickness(container,sheet_metal_defaults(document)));
        } else if (container.feature_kind == FeatureKind::Bend) {
            const auto& b=source.at("bend");auto& p=container.bend;
            p.sketch_id=b.at("sketch_id");p.radius=b.at("radius");p.angle_degrees=b.at("angle");
            p.thickness=b.at("thickness");p.k_factor=b.at("k_factor");
            if(b.contains("tooling"))p.tooling=parse_bending_tool(b.at("tooling").dump());
            p.thickness_override=b.at("thickness_override");p.k_factor_override=b.at("k_factor_override");
            p.radius_follows_thickness=b.at("radius_follows_thickness");
            if(b.contains("conversion_base_extensions"))
                p.conversion_base_extensions=b.at("conversion_base_extensions").get<std::array<double,2>>();
            if(b.contains("corner_closure")) {
                const auto& corner=b.at("corner_closure");
                p.corner=corner.at("ends").get<std::array<double,2>>();
                if(corner.contains("reversed"))for(std::size_t end=0;end<2;++end)
                    if(!corner.at("reversed").at(end).is_null())
                        p.corner_reversed[end]=corner.at("reversed").at(end).get<bool>();
            }
            p.sheet_attachment=b.at("sheet_attachment");
            p.auxiliary_sketches=b.at("auxiliary_sketches").get<std::array<std::string,2>>();
            for(const auto& data:p.auxiliary_sketches) {
                if(data.empty())throw std::runtime_error("Bend auxiliary Sketch is missing.");
                const auto sketch=zima::sketcher::Sketch::from_serialized(data);
                if(sketch.owner_container_id!=container.id)throw std::runtime_error("Bend Sketch has the wrong owner.");
            }
            static_cast<void>(resolved_bend_parameters(container,sheet_metal_defaults(document)));
        } else if (container.feature_kind == FeatureKind::LineBend) {
            const auto& b=source.at("line_bend");
            auto& p=container.line_bend;
            p.sketch_id=b.at("sketch_id");
            p.segment_id=b.at("segment_id");
            p.radius=b.at("radius");
            p.angle_degrees=b.at("angle");
            p.thickness=b.at("thickness");
            p.k_factor=b.at("k_factor");
            p.thickness_override=b.at("thickness_override");
            p.k_factor_override=b.at("k_factor_override");
            p.fixed_side=b.at("fixed_side");
            if(b.contains("tooling"))p.tooling=parse_bending_tool(b.at("tooling").dump());
        } else if (container.feature_kind == FeatureKind::Holes) {
            container.holes.sketch_id = source.at("sketch_id");
            container.holes.diameter = source.at("diameter");
            require_positive(container.holes.diameter, "diameter");
        } else if (container.feature_kind == FeatureKind::Hole) {
            container.hole.sketch_id = source.at("sketch_id");
            container.hole.circle_id = source.at("circle_id");
            container.hole.sketch_serialized = source.at("sketch_serialized");
            container.hole.chamfer_sketch_id = source.at("chamfer_sketch_id");
            container.hole.chamfer_sketch_serialized =
                source.at("chamfer_sketch_serialized");
            container.hole.chamfer_point_ids =
                source.at("chamfer_point_ids").get<std::array<std::string, 3>>();
            container.hole.chamfer_axis_segment_id =
                source.at("chamfer_axis_segment_id");
            container.hole.tip_sketch_id = source.at("tip_sketch_id");
            container.hole.tip_sketch_serialized =
                source.at("tip_sketch_serialized");
            container.hole.tip_point_ids =
                source.at("tip_point_ids").get<std::array<std::string, 3>>();
            container.hole.tip_axis_segment_id =
                source.at("tip_axis_segment_id");
            for (const auto& value : source.at("bore_end_targets")) {
                ExtrusionParameters::EndTarget target;
                target.kind = value.at("kind") == "point" ? EndTargetKind::Point
                    : value.at("kind") == "plane" ? EndTargetKind::Plane
                    : value.at("kind") == "face" ? EndTargetKind::Face
                    : throw std::runtime_error("Neplatný cíl otvoru");
                target.reference = {value.at("owner"), value.at("key"),
                    value.at("instance_path")};
                target.label = value.at("label");
                target.fallback_origin = {value.at("origin").at(0),
                    value.at("origin").at(1), value.at("origin").at(2)};
                target.fallback_normal = {value.at("normal").at(0),
                    value.at("normal").at(1), value.at("normal").at(2)};
                for (const auto& point : value.at("triangles")) {
                    target.fallback_triangles.push_back(
                        {point.at(0), point.at(1), point.at(2)});
                }
                if (!target.reference.valid()) {
                    throw std::runtime_error("Neplatná reference cíle otvoru");
                }
                container.hole.bore_end_targets.push_back(std::move(target));
            }
            const std::string hole_type = source.at("hole_type");
            container.hole.type = hole_type == "plain" ? HoleType::Plain
                : hole_type == "metric_thread" ? HoleType::MetricThread
                : hole_type == "pipe_thread" ? HoleType::PipeThread
                : hole_type == "whitworth_thread" ? HoleType::WhitworthThread
                : throw std::runtime_error("Neplatný typ otvoru");
            const auto parse_end = [](const nlohmann::json& value) {
                return value == "length" ? EndCondition::Length
                    : value == "up_to" ? EndCondition::UpTo
                    : value == "through_all" ? EndCondition::ThroughAll
                    : throw std::runtime_error("Neplatné ukončení otvoru");
            };
            container.hole.diameter = source.at("diameter");
            container.hole.bore_end_condition = parse_end(source.at("bore_end_condition"));
            container.hole.bore_length = source.at("bore_length");
            container.hole.entrance_chamfer = source.at("entrance_chamfer");
            container.hole.drill_point_enabled = source.at("drill_point_enabled");
            container.hole.drill_point_angle_degrees = source.at("drill_point_angle_degrees");
            container.hole.exit_chamfer_enabled = source.at("exit_chamfer_enabled");
            container.hole.exit_chamfer = source.at("exit_chamfer");
            container.hole.thread_enabled = source.at("thread_enabled");
            if(conversion.source_version>=84)container.hole.thread_modeled=source.at("modeled");
            container.hole.thread_nominal_diameter = source.at("thread_nominal_diameter");
            container.hole.thread_pitch = source.at("thread_pitch");
            container.hole.thread_end_condition = parse_end(source.at("thread_end_condition"));
            container.hole.thread_length = source.at("thread_length");
            container.hole.left_hand_thread = source.at("left_hand_thread");
            require_positive(container.hole.diameter, "diameter");
            require_positive(container.hole.bore_length, "bore_length");
            if (container.hole.thread_enabled) {
                require_positive(container.hole.thread_nominal_diameter,
                    "thread_nominal_diameter");
                require_positive(container.hole.thread_pitch, "thread_pitch");
                require_positive(container.hole.thread_length, "thread_length");
                if (container.hole.thread_length > container.hole.bore_length) {
                    throw std::runtime_error("Závit přesahuje délku otvoru");
                }
            }
        } else if (container.feature_kind == FeatureKind::Thread) {
            container.thread.enabled = source.at("enabled");
            if(conversion.source_version>=84)container.thread.modeled=source.at("modeled");
            container.thread.bore_length = source.at("bore_length");
            container.thread.chamfer_enabled = source.at("chamfer_enabled");
            container.thread.chamfer_depth = source.at("chamfer_depth");
            container.thread.chamfer_angle_degrees = source.at("chamfer_angle_degrees");
            container.hole.sketch_id = source.at("opening").at("sketch_id");
            container.hole.circle_id = source.at("opening").at("circle_id");
            container.hole.sketch_serialized = source.at("opening").at("sketch_serialized");
            container.hole.chamfer_sketch_id = source.at("opening").at("chamfer_sketch_id");
            container.hole.chamfer_sketch_serialized = source.at("opening").at("chamfer_sketch_serialized");
            container.hole.chamfer_point_ids = source.at("opening").at("chamfer_point_ids");
            container.hole.chamfer_axis_segment_id = source.at("opening").at("chamfer_axis_segment_id");
            container.hole.tip_sketch_id = source.at("opening").at("tip_sketch_id");
            container.hole.tip_sketch_serialized = source.at("opening").at("tip_sketch_serialized");
            container.hole.tip_point_ids = source.at("opening").at("tip_point_ids");
            container.hole.tip_axis_segment_id = source.at("opening").at("tip_axis_segment_id");
            container.hole.drill_point_enabled = source.at("opening").at("drill_point_enabled");
            container.hole.drill_point_angle_degrees = source.at("opening").at("drill_point_angle_degrees");
            container.thread.nominal_diameter = source.at("nominal_diameter");
            container.thread.pitch = source.at("pitch");
            container.thread.profile_diameter = source.at("profile_diameter");
            container.thread.custom_profile_diameter =
                source.at("custom_profile_diameter");
            const auto standard = source.at("standard").get<std::string>();
            container.thread.standard = standard == "metric"
                ? ThreadStandard::Metric : standard == "whitworth"
                ? ThreadStandard::Whitworth : standard == "pipe"
                ? ThreadStandard::Pipe
                : throw std::runtime_error("Neplatná norma závitu");
            const auto side = source.at("side").get<std::string>();
            container.thread.side = side == "automatic"
                ? ThreadSide::Automatic : side == "internal"
                ? ThreadSide::Internal : side == "external"
                ? ThreadSide::External
                : throw std::runtime_error("Neplatná strana závitu");
            container.thread.designation = source.at("designation");
            container.thread.direction = source.at("direction") == "reverse"
                ? ExtrusionDirection::Reverse : ExtrusionDirection::Forward;
            const auto parse_end = [](const nlohmann::json& value) {
                return value == "length" ? EndCondition::Length
                    : value == "up_to" ? EndCondition::UpTo
                    : value == "through_all" ? EndCondition::ThroughAll
                    : throw std::runtime_error("Neplatné ukončení závitu");
            };
            const std::string extent = source.at("extent_mode");
            container.thread.extent_mode = extent == "one_side"
                ? ProfileExtentMode::OneSide : extent == "two_sides"
                ? ProfileExtentMode::TwoSides : extent == "symmetric"
                ? ProfileExtentMode::Symmetric
                : throw std::runtime_error("Neplatný rozsah závitu");
            container.thread.end_condition_forward =
                parse_end(source.at("end_condition_forward"));
            container.thread.length_end_condition =
                parse_end(source.at("length_end_condition"));
            container.thread.length_forward = source.at("length_forward");
            container.thread.length_reverse = source.at("length_reverse");
            container.thread.runout_pitch_factor = source.at("runout_pitch_factor");
            container.thread.left_hand = source.at("left_hand");
            const auto parse_targets = [&](const nlohmann::json& values,
                    auto& targets) {
              for (const auto& value : values) {
                ExtrusionParameters::EndTarget target;
                target.kind = value.at("kind") == "point" ? EndTargetKind::Point
                    : value.at("kind") == "plane" ? EndTargetKind::Plane
                    : value.at("kind") == "face" ? EndTargetKind::Face
                    : throw std::runtime_error("Neplatný cíl závitu");
                target.reference = {value.at("owner"), value.at("key"),
                    value.at("instance_path")};
                target.label = value.at("label");
                target.fallback_origin = {value.at("origin").at(0),
                    value.at("origin").at(1), value.at("origin").at(2)};
                target.fallback_normal = {value.at("normal").at(0),
                    value.at("normal").at(1), value.at("normal").at(2)};
                for (const auto& point : value.at("triangles")) {
                    target.fallback_triangles.push_back(
                        {point.at(0), point.at(1), point.at(2)});
                }
                targets.push_back(std::move(target));
              }
            };
            parse_targets(source.at("end_targets_forward"),
                container.thread.end_targets_forward);
            parse_targets(source.at("length_end_targets"),
                container.thread.length_end_targets);
            require_positive(container.thread.nominal_diameter, "nominal_diameter");
            require_positive(container.thread.pitch, "pitch");
            require_positive(container.thread.profile_diameter, "profile_diameter");
            require_positive(container.thread.length_forward, "length_forward");
            require_positive(container.thread.length_reverse, "length_reverse");
            if (!std::isfinite(container.thread.runout_pitch_factor) ||
                container.thread.runout_pitch_factor < 0.0) {
                throw std::runtime_error("Neplatný výjezd závitu");
            }
        } else if (container.feature_kind == FeatureKind::ShaftThread) {
            auto& p=container.shaft_thread;
            if(conversion.source_version>=84) {
                p.modeled=source.at("modeled");p.left_hand=source.at("left_hand");
            }
            const auto face=[](const auto& value) -> zima::kernel::FaceReference {
                zima::kernel::FaceReference result{value.at("owner"),value.at("key"),value.at("instance_path")};
                if (value.contains("surface") && !value.at("surface").is_null())
                    result.surface=std::make_shared<const zima::kernel::SurfaceGeometry>(load_surface_geometry(value.at("surface")));
                return result;
            };
            p.cylinder=face(source.at("cylinder"));p.start=face(source.at("start"));
            if (!source.at("chamfer").is_null()) p.chamfer=face(source.at("chamfer"));
            if (!source.at("end").is_null()) p.end=face(source.at("end"));
            p.standard=static_cast<ThreadStandard>(source.at("standard").get<int>());
            p.designation=source.at("designation");
            p.nominal_diameter=source.at("nominal_diameter");p.root_diameter=source.at("root_diameter");
            p.pitch=source.at("pitch");p.length=source.at("length");
            p.end_condition=static_cast<EndCondition>(source.at("end_condition").get<int>());
            p.runout_enabled=source.at("runout_enabled");p.runout_pitch_factor=source.at("runout_pitch_factor");
        } else if (container.feature_kind == FeatureKind::DrillPoint) {
            for (const auto& face : source.at("bottom_faces")) {
                container.drill_point.bottom_faces.push_back({
                    face.at("owner"), face.at("key"), face.at("instance_path")});
            }
            container.drill_point.included_angle_degrees =
                source.at("included_angle_degrees");
            if (std::ranges::any_of(container.drill_point.bottom_faces,
                    [](const auto& face) {
                        return !face.valid() || !face.instance_path.empty();
                    }) ||
                !std::isfinite(container.drill_point.included_angle_degrees) ||
                container.drill_point.included_angle_degrees <= 0.0 ||
                container.drill_point.included_angle_degrees >= 180.0) {
                throw std::runtime_error("Neplatná vrtací špička");
            }
        } else if (container.feature_kind == FeatureKind::TwistedSheet) {
            const auto& data=source.at("twisted_sheet");auto& p=container.twisted_sheet;
            p.width=data.at("width");p.length=data.at("length");
            p.angle_degrees=data.at("angle_degrees");p.thickness=data.at("thickness");
            p.developed_length_correction=data.at("developed_length_correction");
            p.reverse=data.at("reverse");p.sheet_attachment=data.at("sheet_attachment");
            p.thickness_override=data.at("thickness_override");
            p.attachment_material_side=data.at("attachment_material_side");
            require_positive(p.width,"Twisted sheet width");
            require_positive(p.length,"Twisted sheet length");
            require_positive(p.thickness,"Twisted sheet thickness");
            if(!std::isfinite(p.angle_degrees)||p.angle_degrees<=0||p.angle_degrees>36000)
                throw std::runtime_error("Invalid Twisted Sheet angle");
            static_cast<void>(twisted_sheet_developed_length(p));
        } else if (container.feature_kind == FeatureKind::Loft) {
            const auto& data=source.at("loft");auto& p=container.loft;
            p.profiles=data.at("profiles").get<std::vector<std::string>>();
            p.guides=data.at("guides").get<std::vector<std::string>>();
            p.correspondence_starts=data.at("correspondence_starts").get<std::map<std::string,std::string>>();
            p.correspondence_reversed=data.at("correspondence_reversed").get<std::set<std::string>>();
            const std::string type=data.at("result"),side=data.at("thickness_side");
            p.result_type=type=="solid"?ProfileResultType::Solid:type=="thin"?ProfileResultType::Thin:type=="surface"?ProfileResultType::Surface:
                throw std::runtime_error("Invalid Loft result or thickness.");
            p.thin_mode=side=="inside"?ThinMode::OneSide:side=="outside"?ThinMode::OtherSide:side=="symmetric"?ThinMode::Symmetric:
                throw std::runtime_error("Invalid Loft result or thickness.");
            for(const auto& row:data.at("sketches")) {
                GeneralSurfaceBoundary boundary;boundary.sketch_serialized=row.at("sketch_serialized");
                const auto& owned_data=row.at("sketch_feature");boundary.sketch_parent_id=owned_data.at("parent_id");
                HistoryContainer owned;owned.feature_kind=FeatureKind::Feature;
                owned.id=owned_data.at("id");owned.feature_id=owned_data.at("feature_id");owned.feature_parent_id=owned_data.at("feature_parent_id");
                owned.name=owned_data.at("name");owned.container_origin=create_container_origin(owned.id);
                owned.placement=owned_data.at("placement").get<Placement>();owned.feature=load_feature_parameters(owned_data.at("feature"));
                owned.value_locks=owned_data.at("value_locks").get<std::set<std::string>>();
                owned.origin_point_visible=owned_data.at("origin_point_visible");owned.origin_text_visible=owned_data.at("origin_text_visible");
                boundary.sketch_feature=std::move(owned);p.sketches.push_back(std::move(boundary));
            }
            p.thickness=data.at("thickness");validate_loft(container,!failed_containers.contains(container.id));
        } else if (container.feature_kind == FeatureKind::GeneralSurface) {
            const auto& data=source.at("general_surface");
            if(!data.is_array())throw std::runtime_error("Invalid owned surface boundary.");
            for(const auto& row:data) {
                GeneralSurfaceBoundary boundary;
                boundary.guide=row.at("guide").get<bool>();
                const auto kind=row.at("kind").get<std::string>();
                if(kind=="sketch") {
                    boundary.sketch_serialized=row.at("sketch_serialized").get<std::string>();
                    const auto& data=row.at("sketch_feature");
                    boundary.sketch_parent_id=data.at("parent_id");
                    HistoryContainer owned;owned.feature_kind=FeatureKind::Feature;
                    owned.id=data.at("id");owned.feature_id=data.at("feature_id");owned.feature_parent_id=data.at("feature_parent_id");
                    owned.name=data.at("name");owned.container_origin=create_container_origin(owned.id);
                    owned.placement=data.at("placement").get<Placement>();
                    owned.feature=load_feature_parameters(data.at("feature"));owned.value_locks=data.at("value_locks").get<std::set<std::string>>();
                    owned.origin_point_visible=data.at("origin_point_visible");owned.origin_text_visible=data.at("origin_text_visible");
                    boundary.sketch_feature=std::move(owned);
                }
                else if(kind=="curve3d") {
                    auto definition=row.at("curve");
                    if(definition.at("parent_construction_id")!=container.id)throw std::runtime_error("Invalid owned surface boundary.");
                    definition["parent_construction_id"]="";
                    auto curves=deserialize_construction_objects(nlohmann::json::array({definition}).dump());
                    curves.front().parent_construction_id=container.id;boundary.curve=std::move(curves.front());
                }else throw std::runtime_error("Invalid owned surface boundary.");
                container.general_surface.boundaries.push_back(std::move(boundary));
            }
            validate_general_surface(container);
        } else if (container.feature_kind == FeatureKind::SurfaceTrim) {
            const auto& data=source.at("surface_trim");auto& p=container.surface_trim;
            const auto& target=data.at("target");p.target={target.at("owner_id"),target.at("semantic_key"),target.at("instance_path")};
            for(const auto& tool:data.at("tools"))p.tools.push_back({{tool.at("owner_id"),tool.at("semantic_key"),tool.at("instance_path")},tool.at("face")});
            const auto& seed=data.at("seed");
            if(!seed.is_array()||seed.size()!=3)throw std::runtime_error("Specify a surface, cutting tools and a retained region.");
            p.seed={seed.at(0),seed.at(1),seed.at(2)};p.seed_valid=data.at("seed_valid");
            p.retained_region_key=data.at("retained_region_key");
            if(!document.removed_reference_states.contains(container.id)&&!failed_containers.contains(container.id))validate_surface_trim(container);
        } else if (container.feature_kind == FeatureKind::SurfaceIntersection) {
            const auto& data=source.at("surface_intersection");
            if(!data.is_array()||data.size()!=2)throw std::runtime_error("Intersection face reference is invalid.");
            for(unsigned i=0;i<2;++i)container.surface_intersection.faces[i]={data[i].at("owner_id"),data[i].at("semantic_key"),data[i].at("instance_path")};
        } else if (container.feature_kind == FeatureKind::SheetForm) {
            const auto& data=source.at("sheet_form");auto& p=container.sheet_form;
            p.definition=std::make_shared<const std::string>(data.at("definition").get<std::string>());
            p.bodies=data.at("bodies").get<std::array<std::string,4>>();
            p.cut_sketch=data.at("cut_sketch");p.flat_sketch=data.at("flat_sketch");p.symbol_sketch=data.at("symbol_sketch");
            p.source_name=data.at("source_name");p.thickness=data.at("thickness");
            const auto read_face=[](const nlohmann::json& face) {
                kernel::FaceReference result{face.at("owner_id"),face.at("semantic_key"),face.at("instance_path")};
                result.sheet_owner=face.at("sheet_owner");result.sheet_thickness=face.at("sheet_thickness");
                const auto role=face.at("sheet_role").get<unsigned>();
                if(role>static_cast<unsigned>(kernel::SheetFaceRole::ThicknessFace))throw std::invalid_argument("Invalid FORM definition.");
                result.sheet_role=static_cast<kernel::SheetFaceRole>(role);result.surface_result=face.at("surface_result");return result;
            };
            p.surface=read_face(data.at("surface"));p.support=read_face(data.at("support"));
            if(!failed_containers.contains(container.id))validate_sheet_form_parameters(p);
        } else if (container.feature_kind == FeatureKind::SurfaceThicken) {
            const auto& data=source.at("surface_thicken");const auto& face=data.at("face");
            auto& value=container.surface_thicken;
            value.face={face.at("owner_id"),face.at("semantic_key"),face.at("instance_path")};
            value.thickness=data.at("thickness");
            const auto side=data.at("side").get<unsigned>();
            if(side>2)throw std::runtime_error("Invalid surface thickening definition.");
            value.side=static_cast<kernel::SurfaceThicknessSide>(side);
        } else if (container.feature_kind == FeatureKind::SurfaceSewing) {
            const auto& data=source.at("surface_sewing");
            if(!data.is_array())throw std::runtime_error("Sewing surface reference is invalid.");
            for(const auto& face:data)container.surface_sewing.faces.push_back({face.at("owner_id"),face.at("semantic_key"),face.at("instance_path")});
        } else if (container.feature_kind == FeatureKind::BoundarySurface) {
            const auto& data=source.at("boundary_surface");
            if(!data.is_array()||data.size()<2)throw std::runtime_error("Boundary surface requires at least two boundaries.");
            container.boundary_surface.boundaries.clear();
            for(const auto& boundary:data) {
                BoundaryCurveSource value{boundary.at("owner_id"),boundary.at("curve_id")};
                const auto kind=boundary.at("kind").get<std::string>();
                if(kind!="curve"&&kind!="edge")throw std::runtime_error("Invalid boundary surface definition.");
                value.kind=kind=="edge"?BoundaryCurveSource::Kind::Edge:BoundaryCurveSource::Kind::Curve;
                const auto continuity=boundary.at("continuity").get<unsigned>();
                if(continuity>2)throw std::runtime_error("Invalid boundary surface definition.");
                value.continuity=static_cast<kernel::SurfaceContinuity>(continuity);
                value.support_reversed=boundary.at("support_reversed");
                if(const auto& support=boundary.at("support");!support.is_null())
                    value.support=kernel::FaceReference{support.at("owner_id"),support.at("semantic_key"),support.at("instance_path")};
                container.boundary_surface.boundaries.push_back(std::move(value));
            }
        } else if (container.feature_kind == FeatureKind::SheetTransition) {
            const auto& data=source.at("sheet_transition");auto& p=container.sheet_transition;
            p.sketches=data.at("sketches").get<std::array<std::string,2>>();p.facets=data.at("facets").get<std::array<unsigned,2>>();
            p.end_origin_id=data.at("end_origin_id");
            p.end_position={data.at("end_position")[0],data.at("end_position")[1],data.at("end_position")[2]};
            p.end_rotation={data.at("end_rotation")[0],data.at("end_rotation")[1],data.at("end_rotation")[2]};
            p.thickness=data.at("thickness");p.thickness_override=data.at("thickness_override");p.inside_radius=data.at("inside_radius");p.k_factor=data.at("k_factor");
            const auto& marking=data.at("bend_marking");
            p.end_notches=marking.at("end_notches");p.end_notch_depth=marking.at("end_notch_depth");
            p.short_bend_axes=marking.at("short_axes");p.bend_axis_end_length=marking.at("axis_end_length");
            p.rectangle_reliefs=marking.at("rectangle_reliefs");p.rectangle_relief_depth=marking.at("relief_depth");
            p.relieved_bends=marking.at("relieved_bends").get<std::set<std::string>>();
        } else if (container.feature_kind == FeatureKind::Extrusion || container.feature_kind == FeatureKind::Revolution) {
            load_profile_parameters(container, source);
        } else if (container.feature_kind == FeatureKind::Feature) {
            container.feature=load_feature_parameters(source.at("feature"));
        } else if (container.feature_kind == FeatureKind::Sweep2D) {
            const auto& data=source.at("sweep2d");auto& p=container.sweep2d;
            p.path_sketch=data.at("path_sketch_serialized").get<std::string>();
            p.path_reversed=data.value("path_reversed",false);
            if(const auto& ref=data.at("path_plane");!ref.is_null())
                p.path_plane=ConstructionReference{ref.at("instance_path"),ref.at("owner_id"),ref.at("semantic_key"),ref.at("offset")};
            std::set<std::string> ids;
            for(const auto& profile:data.at("profiles")) {
                Sweep3DProfile value{profile.at("id"),profile.at("point_id"),profile.at("sketch_id"),profile.at("sketch_serialized"),
                    profile.at("incoming"),profile.at("correspondence_start_point_id"),profile.at("correspondence_reversed")};
                if(value.id.empty()||value.point_id.empty()||!ids.insert(value.id).second||
                    zima::sketcher::Sketch::from_serialized(value.sketch_serialized).id!=value.sketch_id)
                    throw std::runtime_error("Invalid 2D Sweep/Loft profile identity");
                p.profiles.push_back(std::move(value));
            }
            p.thickness=data.at("thickness").get<double>();
            const auto type=data.at("result_type").get<std::string>();
            if(type!="solid"&&type!="thin"&&type!="surface")throw std::runtime_error("Invalid Sweep result type");
            p.result_type=type=="thin"?ProfileResultType::Thin:type=="surface"?ProfileResultType::Surface:ProfileResultType::Solid;
            const auto mode=data.at("thin_mode").get<std::string>();
            if(mode!="one_side"&&mode!="other_side"&&mode!="symmetric")throw std::runtime_error("Invalid Sweep thin mode");
            p.thin_mode=mode=="one_side"?ThinMode::OneSide:mode=="other_side"?ThinMode::OtherSide:ThinMode::Symmetric;
            require_positive(p.thickness,"Sweep thickness");
            static_cast<void>(zima::sketcher::Sketch::from_serialized(p.path_sketch));
        } else if (container.feature_kind == FeatureKind::HelicalSweep) {
            const auto& h=source.at("helical");
            container.helical.sketches=h.at("sketches").get<std::array<std::string,3>>();
            container.helical.curve_only=h.value("curve_only",false);
            container.helical.circle_id=h.at("circle_id").get<std::string>();
            container.helical.start_point_id=h.at("start_point_id").get<std::string>();
            // The unversioned three-Sketch definition is trajectory v1.
            // Retain a dormant radial Sketch when switching types during editing.
            const auto version=h.value("trajectory_version",1);
            if(version==1&&!h.contains("flat_spiral")) {
                container.helical.spiral.reset();
                container.helical.guide_start_point_id=h.at("guide_start_point_id").get<std::string>();
            } else if(version==2&&!h.contains("guide_start_point_id")) {
                const auto& flat=h.at("flat_spiral");
                const FlatSpiralParameters parameters{flat.at("turns"),flat.at("inner_leg"),flat.at("outer_leg"),flat.at("bend_radius")};
                if(!(parameters.turns>0&&parameters.turns<=1000&&parameters.inner_leg>=0&&parameters.outer_leg>=0&&parameters.bend_radius>0))
                    throw std::runtime_error("Invalid flat spiral dimensions.");
                container.helical.spiral=parameters;
                container.helical.guide_start_point_id=flat.at("inactive_guide_id").get<std::string>();
            } else throw std::runtime_error("Unsupported H-Sweep trajectory version.");
            container.helical.pitch=h.at("pitch").get<double>();
            container.helical.left_handed=h.at("left_handed").get<bool>();
            const auto type=h.at("result_type").get<std::string>();
            container.helical.result_type=type=="solid"?ProfileResultType::Solid:type=="thin"?ProfileResultType::Thin:
                type=="surface"?ProfileResultType::Surface:throw std::runtime_error("Invalid Sweep result type");
            const auto mode=h.at("thin_mode").get<std::string>();
            container.helical.thin_mode=mode=="one_side"?ThinMode::OneSide:mode=="other_side"?ThinMode::OtherSide:
                mode=="symmetric"?ThinMode::Symmetric:throw std::runtime_error("Invalid Sweep thin mode");
            container.helical.thickness=h.at("thickness").get<double>();
            require_positive(container.helical.thickness,"Sweep thickness");
        } else if (container.feature_kind == FeatureKind::Sweep3D) {
            auto& thin = container.sweep3d;
            const std::string result_type = source.at("result_type");
            thin.result_type = result_type == "solid" ? ProfileResultType::Solid
                : result_type == "thin" ? ProfileResultType::Thin
                : result_type == "surface" ? ProfileResultType::Surface
                : throw std::runtime_error("Invalid Sweep/Loft result type");
            const std::string thin_mode = source.at("thin_mode");
            thin.thin_mode = thin_mode == "one_side" ? ThinMode::OneSide
                : thin_mode == "other_side" ? ThinMode::OtherSide
                : thin_mode == "symmetric" ? ThinMode::Symmetric
                : throw std::runtime_error("Invalid Sweep/Loft thickness side");
            thin.thickness = source.at("thickness");
            require_positive(thin.thickness, "Sweep/Loft thickness");
            const auto& serialized_path = source.at("path");
            auto& path = container.sweep3d.path;
            path.id = serialized_path.at("id").get<std::string>();
            path.entity_id = serialized_path.at("entity_id").get<std::string>();
            path.entity_parent_id =
                serialized_path.at("entity_parent_id").get<std::string>();
            path.parent_construction_id = container.id;
            path.name = serialized_path.at("name").get<std::string>();
            path.kind = ConstructionKind::Curve3D;
            path.container_origin = create_container_origin(path.id);
            path.origin = {serialized_path.at("x").get<double>(),
                serialized_path.at("y").get<double>(),
                serialized_path.at("z").get<double>()};
            path.rotation = {serialized_path.at("rotation_x").get<double>(),
                serialized_path.at("rotation_y").get<double>(),
                serialized_path.at("rotation_z").get<double>()};
            path.absolute_rotation = path.rotation;
            path.curve_rounding_enabled = serialized_path.at("curve_rounding_enabled").get<bool>();
            path.curve_type = curve3d_type_from_key(serialized_path.at("curve_type").get<std::string>());
            if(path.curve_type==Curve3DType::Arc) {
                const auto& n=serialized_path.at("curve_start_normal");
                path.curve_start_normal={n.at(0).get<double>(),n.at(1).get<double>(),n.at(2).get<double>()};
            }
            if (path.id.empty() || path.name.empty() ||
                !construction_ids.insert(path.id).second ||
                path.entity_id != path.id + ":entity" ||
                path.entity_parent_id != path.id ||
                !std::isfinite(path.origin.x) ||
                !std::isfinite(path.origin.y) ||
                !std::isfinite(path.origin.z)) {
                throw std::runtime_error("Invalid Sweep/Loft path container");
            }
            for (const auto& serialized_point :
                 serialized_path.at("curve_points")) {
                path.curve_points.push_back(deserialize_curve_point(
                    serialized_point, path.id, construction_ids));
            }
            if (path.curve_points.size() < 2 && !failed_containers.contains(container.id)) {
                throw std::runtime_error(
                    "Sweep/Loft path requires at least two Points");
            }
            std::unordered_set<std::string> profile_ids;
            std::unordered_set<std::string> profile_points;
            for (const auto& serialized_profile : source.at("profiles")) {
                Sweep3DProfile profile{
                    serialized_profile.at("id").get<std::string>(),
                    serialized_profile.at("point_id").get<std::string>(),
                    serialized_profile.at("sketch_id").get<std::string>(),
                    serialized_profile.at("sketch_serialized").get<std::string>(),
                    serialized_profile.at("incoming").get<bool>(),
                    serialized_profile.at("correspondence_start_point_id").get<std::string>(),
                    serialized_profile.at("correspondence_reversed").get<bool>()};
                if (profile.id.empty() || profile.point_id.empty() ||
                    profile.sketch_id.empty() ||
                    !profile_ids.insert(profile.id).second ||
                    !profile_points.insert(profile.point_id + (profile.incoming ? ":in" : ":out")).second ||
                    std::none_of(path.curve_points.begin(),
                        path.curve_points.end(), [&](const auto& point) {
                            return point.id == profile.point_id;
                        })) {
                    throw std::runtime_error(
                        "Invalid Sweep/Loft profile relation");
                }
                const auto sketch = zima::sketcher::Sketch::from_serialized(
                    profile.sketch_serialized);
                if (sketch.id != profile.sketch_id ||
                    sketch.owner_container_id != container.id) {
                    throw std::runtime_error(
                        "Invalid Sweep/Loft profile Sketch identity");
                }
                container.sweep3d.profiles.push_back(std::move(profile));
            }
            if (container.sweep3d.profiles.empty() && !failed_containers.contains(container.id)) {
                throw std::runtime_error(
                    "Sweep/Loft requires at least one profile Sketch");
            }
        } else if (container.feature_kind == FeatureKind::ImportedStep) {
            container.imported_step.allow_invalid_geometry = source.value("allow_invalid_geometry", false);
            if (!source.at("import_mesh_deflection").is_null()) {
                const double value=source.at("import_mesh_deflection").get<double>();
                if (!std::isfinite(value) || value<=0) throw std::runtime_error("Invalid import mesh deflection");
                container.imported_step.mesh_deflection=value;
            }
            container.imported_step.source_path = source.at("source_path").get<std::string>();
            container.imported_step.component_path =
                source.at("component_path").get<std::string>();
            container.imported_step.frozen_brep = std::make_shared<const std::string>(
                source.at("frozen_brep").get<std::string>());
            std::vector<kernel::StepRequest::TopologyIdentity> topology;
            topology.reserve(source.at("topology").size());
            for (const auto& identity : source.at("topology")) {
                topology.push_back({
                    step_topology_kind(identity.at("kind").get<std::string>()),
                    identity.at("semantic_key").get<std::string>(),
                    identity.at("shape_locator").get<std::string>()});
            }
            container.imported_step.topology=std::move(topology);
            std::set<std::pair<int, std::string>> topology_ids;
            if (container.imported_step.source_path.empty() ||
                container.imported_step.frozen_brep->empty() ||
                std::any_of(container.imported_step.topology.begin(),
                    container.imported_step.topology.end(), [&](const auto& identity) {
                        return identity.semantic_key.empty() ||
                            identity.shape_locator.empty() ||
                            !topology_ids.emplace(
                                static_cast<int>(identity.kind),
                                identity.semantic_key).second;
                    })) {
                throw std::runtime_error("Invalid imported STEP parameters");
            }
        } else if (container.feature_kind == FeatureKind::Shell) {
            container.shell.thickness = source.at("thickness").get<double>();
            container.shell.source_body = source.value("source_body",std::string{});
            for (const auto& face : source.at(container.shell.thickness==0.?"retained_faces":"removed_faces")) {
                container.shell.selected_faces.push_back({
                    face.at("owner").get<std::string>(),
                    face.at("key").get<std::string>(), {}});
            }
            std::set<std::pair<std::string, std::string>> unique_faces;
            if (!std::isfinite(container.shell.thickness) ||
                container.shell.thickness < 0.0 ||
                (container.shell.thickness!=0.&&!container.shell.source_body.empty()) ||
                std::any_of(container.shell.selected_faces.begin(),
                    container.shell.selected_faces.end(), [&](const auto& face) {
                        return !face.valid() || !face.instance_path.empty() ||
                            !unique_faces.emplace(
                                face.owner_id, face.semantic_key).second;
                    }) ||
                container.combine_mode != CombineMode::Add) {
                throw std::runtime_error("Invalid Shell parameters");
            }
        } else {
            for (const auto& route : source.at("routes")) {
                std::vector<zima::kernel::EdgeReference> loaded_route;
                for (const auto& edge : route) {
                    loaded_route.push_back({
                        edge.at("owner").get<std::string>(),
                        edge.at("key").get<std::string>(), {}});
                }
                container.edge_treatment.routes.push_back(
                    std::move(loaded_route));
            }
            if (container.feature_kind == FeatureKind::Fillet) {
                container.edge_treatment.fillet_mode = fillet_mode(
                    source.at("mode").get<std::string>());
            } else {
                container.edge_treatment.chamfer_mode = chamfer_mode(
                    source.at("mode").get<std::string>());
            }
            container.edge_treatment.primary_size =
                source.at("primary_size").get<double>();
            container.edge_treatment.secondary_size =
                source.at("secondary_size").get<double>();
            container.edge_treatment.angle_degrees =
                source.at("angle_degrees").get<double>();
            container.edge_treatment.flip = source.at("flip").get<bool>();
            container.edge_treatment.reverse = source.at("reverse").get<bool>();
            container.edge_treatment.calculation_method =
                edge_treatment_calculation_method(
                    source.at("calculation_method").get<std::string>());
            for (const auto& vertex : source.at("route_start_vertices")) {
                container.edge_treatment.route_start_vertices.push_back({
                    vertex.at("owner").get<std::string>(),
                    vertex.at("key").get<std::string>(), {}});
            }
            for (const auto& ends : source.at("route_end_faces")) {
                const auto load_vertex=[](const nlohmann::json& value) {
                    return value.is_null()
                        ? zima::kernel::VertexReference{}
                        : zima::kernel::VertexReference{
                            value.at("owner").get<std::string>(),
                            value.at("key").get<std::string>(), {}};
                };
                const auto load_face=[](const nlohmann::json& value) {
                    return value.is_null()
                        ? zima::kernel::FaceReference{}
                        : zima::kernel::FaceReference{
                            value.at("owner").get<std::string>(),
                            value.at("key").get<std::string>(), {}};
                };
                container.edge_treatment.route_end_faces.push_back({
                    load_vertex(ends.at("first_vertex")),
                    load_vertex(ends.at("last_vertex")),
                    edge_treatment_route_end_mode(
                        ends.at("first_mode").get<std::string>()),
                    edge_treatment_route_end_mode(
                        ends.at("last_mode").get<std::string>()),
                    load_face(ends.at("first")),
                    load_face(ends.at("last"))});
            }
            const auto treatment_edges =
                container.edge_treatment.flattened_edges();
            if (!valid_edge_treatment_values(container.feature_kind, container.edge_treatment) ||
                container.combine_mode != CombineMode::Add)
                throw std::runtime_error("Invalid Fillet/Chamfer parameters");
            if (!document.removed_reference_states.contains(container.id) && (container.edge_treatment.routes.empty() ||
                std::any_of(container.edge_treatment.routes.begin(),
                    container.edge_treatment.routes.end(),
                    [](const auto& route) { return route.empty(); }) ||
                treatment_edges.empty() ||
                std::any_of(treatment_edges.begin(), treatment_edges.end(),
                    [](const auto& edge) {
                        return !edge.valid() || !edge.instance_path.empty();
                    }) ||
                !valid_edge_treatment_values(
                    container.feature_kind, container.edge_treatment) ||
                container.combine_mode != CombineMode::Add)) {
                throw std::runtime_error("Invalid Fillet/Chamfer parameters");
            }
        }
        if (source.contains("placement")) {
            const auto& placement = source.at("placement");
            container.placement.value_locks = placement.value("value_locks",std::set<std::string>{});
            container.placement.x = placement.value("x", 0.0);
            container.placement.y = placement.value("y", 0.0);
            container.placement.z = placement.value("z", 0.0);
            container.placement.rotation_x = placement.value("rotation_x", 0.0);
            container.placement.rotation_y = placement.value("rotation_y", 0.0);
            container.placement.rotation_z = placement.value("rotation_z", 0.0);
            container.placement.rotation_offset_x =
                placement.value("rotation_offset_x", 0.0);
            container.placement.rotation_offset_y =
                placement.value("rotation_offset_y", 0.0);
            container.placement.rotation_offset_z =
                placement.value("rotation_offset_z", 0.0);
            container.placement.absolute_rotation_x =
                placement.value("absolute_rotation_x", container.placement.rotation_x);
            container.placement.absolute_rotation_y =
                placement.value("absolute_rotation_y", container.placement.rotation_y);
            container.placement.absolute_rotation_z =
                placement.value("absolute_rotation_z", container.placement.rotation_z);
            container.placement.orientation_back =
                placement.value("orientation_back", false);
            container.placement.orientation_quarter_turns =
                placement.value("orientation_quarter_turns", 0);
            container.placement.reference_valid =
                placement.value("reference_valid", false);
            if (placement.contains("references")) {
                for (const auto& serialized : placement.at("references")) {
                    container.placement.references.push_back(serialized.get<ConstructionReference>());
                }
            }
        }
        validate_placement(container.placement);
        // Derived Sketch frames depend on the fully loaded feature placement.
        // Reframing before reading it silently resets translated/rotated helices.
        if (!document.removed_reference_states.contains(container.id)) {
            if(container.feature_kind==FeatureKind::SheetTransition)reframe_sheet_transition(container);
            if(container.feature_kind==FeatureKind::GeneralSurface)reframe_general_surface(container);
            if (container.feature_kind == FeatureKind::HelicalSweep) {
                if(!failed_containers.contains(container.id))reframe_helical_sketches(container);
            }
            if (container.feature_kind == FeatureKind::Sweep3D) {
                for (std::size_t index = 0;
                     index < container.sweep3d.profiles.size(); ++index) {
                    if (!reframe_sweep3d_profile(container, index)) {
                        throw std::runtime_error(
                            "Sweep/Loft profile frame cannot be resolved");
                    }
                }
            }
        }
        if (container.feature_kind == FeatureKind::Fillet ||
            container.feature_kind == FeatureKind::Chamfer ||
            container.feature_kind == FeatureKind::Shell) {
            require_default_sketch_feature_placement(container.placement);
        }
        document.history.push_back(std::move(container));
    }
    std::unordered_set<std::string> sketch_ids;
    for (const auto& source : root.at("sketches")) {
        auto sketch = zima::sketcher::Sketch::from_serialized_json(source);
        if (!sketch_ids.insert(sketch.id).second) {
            throw std::runtime_error("Sketch IDs must be unique in a Part");
        }
        document.sketches.push_back(std::move(sketch));
    }
    document.constructions = deserialize_construction_objects(
        root.at("constructions").dump());
    validate_general_surface_document_ownership(document);
    std::unordered_set<std::string> ordered_ids;
    for (const auto& serialized : root.at("history_order")) {
        const std::string kind = serialized.at("kind").get<std::string>();
        PartHistoryEntry entry{
            kind == "feature" ? PartHistoryKind::Feature
                : kind == "sketch" ? PartHistoryKind::Sketch
                : kind == "construction" ? PartHistoryKind::Construction
                : throw std::runtime_error("Invalid Part history entry kind"),
            serialized.at("id").get<std::string>()};
        const bool exists = entry.kind == PartHistoryKind::Feature
            ? std::any_of(document.history.begin(), document.history.end(),
                [&](const auto& value) { return value.id == entry.id; })
            : entry.kind == PartHistoryKind::Sketch
                ? std::any_of(document.sketches.begin(), document.sketches.end(),
                    [&](const auto& value) {
                        return value.id == entry.id &&
                            value.owner_container_id.empty();
                    })
                : std::any_of(document.constructions.begin(),
                    document.constructions.end(),
                    [&](const auto& value) { return value.id == entry.id; });
        if (!exists || !ordered_ids.insert(entry.id).second) {
            throw std::runtime_error("Invalid or duplicate Part history entry");
        }
        document.history_order.push_back(std::move(entry));
    }
    const auto standalone_sketch_count = static_cast<std::size_t>(std::count_if(
        document.sketches.begin(), document.sketches.end(),
        [](const auto& sketch) { return sketch.owner_container_id.empty(); }));
    if (ordered_ids.size() != document.history.size() + standalone_sketch_count +
            document.constructions.size()) {
        throw std::runtime_error("Part history order does not cover every container");
    }
    document.history_cursor = root.at("history_cursor").get<std::size_t>();
    if (document.history_cursor > document.history_order.size()) {
        throw std::runtime_error("Part history cursor is outside history");
    }
    document.validate_sheet_from_body();
    document.validate_sheet_profiles();
    document.validate_mech_keyways();
    document.validate_mech_splines();
    document.validate_mech_gears();
    auto expected_operations = document.kernel_operations(false, true);
    const auto calculation_scope=conversion.calculation_scope(root);
    if(!calculation_scope.is_null()) {
        if(!calculation_scope.is_object()||calculation_scope.value("kind",std::string{})!="prefix"||
                !calculation_scope.contains("operation_count")||
                !calculation_scope.at("operation_count").is_number_unsigned())
            throw std::runtime_error("Unsupported calculated Body cache format");
        const auto count=calculation_scope.at("operation_count").get<std::size_t>();
        if(count==0||count>=expected_operations.size()||calculated_cache.empty()||
                calculation_scope.value("last_owner",std::string{})!=expected_operations[count-1].owner_id)
            throw std::runtime_error("Calculated history boundaries do not match document history");
        expected_operations.resize(count);
    }
    profile.phase("authored model");
    std::vector<zima::kernel::BodyResult> loaded_boundaries;
    std::size_t loaded_boundary_index{};
    const auto load_boundary=[&](const nlohmann::json& boundary) {
        if(std::getenv("ZIMA_CPP_PROFILE_NATIVE_IO")) {
            std::size_t frames{},body_boundaries{},body_inputs{},body_outputs{};
            const auto stored_bytes=[&](const char* key) {
                const auto found=boundary.find(key);
                if(found==boundary.end())return std::size_t{};
                if(found->is_string())return found->get_ref<const std::string&>().size();
                if(!active_cache_storage_strings||!found->is_object()||
                        found->size()!=1||!found->contains("$zima_cache")||
                        !found->at("$zima_cache").is_number_unsigned())return std::size_t{};
                const auto index=found->at("$zima_cache").get<std::size_t>();
                return index<active_cache_storage_strings->size()&&
                    active_cache_storage_strings->at(index)
                    ?active_cache_storage_strings->at(index)->size():std::size_t{};
            };
            if(const auto history=boundary.find("incremental_history");history!=boundary.end()&&history->is_object())
                frames=history->value("frames",nlohmann::json::array()).size();
            if(const auto histories=boundary.find("body_histories");histories!=boundary.end()&&histories->is_object()) {
                if(const auto rows=histories->find("boundaries");rows!=histories->end()&&rows->is_object())
                    for(const auto& [id,values]:rows->items())body_boundaries+=values.size();
                body_inputs=histories->value("inputs",nlohmann::json::object()).size();
                body_outputs=histories->value("outputs",nlohmann::json::object()).size();
            }
            std::fprintf(stderr,"Native IO boundary %zu frames=%zu body_boundaries=%zu inputs=%zu outputs=%zu kernel=%zu vertices=%zu edges=%zu\n",
                loaded_boundary_index,frames,body_boundaries,body_inputs,body_outputs,
                stored_bytes("kernel_shape"),stored_bytes("vertices_binary"),
                boundary.contains("edges") ? resolve_cache_array(boundary.at("edges"),
                    active_cache_storage_arrays).size() : std::size_t{});
        }
        const bool previous_body =
            boundary.value("body_source", "") == "previous_boundary";
        if (previous_body && loaded_boundaries.empty()) {
            throw std::runtime_error(
                "First calculated boundary cannot reuse a previous body");
        }
        auto loaded = previous_body
            ? loaded_boundaries.back()
            : load_body_result(boundary,{},active_cache_storage_strings,active_cache_storage_arrays);
        if (previous_body) {
            loaded.source_fingerprint =
                boundary.at("source_fingerprint").get<std::string>();
        }
        if (loaded.kernel_shape.empty() &&
            boundary.value("kernel_shape_source", "") == "step_parameter" &&
            loaded_boundary_index < expected_operations.size()) {
            const auto* step = std::get_if<zima::kernel::StepRequest>(
                &expected_operations[loaded_boundary_index].primitive);
            if (step == nullptr || !step->frozen_brep || step->frozen_brep->empty()) {
                throw std::runtime_error(
                    "Calculated STEP boundary has no frozen kernel source");
            }
            loaded.kernel_shape = step->frozen_brep;
        }
        if (boundary.value("original_references_mode", "full") == "append") {
            auto references = loaded_boundaries.empty()
                ? zima::kernel::ViewerReferenceGeometry{}
                : loaded_boundaries.back().mesh.original_references;
            append_reference_geometry(
                references, loaded.mesh.original_references);
            loaded.mesh.original_references = std::move(references);
        }
        loaded_boundaries.push_back(std::move(loaded));
        ++loaded_boundary_index;
        profile.phase("boundary load");
    };
    if(calculated_cache.is_array())for (const auto& boundary : calculated_cache) {
        load_boundary(boundary);
    } else if(calculated_cache.is_object()) {
        if(!known_final_body_cache_format(
                calculated_cache.value("format",std::string{}))||
            calculated_cache.value("operation_count",std::size_t{})!=expected_operations.size()||
            !calculated_cache.contains("final")||!calculated_cache.at("final").is_object())
            throw std::runtime_error("Unsupported calculated Body cache format");
        auto final=load_body_result(calculated_cache.at("final"),{},
            active_cache_storage_strings,active_cache_storage_arrays);
        profile.phase("final Body packet load");
        loaded_boundaries=restore_final_body_cache(std::move(final),expected_operations);
        loaded_boundary_index=loaded_boundaries.size();
        profile.phase("final Body history restoration");
    } else throw std::runtime_error("Calculated Body cache must be an array or object");
    if (!loaded_boundaries.empty() &&
        loaded_boundaries.size() != expected_operations.size()) {
        throw std::runtime_error(
            "Calculated history boundaries do not match document history");
    }
    const auto loaded_fingerprints=loaded_boundaries.empty()?std::vector<std::string>{}:
        zima::kernel::history_fingerprints(solid_state_calculation_operations(
            document,&loaded_boundaries,expected_operations));
    profile.phase("history fingerprints");
    std::unordered_set<std::string> available_owners;
    for (std::size_t boundary_index = 0;
         boundary_index < loaded_boundaries.size(); ++boundary_index) {
        available_owners.insert(expected_operations[boundary_index].owner_id);
        // Runtime reuse keys may differ between math libraries. Rebind only
        // after the exact persisted definition has been independently verified.
        loaded_boundaries[boundary_index].source_fingerprint = loaded_fingerprints.at(boundary_index+1);
        const auto validate_reference = [&](const auto& reference, bool may_be_invalid) {
            const bool owner_empty = reference.owner_id.empty();
            const bool key_empty = reference.semantic_key.empty();
            if (owner_empty != key_empty || (!may_be_invalid && owner_empty) ||
                (!owner_empty && !available_owners.contains(reference.owner_id)) ||
                !reference.instance_path.empty()) {
                throw std::runtime_error(
                    "Calculated topology reference has invalid owner/key: owner='" +
                    reference.owner_id + "', key='" + reference.semantic_key + "'");
            }
        };
        const auto& mesh = loaded_boundaries[boundary_index].mesh;
        for (const auto& reference : mesh.triangle_references) {
            validate_reference(reference, true);
        }
        for (const auto& edge : mesh.edges) {
            validate_reference(edge.reference, true);
        }
        for (const auto& point : mesh.points) {
            validate_reference(point.reference, false);
        }
        for (const auto& axis : mesh.axes) {
            validate_reference(axis.reference, false);
        }
        for (const auto& dimension : mesh.dimensions) {
            validate_reference(dimension.reference, false);
        }
        const auto& references = mesh.original_references;
        if (references.triangles.size() % 3 != 0 ||
            references.triangle_references.size() != references.triangles.size() / 3) {
            throw std::runtime_error(
                "Calculated original-reference triangles are not aligned");
        }
        for (const auto index : references.triangles) {
            if (index >= references.vertices.size()) {
                throw std::runtime_error(
                    "Calculated original-reference triangle is invalid");
            }
        }
        for (const auto& reference : references.triangle_references) {
            validate_reference(reference, false);
        }
        for (const auto& edge : references.edges) {
            validate_reference(edge.reference, false);
        }
        for (const auto& point : references.points) {
            validate_reference(point.reference, false);
        }
        for (const auto& axis : references.axes) {
            validate_reference(axis.reference, false);
        }
    }
    if (calculated_boundaries != nullptr) {
        *calculated_boundaries = std::move(loaded_boundaries);
    }
    profile.phase("boundary validation");
    conversion.initialize_extension(document);
    if(conversion.source_version>=86)document.sketch_trusses=read_truss_studies(root.at("sketch_truss"),false,conversion.source_version);
    document.synchronize_dimension_identifiers();
    profile.phase("dimension identifiers");
    return document;
}

nlohmann::json PartDocument::serialized(
    const std::vector<zima::kernel::BodyResult>& calculated_boundaries,
    const zima::document::DocumentCopyIdentity& copy,
    bool compact_cache, CacheStorageSources* cache_sources) const {
    validate_general_surface_document_ownership(*this);
    validate_sheet_from_body();
    validate_sheet_profiles();
    validate_mech_keyways();
    validate_mech_splines();
    validate_mech_gears();
    // Recoverable model errors must not prevent saving the authored document.
    // Structural ownership is checked independently below, including failed
    // containers; only calculation-dependent validation may be skipped.
    auto expected_operations = kernel_operations(false, true);
    std::set<std::string> failed_containers;
    for(const auto& operation:expected_operations)
        if(!operation.input_error.empty()||!operation.reported_error.empty())
            failed_containers.insert(operation.owner_id);
    for(const auto& boundary:calculated_boundaries)
        for(const auto& [owner,error]:boundary.calculation_errors)failed_containers.insert(owner);
    nlohmann::json serialized_history = nlohmann::json::array();
    std::unordered_set<std::string> container_ids;
    for (const auto& container : history) {
        if (container.id.empty() || !container_ids.insert(container.id).second) {
            throw std::runtime_error("History container IDs must be non-empty and unique");
        }
        if (container.name.empty()) {
            throw std::runtime_error("History container name must not be empty");
        }
        if (container.feature_id.empty() || container.feature_id == container.id ||
            container.feature_parent_id != container.id ||
            container.container_origin != create_container_origin(container.id)) {
            throw std::runtime_error("History container hierarchy is invalid");
        }
        if(container.feature_kind==FeatureKind::Sweep2D || container.feature_kind==FeatureKind::HelicalSweep) {
            std::set<std::string> sketch_ids;
            const auto validate_sketch=[&](const auto& data) {
                const auto sketch=zima::sketcher::Sketch::from_serialized(data);
                if(sketch.owner_container_id!=container.id || !sketch_ids.insert(sketch.id).second)
                    throw std::runtime_error(container.feature_kind==FeatureKind::Sweep2D
                        ?"Neplatné vlastnictví skic 2D tažení":"Neplatné vlastnictví skic šroubovicového tažení");
            };
            if(container.feature_kind==FeatureKind::Sweep2D)
                for(const auto& data:container.sweep2d.sketches())validate_sketch(data);
            else for(const auto& data:container.helical.sketches)validate_sketch(data);
        }
        if ((container.feature_kind == FeatureKind::Fillet || container.feature_kind == FeatureKind::Chamfer) &&
            !failed_containers.contains(container.id) &&
            (!valid_edge_treatment_values(container.feature_kind, container.edge_treatment) ||
             container.combine_mode != CombineMode::Add))
            throw std::runtime_error("Invalid Fillet/Chamfer parameters");
        if(!removed_reference_states.contains(container.id) && !failed_containers.contains(container.id)) {
        if(container.feature_kind==FeatureKind::DerivedCopy) {
            auto parameters=container.derived_copy;
            if(parameters.source_ids.empty()||
                    std::set<std::string>(parameters.source_ids.begin(),
                        parameters.source_ids.end()).size()!=
                        parameters.source_ids.size())
                throw std::runtime_error(
                    "Copy requires distinct nonempty sources.");
            resolve_copy_reference(parameters,container.id,container.placement,{});
        } else if (is_solid_state(container.feature_kind)) {
            require_default_sketch_feature_placement(container.placement);
            const auto& state=container.solid_state;
            const std::set<std::string> unique(state.owners.begin(),state.owners.end());
            if(container.combine_mode!=CombineMode::Add||unique.size()!=state.owners.size()||
                unique.contains("")||(!state.all&&unique.empty())||!std::isfinite(state.coefficient)||state.coefficient<=0||
                (container.feature_kind==FeatureKind::RestoreShape&&state.coefficient!=1))
                throw std::runtime_error("Invalid solid state parameters.");
        } else if (is_sheet_state(container.feature_kind)) {
            require_default_sketch_feature_placement(container.placement);
            const std::set<std::string> unique(container.sheet_state.owners.begin(),container.sheet_state.owners.end());
            if(container.combine_mode!=CombineMode::Add||unique.size()!=container.sheet_state.owners.size()||
                unique.contains("")||(!container.sheet_state.all&&unique.empty()))throw std::runtime_error("Invalid sheet state parameters.");
        } else if (container.feature_kind == FeatureKind::Loft) {
            validate_loft(container);
        } else if (container.feature_kind == FeatureKind::GeneralSurface) {
            validate_general_surface(container);
        } else if (container.feature_kind == FeatureKind::SurfaceTrim) {
            require_default_sketch_feature_placement(container.placement);
            if(container.combine_mode!=CombineMode::Add)throw std::runtime_error("A surface cannot subtract material.");
            validate_surface_trim(container);
        } else if (container.feature_kind == FeatureKind::SurfaceIntersection) {
            require_default_sketch_feature_placement(container.placement);
            if(container.combine_mode!=CombineMode::Add)throw std::runtime_error("A surface cannot subtract material.");
            for(const auto& face:container.surface_intersection.faces)
                if(!face.valid()||!face.instance_path.empty())throw std::runtime_error("Intersection face reference is invalid.");
            if(container.surface_intersection.faces[0]==container.surface_intersection.faces[1])
                throw std::runtime_error("Intersection requires two different original faces and a positive tolerance.");
        } else if (container.feature_kind == FeatureKind::SheetForm) {
            validate_sheet_form_parameters(container.sheet_form);
            if(container.combine_mode!=CombineMode::Add)throw std::invalid_argument("Invalid FORM definition.");
        } else if (container.feature_kind == FeatureKind::SurfaceThicken) {
            require_default_sketch_feature_placement(container.placement);
            validate_surface_thicken_parameters(container.surface_thicken);
            if(container.combine_mode!=CombineMode::Add)throw std::runtime_error("Invalid surface thickening definition.");
        } else if (container.feature_kind == FeatureKind::SurfaceSewing) {
            require_default_sketch_feature_placement(container.placement);
            if(container.combine_mode!=CombineMode::Add)throw std::runtime_error("A surface cannot subtract material.");
            if(container.surface_sewing.faces.size()<2)throw std::runtime_error("Sewing requires at least two surfaces and a positive tolerance.");
            std::set<std::tuple<std::string,std::string,std::string>> unique;
            for(const auto& face:container.surface_sewing.faces)
                if(!face.valid()||!face.instance_path.empty()||!unique.emplace(face.owner_id,face.semantic_key,face.instance_path).second)
                    throw std::runtime_error("Sewing surface reference is invalid.");
        } else if (container.feature_kind == FeatureKind::BoundarySurface) {
            require_default_sketch_feature_placement(container.placement);
            if(container.combine_mode!=CombineMode::Add)throw std::runtime_error("A surface cannot subtract material.");
            if(container.boundary_surface.boundaries.size()<2)throw std::runtime_error("Boundary surface requires at least two boundaries.");
            for(const auto& boundary:container.boundary_surface.boundaries) {
                if(boundary.owner_id.empty()||(boundary.kind==BoundaryCurveSource::Kind::Edge&&boundary.curve_id.empty()))
                    throw std::runtime_error("Boundary surface requires all boundary references.");
                if(static_cast<unsigned>(boundary.continuity)>2)throw std::runtime_error("Invalid boundary surface definition.");
                if(boundary.continuity!=kernel::SurfaceContinuity::G0 &&
                    (boundary.kind!=BoundaryCurveSource::Kind::Edge||!boundary.support||!boundary.support->valid()||!boundary.support->instance_path.empty()))
                    throw std::runtime_error("G1 and G2 require an original edge and its supporting face.");
            }
        } else if (container.feature_kind == FeatureKind::SheetTransition) {
            const auto& p=container.sheet_transition;
            if(container.combine_mode!=CombineMode::Add||p.sketches[0].empty()||p.sketches[1].empty()||p.sketches[0]==p.sketches[1]||
                p.facets[0]<2||p.facets[1]<2||p.facets[0]>128||p.facets[1]>128||
                !std::isfinite(p.thickness)||p.thickness<=0||!std::isfinite(p.inside_radius)||p.inside_radius<=0||
                !std::isfinite(p.k_factor)||p.k_factor<0||p.k_factor>1)
                throw std::runtime_error("Invalid transition sheet parameters");
            auto framed=container;reframe_sheet_transition(framed);
        } else if (container.feature_kind == FeatureKind::Sketch) {
            if (std::none_of(sketches.begin(), sketches.end(), [&](const auto& sketch) {
                    return sketch.owner_container_id == container.id;
                })) {
                throw std::runtime_error("Sketch container does not own a Sketch");
            }
        } else if (container.feature_kind == FeatureKind::Flat) {
            const auto sketch=std::ranges::find(sketches,container.flat.sketch_id,&zima::sketcher::Sketch::id);
            if(sketch==sketches.end())throw std::runtime_error("Flat source Sketch is missing.");
            static_cast<void>(flat_request(container,*sketch,sheet_metal_defaults(*this)));
        } else if (container.feature_kind == FeatureKind::Bend) {
            const auto sketch=std::ranges::find(sketches,container.bend.sketch_id,&zima::sketcher::Sketch::id);
            if(sketch==sketches.end())throw std::runtime_error("Bend source Sketch is missing.");
            std::set<std::string> ids{sketch->id};
            for(const auto& data:container.bend.auxiliary_sketches) {
                if(data.empty())throw std::runtime_error("Bend auxiliary Sketch is missing.");
                const auto auxiliary=zima::sketcher::Sketch::from_serialized(data);
                if(auxiliary.owner_container_id!=container.id||!ids.insert(auxiliary.id).second)
                    throw std::runtime_error("Invalid Bend Sketch ownership.");
            }
            static_cast<void>(bend_request(container,*sketch,sheet_metal_defaults(*this)));
        } else if (container.feature_kind == FeatureKind::LineBend) {
            const auto sketch=std::ranges::find(sketches,
                container.line_bend.sketch_id,&zima::sketcher::Sketch::id);
            if(sketch==sketches.end())throw std::runtime_error(
                "Line Bend source Sketch is missing.");
            static_cast<void>(line_bend_request(container,*sketch,
                sheet_metal_defaults(*this)));
        } else if (container.feature_kind == FeatureKind::Holes) {
            const auto sketch = std::ranges::find(sketches, container.holes.sketch_id, &zima::sketcher::Sketch::id);
            if (sketch == sketches.end()) throw std::runtime_error("Otvory nemají zdrojovou skicu.");
            static_cast<void>(holes_request(container, *sketch));
        } else if (container.feature_kind == FeatureKind::Hole) {
            const auto profile = zima::sketcher::Sketch::from_serialized(
                container.hole.sketch_serialized);
            const auto chamfer_profile = zima::sketcher::Sketch::from_serialized(
                container.hole.chamfer_sketch_serialized);
            const auto tip_profile = zima::sketcher::Sketch::from_serialized(
                container.hole.tip_sketch_serialized);
            if (profile.id != container.hole.sketch_id ||
                profile.owner_container_id != container.id ||
                chamfer_profile.id != container.hole.chamfer_sketch_id ||
                chamfer_profile.owner_container_id != container.id ||
                chamfer_profile.plane != zima::sketcher::SketchPlane::XZ ||
                tip_profile.id != container.hole.tip_sketch_id ||
                tip_profile.owner_container_id != container.id ||
                tip_profile.plane != zima::sketcher::SketchPlane::XZ ||
                std::any_of(container.hole.chamfer_point_ids.begin(),
                    container.hole.chamfer_point_ids.end(), [&](const auto& id) {
                        return id.empty() || chamfer_profile.find_point(id) == nullptr;
                    }) ||
                std::any_of(container.hole.tip_point_ids.begin(),
                    container.hole.tip_point_ids.end(), [&](const auto& id) {
                        return id.empty() || tip_profile.find_point(id) == nullptr;
                    }) ||
                std::none_of(chamfer_profile.segments.begin(),
                    chamfer_profile.segments.end(), [&](const auto& segment) {
                        return segment.id == container.hole.chamfer_axis_segment_id &&
                            segment.construction && segment.centerline;
                    }) ||
                std::none_of(tip_profile.segments.begin(),
                    tip_profile.segments.end(), [&](const auto& segment) {
                        return segment.id == container.hole.tip_axis_segment_id &&
                            segment.construction && segment.centerline;
                    }) ||
                std::none_of(profile.circles.begin(), profile.circles.end(),
                    [&](const auto& circle) {
                        return circle.id == container.hole.circle_id &&
                            !circle.construction;
                    })) {
                throw std::runtime_error("Neplatná profilová skica otvoru");
            }
            require_positive(container.hole.diameter, "diameter");
            require_positive(container.hole.bore_length, "bore_length");
            if (!std::isfinite(container.hole.entrance_chamfer) ||
                container.hole.entrance_chamfer < 0.0 ||
                !std::isfinite(container.hole.exit_chamfer) ||
                container.hole.exit_chamfer < 0.0 ||
                !std::isfinite(container.hole.drill_point_angle_degrees) ||
                container.hole.drill_point_angle_degrees <= 0.0 ||
                container.hole.drill_point_angle_degrees >= 180.0 ||
                container.combine_mode != CombineMode::Subtract) {
                throw std::runtime_error("Neplatné parametry otvoru");
            }
            if (container.hole.thread_enabled) {
                require_positive(container.hole.thread_nominal_diameter,
                    "thread_nominal_diameter");
                require_positive(container.hole.thread_pitch, "thread_pitch");
                require_positive(container.hole.thread_length, "thread_length");
                if (container.hole.thread_length > container.hole.bore_length) {
                    throw std::runtime_error("Závit přesahuje délku otvoru");
                }
            }
        } else if (container.feature_kind == FeatureKind::Thread) {
            require_positive(container.thread.nominal_diameter, "nominal_diameter");
            require_positive(container.thread.pitch, "pitch");
            require_positive(container.thread.profile_diameter, "profile_diameter");
            require_positive(container.thread.length_forward, "length_forward");
            require_positive(container.thread.length_reverse, "length_reverse");
            const auto missing_target = [](EndCondition condition,
                    const auto& targets) {
                return condition == EndCondition::UpTo &&
                    (targets.empty() || !targets.front().reference.valid());
            };
            if (missing_target(container.thread.end_condition_forward,
                    container.thread.end_targets_forward) ||
                (container.thread.enabled &&
                 missing_target(container.thread.length_end_condition,
                    container.thread.length_end_targets))) {
                throw std::runtime_error("Chybí cílová reference závitu");
            }
        } else if (container.feature_kind == FeatureKind::ShaftThread) {
            const auto& p=container.shaft_thread;
            require_positive(p.root_diameter,"shaft root diameter");
            require_positive(p.nominal_diameter,"shaft nominal diameter");
            require_positive(p.pitch,"shaft thread pitch");require_positive(p.length,"shaft thread length");
            if (!std::isfinite(p.runout_pitch_factor) || p.runout_pitch_factor<0 ||
                !p.cylinder.valid() || !p.start.valid() ||
                (p.chamfer && !p.chamfer->valid()) ||
                (p.end_condition==EndCondition::UpTo && (!p.end || !p.end->valid())))
                throw std::runtime_error("Neplatné parametry nebo reference vnějšího závitu.");
        } else if (container.feature_kind == FeatureKind::DrillPoint) {
            if (std::ranges::any_of(container.drill_point.bottom_faces,
                    [](const auto& face) {
                        return !face.valid() || !face.instance_path.empty();
                    }) ||
                !std::isfinite(container.drill_point.included_angle_degrees) ||
                container.drill_point.included_angle_degrees <= 0.0 ||
                container.drill_point.included_angle_degrees >= 180.0) {
                throw std::runtime_error("Neplatná vrtací špička");
            }
        } else if (container.feature_kind == FeatureKind::TwistedSheet) {
            const auto& p=container.twisted_sheet;
            require_positive(p.width,"Twisted sheet width");
            require_positive(p.length,"Twisted sheet length");
            require_positive(p.thickness,"Twisted sheet thickness");
            if(!std::isfinite(p.angle_degrees)||p.angle_degrees<=0||p.angle_degrees>36000)
                throw std::runtime_error("Invalid Twisted Sheet angle");
            static_cast<void>(twisted_sheet_developed_length(p));
        } else if (container.feature_kind == FeatureKind::Extrusion) {
            if (!std::isfinite(container.extrusion.profile_plane_offset) ||
                container.extrusion.sketch_id.empty()) {
                throw std::runtime_error("Extrusion references a missing Sketch");
            }
            require_positive(container.extrusion.height, "extrusion height");
            validate_extrusion_direction(container.extrusion.direction);
            if (container.extrusion.extent == ExtrusionExtent::UpToPlane) {
                const auto& normal = container.extrusion.target_plane_normal;
                if (container.extrusion.direction == ExtrusionDirection::Symmetric ||
                    !container.extrusion.target_face.valid() ||
                    std::sqrt(normal.x * normal.x + normal.y * normal.y +
                              normal.z * normal.z) <= 1e-12) {
                    throw std::runtime_error("Invalid Extrusion target plane");
                }
            } else if (container.extrusion.extent == ExtrusionExtent::UpToSurface) {
                if (container.extrusion.direction == ExtrusionDirection::Symmetric ||
                    !container.extrusion.target_face.valid() ||
                    container.extrusion.target_surface_triangles.empty() ||
                    container.extrusion.target_surface_triangles.size() % 3 != 0) {
                    throw std::runtime_error("Invalid Extrusion target surface");
                }
            } else if (container.extrusion.extent == ExtrusionExtent::ThroughAll &&
                       container.combine_mode != CombineMode::Subtract) {
                throw std::runtime_error("Through-all Extrusion must subtract");
            }
        } else if (container.feature_kind == FeatureKind::Feature) {
            validate_feature_parameters(container.feature);
            if(container.feature.sketch_id.empty())throw std::runtime_error("Invalid Feature definition.");
        } else if (container.feature_kind == FeatureKind::Revolution) {
            if (container.revolution.sketch_id.empty() ||
                !std::isfinite(container.revolution.profile_plane_offset) ||
                !std::isfinite(container.revolution.angle_degrees) ||
                container.revolution.angle_degrees <= 0.0 ||
                container.revolution.angle_degrees > 360.0 ||
                !std::isfinite(container.revolution.angle_reverse) ||
                container.revolution.angle_reverse <= 0.0 ||
                container.revolution.angle_degrees +
                    (container.revolution.extent_mode == ProfileExtentMode::OneSide
                        ? 0.0
                        : container.revolution.extent_mode == ProfileExtentMode::Symmetric
                            ? container.revolution.angle_degrees
                            : container.revolution.angle_reverse) > 360.0) {
                throw std::runtime_error("Invalid Revolution parameters");
            }
        } else if (container.feature_kind == FeatureKind::Sweep2D) {
            std::set<std::string> ids;
            for(const auto& data:container.sweep2d.sketches()){const auto sketch=zima::sketcher::Sketch::from_serialized(data);
                if(sketch.owner_container_id!=container.id||!ids.insert(sketch.id).second)throw std::runtime_error("Neplatné vlastnictví skic 2D tažení");}
            // Persistence validates ownership and Sketch data, not whether an
            // unfinished/failed feature can calculate a body. The recovered
            // history operations below retain its calculation error and inputs.
        } else if (container.feature_kind == FeatureKind::HelicalSweep) {
            std::set<std::string> ids;
            for(const auto& data:container.helical.sketches){const auto s=zima::sketcher::Sketch::from_serialized(data);
                if(s.owner_container_id!=container.id||!ids.insert(s.id).second)throw std::runtime_error("Neplatné vlastnictví skic šroubovicového tažení");}
            if (container.helical.curve_only)
                static_cast<void>(helical_curve_geometry(container));
            else
                static_cast<void>(helical_sweep_request(container));
        } else if (container.feature_kind == FeatureKind::Sweep3D) {
            const auto& path = container.sweep3d.path;
            if (path.kind != ConstructionKind::Curve3D ||
                path.parent_construction_id != container.id ||
                path.id.empty() || path.entity_id != path.id + ":entity" ||
                path.entity_parent_id != path.id ||
                path.container_origin != create_container_origin(path.id) ||
                path.curve_points.size() < 2 ||
                container.sweep3d.profiles.empty()) {
                throw std::runtime_error("Invalid Sweep/Loft path");
            }
            std::unordered_set<std::string> profile_ids;
            std::unordered_set<std::string> profile_points;
            for (const auto& profile : container.sweep3d.profiles) {
                if (profile.id.empty() || profile.point_id.empty() ||
                    profile.sketch_id.empty() ||
                    !profile_ids.insert(profile.id).second ||
                    !profile_points.insert(profile.point_id + (profile.incoming ? ":in" : ":out")).second ||
                    std::none_of(path.curve_points.begin(),
                        path.curve_points.end(), [&](const auto& point) {
                            return point.id == profile.point_id;
                        })) {
                    throw std::runtime_error(
                        "Invalid Sweep/Loft profile relation");
                }
                const auto sketch = zima::sketcher::Sketch::from_serialized(
                    profile.sketch_serialized);
                if (sketch.id != profile.sketch_id ||
                    sketch.owner_container_id != container.id) {
                    throw std::runtime_error(
                        "Invalid Sweep/Loft profile Sketch identity");
                }
            }
        } else if (container.feature_kind == FeatureKind::ImportedStep) {
            if (container.imported_step.source_path.empty() ||
                !container.imported_step.frozen_brep ||
                container.imported_step.frozen_brep->empty()) {
                throw std::runtime_error("Invalid imported STEP parameters");
            }
        } else if (container.feature_kind == FeatureKind::Shell) {
            std::set<std::pair<std::string, std::string>> unique_faces;
            if (!std::isfinite(container.shell.thickness) ||
                container.shell.thickness < 0.0 ||
                std::any_of(container.shell.selected_faces.begin(),
                    container.shell.selected_faces.end(), [&](const auto& face) {
                        return !face.valid() || !face.instance_path.empty() ||
                            !unique_faces.emplace(
                                face.owner_id, face.semantic_key).second;
                    }) ||
                container.combine_mode != CombineMode::Add) {
                throw std::runtime_error("Invalid Shell parameters");
            }
        } else if (container.feature_kind == FeatureKind::SheetFromBody) {
            const auto& conversion=container.sheet_from_body;
            if(!conversion.child_bindings.empty()&&
                    conversion.child_bindings.size()!=
                        conversion.generated_features.size()||
               !std::isfinite(conversion.thickness)||
               conversion.thickness<.001||conversion.thickness>1000000||
               container.combine_mode!=CombineMode::Add)
                throw std::runtime_error(
                    "Invalid Sheet from Body parameters");
        } else if (container.feature_kind == FeatureKind::SheetProfile) {
            const auto& profile = container.sheet_profile;
            if (profile.sketch_id.empty() ||
                profile.start_point_id.empty() ||
                profile.master_feature_id.empty() ||
                !std::isfinite(profile.thickness) ||
                profile.thickness < .001 || profile.thickness > 1000000 ||
                (profile.material_side != 1 && profile.material_side != -1) ||
                container.combine_mode != CombineMode::Add) {
                throw std::runtime_error("Invalid Sheet Profile parameters");
            }
            validate_sheet_profile_width(profile);
        } else if (container.feature_kind == FeatureKind::MechKeyway) {
            validate_mech_keyway(container.mech_keyway);
        } else if (container.feature_kind == FeatureKind::MechSpline) {
            validate_mech_spline(container.mech_spline);
            validate_feature_parameters(container.feature);
            if(container.combine_mode!=CombineMode::Subtract)
                throw std::invalid_argument("Spline must subtract material");
        } else if (container.feature_kind == FeatureKind::MechGear) {
            validate_mech_gear(container.mech_gear);
            validate_feature_parameters(container.feature);
        } else if (container.feature_kind == FeatureKind::MechVPulley) {
            validate_mech_v_pulley(container.mech_v_pulley);
        } else if (container.feature_kind == FeatureKind::MechGroove) {
            validate_mech_groove(container.mech_groove);
            if(container.combine_mode!=CombineMode::Subtract)
                throw std::invalid_argument("Groove must subtract material");
        } else if (container.edge_treatment.routes.empty() ||
                   std::any_of(container.edge_treatment.routes.begin(),
                       container.edge_treatment.routes.end(),
                       [](const auto& route) { return route.empty(); }) ||
                   std::any_of(container.edge_treatment.routes.begin(),
                       container.edge_treatment.routes.end(), [](const auto& route) {
                           return std::any_of(route.begin(), route.end(),
                               [](const auto& edge) {
                                   return !edge.valid() ||
                                       !edge.instance_path.empty();
                               });
                       }) ||
                   !valid_edge_treatment_values(
                       container.feature_kind, container.edge_treatment) ||
                   container.combine_mode != CombineMode::Add) {
            throw std::runtime_error("Invalid Fillet/Chamfer parameters");
        }
        }
        validate_placement(container.placement);
        if (container.feature_kind == FeatureKind::Fillet ||
            container.feature_kind == FeatureKind::Chamfer ||
            container.feature_kind == FeatureKind::Shell) {
            require_default_sketch_feature_placement(container.placement);
        }
        nlohmann::json serialized = {
            {"id", container.id}, {"value_locks", container.value_locks},
            {"feature_id", container.feature_id},
            {"feature_parent_id", container.feature_parent_id},
            {"type", container.feature_kind == FeatureKind::DerivedCopy ? "derived_copy"
                : container.feature_kind == FeatureKind::Flat ? "flat"
                : container.feature_kind == FeatureKind::SheetFromBody ? "sheet_from_body"
                : container.feature_kind == FeatureKind::SheetProfile ? "sheet_profile"
                : container.feature_kind == FeatureKind::MechKeyway ? "mech_keyway"
                : container.feature_kind == FeatureKind::MechVPulley ? "mech_v_pulley"
                : container.feature_kind == FeatureKind::MechGroove ? "mech_groove"
                : container.feature_kind == FeatureKind::MechSpline ? "mech_spline"
                : container.feature_kind == FeatureKind::MechGear ? "mech_gear"
                : container.feature_kind == FeatureKind::Bend ? "bend"
                : container.feature_kind == FeatureKind::LineBend ? "line_bend"
                : container.feature_kind == FeatureKind::Unbend ? "unbend"
                : container.feature_kind == FeatureKind::Straighten ? "straighten"
                : container.feature_kind == FeatureKind::RestoreShape ? "restore_shape"
                : container.feature_kind == FeatureKind::BendBack ? "bend_back"
                : container.feature_kind == FeatureKind::Holes ? "holes"
                : container.feature_kind == FeatureKind::Sketch ? "sketch"
                : container.feature_kind == FeatureKind::TwistedSheet
                    ? "twisted_sheet"
                : container.feature_kind == FeatureKind::Feature ? "feature"
                : container.feature_kind == FeatureKind::SheetTransition ? "sheet_transition"
                : container.feature_kind == FeatureKind::BoundarySurface ? "boundary_surface"
                : container.feature_kind == FeatureKind::SheetForm ? "sheet_form"
                : container.feature_kind == FeatureKind::SurfaceThicken ? "surface_thicken"
                : container.feature_kind == FeatureKind::SurfaceSewing ? "surface_sewing"
                : container.feature_kind == FeatureKind::SurfaceTrim ? "surface_trim"
                : container.feature_kind == FeatureKind::SurfaceIntersection ? "surface_intersection"
                : container.feature_kind == FeatureKind::Loft ? "loft"
                : container.feature_kind == FeatureKind::GeneralSurface ? "general_surface"
                : container.feature_kind == FeatureKind::Extrusion
                    ? "extrusion"
                : container.feature_kind == FeatureKind::Revolution
                    ? "revolution"
                : container.feature_kind == FeatureKind::Sweep2D ? "sweep2d"
                : container.feature_kind == FeatureKind::HelicalSweep ? "helical_sweep"
                : container.feature_kind == FeatureKind::Sweep3D
                    ? "sweep3d"
                : container.feature_kind == FeatureKind::ImportedStep
                    ? "imported_step"
                : container.feature_kind == FeatureKind::Fillet
                    ? "fillet"
                : container.feature_kind == FeatureKind::Chamfer
                    ? "chamfer"
                : container.feature_kind == FeatureKind::Shell
                    ? "shell"
                : container.feature_kind == FeatureKind::ShaftThread
                    ? "shaft_thread"
                : container.feature_kind == FeatureKind::Thread
                    ? "thread"
                : container.feature_kind == FeatureKind::DrillPoint
                    ? "drill_point" : "hole"},
            {"name", container.name},
            {"origin_point_visible",container.origin_point_visible},
            {"origin_text_visible",container.origin_text_visible},
            {"combine", container.combine_mode == CombineMode::Subtract
                ? "subtract" : "add"}, {"suppressed", container.suppressed},
            {"container_origin", {
                {"id", container.container_origin.id},
                {"parent_id", container.container_origin.parent_id},
                {"name", container.container_origin.name},
                {"locked", container.container_origin.locked},
                {"children", nlohmann::json::array()},
            }},
        };
        if (!container.sheet_profile_binding.parent_id.empty()) {
            if (container.sheet_profile_binding.curve_id.empty() ||
                (container.feature_kind != FeatureKind::Flat &&
                 container.feature_kind != FeatureKind::Bend)) {
                throw std::runtime_error(
                    "Invalid Sheet Profile child binding");
            }
            serialized["sheet_profile_binding"] = {
                {"parent_id",container.sheet_profile_binding.parent_id},
                {"curve_id",container.sheet_profile_binding.curve_id},
                {"reversed",container.sheet_profile_binding.reversed},
                {"width",container.sheet_profile_binding.width
                    ?serialize_feature_parameters(*container.sheet_profile_binding.width)
                    :nlohmann::json(nullptr)}};
        }
        if(container.feature_kind==FeatureKind::Sweep2D || container.feature_kind==FeatureKind::Sweep3D || container.feature_kind==FeatureKind::HelicalSweep || container.feature_kind==FeatureKind::Loft) {
            static_cast<void>(container.sweep_precision.effective());
            serialized["sweep_precision"]={{"default_mm",container.sweep_precision.default_tolerance},
                {"custom_mm",container.sweep_precision.custom_tolerance?nlohmann::json(*container.sweep_precision.custom_tolerance):nlohmann::json(nullptr)}};
        }
        for (const auto& child : container.container_origin.children) {
            serialized["container_origin"]["children"].push_back({
                {"id", child.id}, {"parent_id", child.parent_id},
                {"name", child.name},
                {"kind", child.kind == OriginChildKind::Point ? "point"
                    : child.kind == OriginChildKind::Axis ? "axis" : "plane"},
                {"key", child.key}, {"locked", child.locked},
            });
        }
        if (container.feature_kind != FeatureKind::Fillet &&
            container.feature_kind != FeatureKind::Chamfer &&
            container.feature_kind != FeatureKind::Shell) {
            nlohmann::json placement_references = nlohmann::json::array();
            for (const auto& reference : container.placement.references) {
                if (reference.owner_id.empty() || reference.semantic_key.empty()) {
                    throw std::runtime_error("Invalid placement reference");
                }
                placement_references.push_back(reference);
            }
            serialized["placement"] = {
                {"value_locks",container.placement.value_locks},
                {"x", container.placement.x},
                {"y", container.placement.y},
                {"z", container.placement.z},
                {"rotation_x", container.placement.rotation_x},
                {"rotation_y", container.placement.rotation_y},
                {"rotation_z", container.placement.rotation_z},
                {"rotation_offset_x", container.placement.rotation_offset_x},
                {"rotation_offset_y", container.placement.rotation_offset_y},
                {"rotation_offset_z", container.placement.rotation_offset_z},
                {"absolute_rotation_x", container.placement.absolute_rotation_x},
                {"absolute_rotation_y", container.placement.absolute_rotation_y},
                {"absolute_rotation_z", container.placement.absolute_rotation_z},
                {"orientation_back", container.placement.orientation_back},
                {"orientation_quarter_turns",
                    container.placement.orientation_quarter_turns},
                {"reference_valid", container.placement.reference_valid},
                {"references", std::move(placement_references)},
            };
        }
        if(!container.mech_keyway_binding.parent_id.empty())
            serialized["mech_keyway_binding"]={{"parent_id",container.mech_keyway_binding.parent_id},
                {"role",container.mech_keyway_binding.role}};
        if(!container.mech_spline_binding.parent_id.empty())
            serialized["mech_spline_binding"]={{"parent_id",container.mech_spline_binding.parent_id},
                {"role",container.mech_spline_binding.role}};
        if(!container.mech_gear_binding.parent_id.empty())
            serialized["mech_gear_binding"]={{"parent_id",container.mech_gear_binding.parent_id},
                {"role",container.mech_gear_binding.role}};
        if (container.feature_kind == FeatureKind::MechKeyway) {
            serialized["mech_keyway"]=serialize_mech_keyway(container.mech_keyway);
        } else if (container.feature_kind == FeatureKind::MechSpline) {
            serialized["mech_spline"]=serialize_mech_spline(container.mech_spline);
            serialized["spline_tool"]=serialize_feature_parameters(container.feature);
        } else if (container.feature_kind == FeatureKind::MechGear) {
            serialized["mech_gear"]=serialize_mech_gear(container.mech_gear);
            serialized["gear_widths"]=serialize_feature_parameters(container.feature);
        } else if (container.feature_kind == FeatureKind::MechVPulley) {
            serialized["mech_v_pulley"]=serialize_mech_v_pulley(container.mech_v_pulley);
        } else if (container.feature_kind == FeatureKind::MechGroove) {
            serialized["mech_groove"]=serialize_mech_groove(container.mech_groove);
        } else if (container.feature_kind == FeatureKind::DerivedCopy) {
            serialized["derived_copy"]=container.derived_copy;
        } else if (container.feature_kind == FeatureKind::Sketch) {
            // No additional feature parameters: the owned Sketch is stored
            // in the document sketch collection.
        } else if (is_solid_state(container.feature_kind)) {
            serialized["solid_state"]={{"all",container.solid_state.all},{"coefficient",container.solid_state.coefficient},{"owners",container.solid_state.owners}};
        } else if (is_sheet_state(container.feature_kind)) {
            serialized["sheet_state"]={{"all",container.sheet_state.all},{"owners",container.sheet_state.owners}};
        } else if (container.feature_kind == FeatureKind::SheetFromBody) {
            const auto& conversion=container.sheet_from_body;
            serialized["sheet_from_body"]={
                {"version",2},
                {"boundary_source_inputs",conversion.boundary_source_inputs},
                {"boundary_graph",conversion.boundary_graph.empty()?nlohmann::json(nullptr):
                    nlohmann::json::parse(conversion.boundary_graph)},
                {"generated_features",conversion.generated_features},
                {"child_bindings",nlohmann::json::array()},
                {"source_body_id",conversion.source_body_id},
                {"source_face",serialize_sheet_source_face_binding(
                    conversion.source_face)},
                {"included_faces",nlohmann::json::array()},
                {"rip_sketches",conversion.rip_sketches},
                {"thickness",conversion.thickness},
                {"thickness_override",conversion.thickness_override},
                {"replaces_body",conversion.replaces_body}};
            for(const auto& binding:conversion.child_bindings)
                serialized["sheet_from_body"]["child_bindings"].push_back(
                    serialize_sheet_source_binding(binding));
            for(const auto& face:conversion.included_faces)
                serialized["sheet_from_body"]["included_faces"].push_back(
                    serialize_sheet_source_face_binding(face));
        } else if (container.feature_kind == FeatureKind::SheetProfile) {
            const auto& profile = container.sheet_profile;
            if (profile.sketch_id.empty() || profile.start_point_id.empty() ||
                !std::isfinite(profile.thickness) ||
                profile.thickness < .001 || profile.thickness > 1000000 ||
                (profile.material_side != 1 && profile.material_side != -1)) {
                throw std::runtime_error("Invalid Sheet Profile definition");
            }
            validate_sheet_profile_width(profile);
            serialized["sheet_profile"] = {
                {"sketch_id",profile.sketch_id},
                {"start_point_id",profile.start_point_id},
                {"master_feature_id",profile.master_feature_id},
                {"width",serialize_feature_parameters(profile.width)},
                {"thickness",profile.thickness},
                {"thickness_override",profile.thickness_override},
                {"material_side",profile.material_side},
                {"sheet_attachment",profile.sheet_attachment}};
        } else if (container.feature_kind == FeatureKind::Flat) {
            const auto& p=container.flat;
            serialized["flat"]={{"sketch_id",p.sketch_id},{"sheet_attachment",p.sheet_attachment},{"thickness",p.thickness},{"thickness_override",p.thickness_override},
                {"direction",p.direction==ExtrusionDirection::Forward?"forward":p.direction==ExtrusionDirection::Reverse?"reverse":"symmetric"}};
        } else if (container.feature_kind == FeatureKind::Bend) {
            const auto& p=container.bend;
            serialized["bend"]={{"sketch_id",p.sketch_id},{"radius",p.radius},{"angle",p.angle_degrees},
                {"thickness",p.thickness},{"k_factor",p.k_factor},{"thickness_override",p.thickness_override},
                {"k_factor_override",p.k_factor_override},{"radius_follows_thickness",p.radius_follows_thickness},
                {"auxiliary_sketches",p.auxiliary_sketches},
                {"sheet_attachment",p.sheet_attachment}};
            if(p.corner[0]||p.corner[1]||p.corner_reversed[0]||p.corner_reversed[1]) {
                serialized["bend"]["corner_closure"]={{"ends",p.corner}};
                if(p.corner_reversed[0]||p.corner_reversed[1]) {
                    nlohmann::json directions=nlohmann::json::array({nullptr,nullptr});
                    for(std::size_t end=0;end<2;++end)if(p.corner_reversed[end])directions[end]=*p.corner_reversed[end];
                    serialized["bend"]["corner_closure"]["reversed"]=std::move(directions);
                }
            }
            if(p.conversion_base_extensions)
                serialized["bend"]["conversion_base_extensions"]=*p.conversion_base_extensions;
            if(p.tooling)serialized["bend"]["tooling"]=nlohmann::json::parse(serialize_bending_tool(*p.tooling));
        } else if (container.feature_kind == FeatureKind::LineBend) {
            const auto& p=container.line_bend;
            serialized["line_bend"]={{"sketch_id",p.sketch_id},
                {"segment_id",p.segment_id},{"radius",p.radius},
                {"angle",p.angle_degrees},{"thickness",p.thickness},
                {"k_factor",p.k_factor},
                {"thickness_override",p.thickness_override},
                {"k_factor_override",p.k_factor_override},
                {"fixed_side",p.fixed_side}};
            if(p.tooling)serialized["line_bend"]["tooling"]=nlohmann::json::parse(serialize_bending_tool(*p.tooling));
        } else if (container.feature_kind == FeatureKind::Holes) {
            serialized["sketch_id"] = container.holes.sketch_id;
            serialized["diameter"] = container.holes.diameter;
        } else if (container.feature_kind == FeatureKind::Hole) {
            const auto end_name = [](EndCondition condition) {
                return condition == EndCondition::Length ? "length"
                    : condition == EndCondition::UpTo ? "up_to" : "through_all";
            };
            serialized["hole_type"] = container.hole.type == HoleType::Plain
                ? "plain" : container.hole.type == HoleType::MetricThread
                ? "metric_thread" : container.hole.type == HoleType::PipeThread
                ? "pipe_thread" : "whitworth_thread";
            serialized["sketch_id"] = container.hole.sketch_id;
            serialized["circle_id"] = container.hole.circle_id;
            serialized["sketch_serialized"] = container.hole.sketch_serialized;
            serialized["chamfer_sketch_id"] = container.hole.chamfer_sketch_id;
            serialized["chamfer_sketch_serialized"] =
                container.hole.chamfer_sketch_serialized;
            serialized["chamfer_point_ids"] = container.hole.chamfer_point_ids;
            serialized["chamfer_axis_segment_id"] =
                container.hole.chamfer_axis_segment_id;
            serialized["tip_sketch_id"] = container.hole.tip_sketch_id;
            serialized["tip_sketch_serialized"] =
                container.hole.tip_sketch_serialized;
            serialized["tip_point_ids"] = container.hole.tip_point_ids;
            serialized["tip_axis_segment_id"] =
                container.hole.tip_axis_segment_id;
            nlohmann::json hole_targets = nlohmann::json::array();
            for (const auto& target : container.hole.bore_end_targets) {
                nlohmann::json triangles = nlohmann::json::array();
                for (const auto& point : target.fallback_triangles) {
                    triangles.push_back({point.x, point.y, point.z});
                }
                hole_targets.push_back({{"kind",
                        target.kind == EndTargetKind::Point ? "point"
                        : target.kind == EndTargetKind::Plane ? "plane" : "face"},
                    {"owner", target.reference.owner_id},
                    {"key", target.reference.semantic_key},
                    {"instance_path", target.reference.instance_path},
                    {"label", target.label},
                    {"origin", {target.fallback_origin.x,
                        target.fallback_origin.y, target.fallback_origin.z}},
                    {"normal", {target.fallback_normal.x,
                        target.fallback_normal.y, target.fallback_normal.z}},
                    {"triangles", std::move(triangles)}});
            }
            serialized["bore_end_targets"] = std::move(hole_targets);
            serialized["diameter"] = container.hole.diameter;
            serialized["bore_end_condition"] = end_name(container.hole.bore_end_condition);
            serialized["bore_length"] = container.hole.bore_length;
            serialized["entrance_chamfer"] = container.hole.entrance_chamfer;
            serialized["drill_point_enabled"] = container.hole.drill_point_enabled;
            serialized["drill_point_angle_degrees"] = container.hole.drill_point_angle_degrees;
            serialized["exit_chamfer_enabled"] = container.hole.exit_chamfer_enabled;
            serialized["exit_chamfer"] = container.hole.exit_chamfer;
            serialized["thread_enabled"] = container.hole.thread_enabled;
            serialized["modeled"] = container.hole.thread_modeled;
            serialized["thread_nominal_diameter"] = container.hole.thread_nominal_diameter;
            serialized["thread_pitch"] = container.hole.thread_pitch;
            serialized["thread_end_condition"] = end_name(container.hole.thread_end_condition);
            serialized["thread_length"] = container.hole.thread_length;
            serialized["left_hand_thread"] = container.hole.left_hand_thread;
        } else if (container.feature_kind == FeatureKind::Thread) {
            const auto end_name = [](EndCondition condition) {
                return condition == EndCondition::Length ? "length"
                    : condition == EndCondition::UpTo ? "up_to" : "through_all";
            };
            serialized["enabled"] = container.thread.enabled;
            serialized["modeled"] = container.thread.modeled;
            serialized["bore_length"] = container.thread.bore_length;
            serialized["chamfer_enabled"] = container.thread.chamfer_enabled;
            serialized["chamfer_depth"] = container.thread.chamfer_depth;
            serialized["chamfer_angle_degrees"] = container.thread.chamfer_angle_degrees;
            serialized["opening"]["sketch_id"] = container.hole.sketch_id;
            serialized["opening"]["circle_id"] = container.hole.circle_id;
            serialized["opening"]["sketch_serialized"] = container.hole.sketch_serialized;
            serialized["opening"]["chamfer_sketch_id"] = container.hole.chamfer_sketch_id;
            serialized["opening"]["chamfer_sketch_serialized"] = container.hole.chamfer_sketch_serialized;
            serialized["opening"]["chamfer_point_ids"] = container.hole.chamfer_point_ids;
            serialized["opening"]["chamfer_axis_segment_id"] = container.hole.chamfer_axis_segment_id;
            serialized["opening"]["tip_sketch_id"] = container.hole.tip_sketch_id;
            serialized["opening"]["tip_sketch_serialized"] = container.hole.tip_sketch_serialized;
            serialized["opening"]["tip_point_ids"] = container.hole.tip_point_ids;
            serialized["opening"]["tip_axis_segment_id"] = container.hole.tip_axis_segment_id;
            serialized["opening"]["drill_point_enabled"] = container.hole.drill_point_enabled;
            serialized["opening"]["drill_point_angle_degrees"] = container.hole.drill_point_angle_degrees;
            serialized["nominal_diameter"] = container.thread.nominal_diameter;
            serialized["pitch"] = container.thread.pitch;
            serialized["profile_diameter"] = container.thread.profile_diameter;
            serialized["custom_profile_diameter"] =
                container.thread.custom_profile_diameter;
            serialized["standard"] = container.thread.standard ==
                    ThreadStandard::Metric ? "metric"
                : container.thread.standard == ThreadStandard::Whitworth
                    ? "whitworth" : "pipe";
            serialized["side"] = container.thread.side == ThreadSide::Automatic
                ? "automatic" : container.thread.side == ThreadSide::Internal
                ? "internal" : "external";
            serialized["designation"] = container.thread.designation;
            serialized["direction"] = container.thread.direction ==
                    ExtrusionDirection::Reverse ? "reverse" : "forward";
            serialized["extent_mode"] = container.thread.extent_mode ==
                    ProfileExtentMode::TwoSides ? "two_sides"
                : container.thread.extent_mode == ProfileExtentMode::Symmetric
                    ? "symmetric" : "one_side";
            serialized["end_condition_forward"] =
                end_name(container.thread.end_condition_forward);
            serialized["length_end_condition"] =
                end_name(container.thread.length_end_condition);
            serialized["length_forward"] = container.thread.length_forward;
            serialized["length_reverse"] = container.thread.length_reverse;
            serialized["runout_pitch_factor"] =
                container.thread.runout_pitch_factor;
            serialized["left_hand"] = container.thread.left_hand;
            const auto serialize_targets = [](const auto& source_targets) {
              nlohmann::json targets = nlohmann::json::array();
              for (const auto& target : source_targets) {
                nlohmann::json triangles = nlohmann::json::array();
                for (const auto& point : target.fallback_triangles) {
                    triangles.push_back({point.x, point.y, point.z});
                }
                targets.push_back({{"kind",
                        target.kind == EndTargetKind::Point ? "point"
                        : target.kind == EndTargetKind::Plane ? "plane" : "face"},
                    {"owner", target.reference.owner_id},
                    {"key", target.reference.semantic_key},
                    {"instance_path", target.reference.instance_path},
                    {"label", target.label},
                    {"origin", {target.fallback_origin.x,
                        target.fallback_origin.y, target.fallback_origin.z}},
                    {"normal", {target.fallback_normal.x,
                        target.fallback_normal.y, target.fallback_normal.z}},
                    {"triangles", std::move(triangles)}});
              }
              return targets;
            };
            serialized["end_targets_forward"] = serialize_targets(
                container.thread.end_targets_forward);
            serialized["length_end_targets"] = serialize_targets(
                container.thread.length_end_targets);
        } else if (container.feature_kind == FeatureKind::ShaftThread) {
            const auto& p=container.shaft_thread;
            const auto face=[](const zima::kernel::FaceReference& value) {
                auto result=nlohmann::json{{"owner",value.owner_id},{"key",value.semantic_key},{"instance_path",value.instance_path}};
                result["surface"]=value.surface ? serialize_surface_geometry(*value.surface) : nlohmann::json(nullptr);
                return result;
            };
            serialized["cylinder"]=face(p.cylinder);serialized["start"]=face(p.start);
            serialized["chamfer"]=p.chamfer ? face(*p.chamfer) : nlohmann::json(nullptr);
            serialized["end"]=p.end ? face(*p.end) : nlohmann::json(nullptr);
            serialized["standard"]=static_cast<int>(p.standard);serialized["designation"]=p.designation;
            serialized["modeled"]=p.modeled;serialized["left_hand"]=p.left_hand;
            serialized["nominal_diameter"]=p.nominal_diameter;serialized["root_diameter"]=p.root_diameter;
            serialized["pitch"]=p.pitch;serialized["length"]=p.length;
            serialized["end_condition"]=static_cast<int>(p.end_condition);
            serialized["runout_enabled"]=p.runout_enabled;serialized["runout_pitch_factor"]=p.runout_pitch_factor;
        } else if (container.feature_kind == FeatureKind::DrillPoint) {
            serialized["bottom_faces"] = nlohmann::json::array();
            for (const auto& face : container.drill_point.bottom_faces) {
                serialized["bottom_faces"].push_back({
                    {"owner", face.owner_id}, {"key", face.semantic_key},
                    {"instance_path", face.instance_path}});
            }
            serialized["included_angle_degrees"] =
                container.drill_point.included_angle_degrees;
        } else if (container.feature_kind == FeatureKind::TwistedSheet) {
            const auto& p=container.twisted_sheet;
            require_positive(p.width,"Twisted sheet width");
            require_positive(p.length,"Twisted sheet length");
            require_positive(p.thickness,"Twisted sheet thickness");
            if(!std::isfinite(p.angle_degrees)||p.angle_degrees<=0||p.angle_degrees>36000)
                throw std::runtime_error("Invalid Twisted Sheet angle");
            static_cast<void>(twisted_sheet_developed_length(p));
            serialized["twisted_sheet"]={{"width",p.width},{"length",p.length},
                {"angle_degrees",p.angle_degrees},{"thickness",p.thickness},
                {"developed_length_correction",p.developed_length_correction},
                {"reverse",p.reverse},{"sheet_attachment",p.sheet_attachment},
                {"thickness_override",p.thickness_override},
                {"attachment_material_side",p.attachment_material_side}};
        } else if (container.feature_kind == FeatureKind::Loft) {
            validate_loft(container,!failed_containers.contains(container.id));const auto& p=container.loft;
            serialized["loft"]={{"profiles",p.profiles},{"guides",p.guides},{"correspondence_starts",p.correspondence_starts},
                {"correspondence_reversed",p.correspondence_reversed},
                {"result",p.result_type==ProfileResultType::Surface?"surface":p.result_type==ProfileResultType::Thin?"thin":"solid"},
                {"thickness",p.thickness},{"thickness_side",p.thin_mode==ThinMode::OneSide?"inside":p.thin_mode==ThinMode::OtherSide?"outside":"symmetric"}};
            auto rows=nlohmann::json::array();
            for(const auto& boundary:p.sketches) {
                const auto& owned=*boundary.sketch_feature;
                rows.push_back({{"sketch_serialized",boundary.sketch_serialized},{"sketch_feature",{
                    {"id",owned.id},{"parent_id",boundary.sketch_parent_id},{"feature_id",owned.feature_id},{"feature_parent_id",owned.feature_parent_id},
                    {"name",owned.name},{"placement",owned.placement},{"feature",serialize_feature_parameters(owned.feature)},
                    {"value_locks",owned.value_locks},{"origin_point_visible",owned.origin_point_visible},{"origin_text_visible",owned.origin_text_visible}}}});
            }
            serialized["loft"]["sketches"]=std::move(rows);
        } else if (container.feature_kind == FeatureKind::GeneralSurface) {
            validate_general_surface(container);auto rows=nlohmann::json::array();
            for(const auto& boundary:container.general_surface.boundaries) {
                if(boundary.curve) {
                    auto curve=*boundary.curve;curve.parent_construction_id.clear();
                    auto definition=nlohmann::json::parse(serialize_construction_objects({curve})).front();
                    definition["parent_construction_id"]=container.id;
                    rows.push_back({{"kind","curve3d"},{"guide",boundary.guide},{"curve",std::move(definition)}});
                }else {
                    const auto& owned=*boundary.sketch_feature;
                    rows.push_back({{"kind","sketch"},{"guide",boundary.guide},{"sketch_serialized",boundary.sketch_serialized},
                        {"sketch_feature",{{"id",owned.id},{"parent_id",boundary.sketch_parent_id},{"feature_id",owned.feature_id},{"feature_parent_id",owned.feature_parent_id},
                            {"name",owned.name},{"placement",owned.placement},{"feature",serialize_feature_parameters(owned.feature)},
                            {"value_locks",owned.value_locks},{"origin_point_visible",owned.origin_point_visible},{"origin_text_visible",owned.origin_text_visible}}}});
                }
            }
            serialized["general_surface"]=std::move(rows);
        } else if (container.feature_kind == FeatureKind::SurfaceTrim) {
            if(!removed_reference_states.contains(container.id)&&!failed_containers.contains(container.id))validate_surface_trim(container);
            const auto& p=container.surface_trim;auto tools=nlohmann::json::array();
            for(const auto& tool:p.tools)tools.push_back({{"owner_id",tool.reference.owner_id},{"semantic_key",tool.reference.semantic_key},{"instance_path",tool.reference.instance_path},{"face",tool.face}});
            serialized["surface_trim"]={{"target",{{"owner_id",p.target.owner_id},{"semantic_key",p.target.semantic_key},{"instance_path",p.target.instance_path}}},
                {"tools",std::move(tools)},{"seed",{p.seed.x,p.seed.y,p.seed.z}},{"seed_valid",p.seed_valid},{"retained_region_key",p.retained_region_key}};
        } else if (container.feature_kind == FeatureKind::SurfaceIntersection) {
            auto data=nlohmann::json::array();
            for(const auto& face:container.surface_intersection.faces) {
                if(!removed_reference_states.contains(container.id)&&!failed_containers.contains(container.id)&&(!face.valid()||!face.instance_path.empty()))throw std::runtime_error("Intersection face reference is invalid.");
                data.push_back({{"owner_id",face.owner_id},{"semantic_key",face.semantic_key},{"instance_path",face.instance_path}});
            }
            if(!removed_reference_states.contains(container.id)&&!failed_containers.contains(container.id)&&container.surface_intersection.faces[0]==container.surface_intersection.faces[1])throw std::runtime_error("Intersection requires two different original faces and a positive tolerance.");
            serialized["surface_intersection"]=std::move(data);
        } else if (container.feature_kind == FeatureKind::SheetForm) {
            const auto& p=container.sheet_form;if(!failed_containers.contains(container.id))validate_sheet_form_parameters(p);
            const auto face=[](const kernel::FaceReference& r) {return nlohmann::json{
                {"owner_id",r.owner_id},{"semantic_key",r.semantic_key},{"instance_path",r.instance_path},
                {"sheet_owner",r.sheet_owner},{"sheet_thickness",r.sheet_thickness},{"sheet_role",static_cast<unsigned>(r.sheet_role)},
                {"surface_result",r.surface_result}};};
            serialized["sheet_form"]={{"definition",*p.definition},{"bodies",p.bodies},
                {"cut_sketch",p.cut_sketch},{"flat_sketch",p.flat_sketch},{"symbol_sketch",p.symbol_sketch},
                {"source_name",p.source_name},{"surface",face(p.surface)},{"support",face(p.support)},{"thickness",p.thickness}};
        } else if (container.feature_kind == FeatureKind::SurfaceThicken) {
            const auto& value=container.surface_thicken;const auto& face=value.face;
            if(!removed_reference_states.contains(container.id)&&!failed_containers.contains(container.id))validate_surface_thicken_parameters(value);
            serialized["surface_thicken"]={{"face",{{"owner_id",face.owner_id},{"semantic_key",face.semantic_key},{"instance_path",face.instance_path}}},
                {"thickness",value.thickness},{"side",static_cast<unsigned>(value.side)}};
        } else if (container.feature_kind == FeatureKind::SurfaceSewing) {
            auto data=nlohmann::json::array();
            for(const auto& face:container.surface_sewing.faces)data.push_back({{"owner_id",face.owner_id},{"semantic_key",face.semantic_key},{"instance_path",face.instance_path}});
            serialized["surface_sewing"]=std::move(data);
        } else if (container.feature_kind == FeatureKind::BoundarySurface) {
            auto data=nlohmann::json::array();
            for(const auto& boundary:container.boundary_surface.boundaries) {
                nlohmann::json support=nullptr;
                if(boundary.support)support={{"owner_id",boundary.support->owner_id},{"semantic_key",boundary.support->semantic_key},{"instance_path",boundary.support->instance_path}};
                data.push_back({{"owner_id",boundary.owner_id},{"curve_id",boundary.curve_id},
                    {"kind",boundary.kind==BoundaryCurveSource::Kind::Edge?"edge":"curve"},
                    {"continuity",static_cast<unsigned>(boundary.continuity)},{"support",std::move(support)},{"support_reversed",boundary.support_reversed}});
            }
            serialized["boundary_surface"]=std::move(data);
        } else if (container.feature_kind == FeatureKind::SheetTransition) {
            const auto& p=container.sheet_transition;serialized["sheet_transition"]={{"sketches",p.sketches},{"end_origin_id",p.end_origin_id},{"end_position",{p.end_position.x,p.end_position.y,p.end_position.z}},{"end_rotation",{p.end_rotation.x,p.end_rotation.y,p.end_rotation.z}},{"facets",p.facets},{"thickness",p.thickness},{"thickness_override",p.thickness_override},{"inside_radius",p.inside_radius},{"k_factor",p.k_factor},{"bend_marking",{{"end_notches",p.end_notches},{"end_notch_depth",p.end_notch_depth},{"short_axes",p.short_bend_axes},{"axis_end_length",p.bend_axis_end_length},{"rectangle_reliefs",p.rectangle_reliefs},{"relief_depth",p.rectangle_relief_depth},{"relieved_bends",p.relieved_bends}}}};
        } else if (container.feature_kind == FeatureKind::Extrusion || container.feature_kind == FeatureKind::Revolution) {
            save_profile_parameters(container, serialized);
        } else if (container.feature_kind == FeatureKind::Feature) {
            serialized["feature"]=serialize_feature_parameters(container.feature);
        } else if (container.feature_kind == FeatureKind::Sweep2D) {
            const auto& p=container.sweep2d;
            nlohmann::json profiles=nlohmann::json::array(),plane=nullptr;
            for(const auto& profile:p.profiles)profiles.push_back({{"id",profile.id},{"point_id",profile.point_id},
                {"sketch_id",profile.sketch_id},{"sketch_serialized",profile.sketch_serialized},{"incoming",profile.incoming},
                {"correspondence_start_point_id",profile.correspondence_start_point_id},
                {"correspondence_reversed",profile.correspondence_reversed}});
            if(p.path_plane){const auto& ref=*p.path_plane;plane={{"instance_path",ref.instance_path},{"owner_id",ref.owner_id},
                {"semantic_key",ref.semantic_key},{"offset",ref.offset}};}
            serialized["sweep2d"]={{"path_sketch_serialized",p.path_sketch},{"path_reversed",p.path_reversed},{"path_plane",plane},{"profiles",profiles},{"thickness",p.thickness},
                {"result_type",p.result_type==ProfileResultType::Thin?"thin":p.result_type==ProfileResultType::Surface?"surface":"solid"},
                {"thin_mode",p.thin_mode==ThinMode::OneSide?"one_side":p.thin_mode==ThinMode::OtherSide?"other_side":"symmetric"}};
        } else if (container.feature_kind == FeatureKind::HelicalSweep) {
            const auto& h=container.helical;
            serialized["helical"]={{"sketches",h.sketches},{"circle_id",h.circle_id},
                {"start_point_id",h.start_point_id},{"guide_start_point_id",h.guide_start_point_id},
                {"pitch",h.pitch},{"left_handed",h.left_handed},
                {"result_type",h.result_type==ProfileResultType::Thin?"thin":h.result_type==ProfileResultType::Surface?"surface":"solid"},
                {"thickness",h.thickness},{"thin_mode",h.thin_mode==ThinMode::OneSide?"one_side":h.thin_mode==ThinMode::OtherSide?"other_side":"symmetric"}};
            if (h.curve_only) serialized["helical"]["curve_only"]=true;
            if(h.spiral) {
                auto& definition=serialized["helical"];
                definition.erase("guide_start_point_id");
                definition["trajectory_version"]=2;
                definition["flat_spiral"]={{"turns",h.spiral->turns},{"inner_leg",h.spiral->inner_leg},
                    {"outer_leg",h.spiral->outer_leg},{"bend_radius",h.spiral->bend_radius},{"inactive_guide_id",h.guide_start_point_id}};
            }
        } else if (container.feature_kind == FeatureKind::Sweep3D) {
            const auto& path = container.sweep3d.path;
            std::unordered_set<std::string> embedded_construction_ids;
            if (!embedded_construction_ids.insert(path.id).second) {
                throw std::runtime_error("Duplicate Sweep/Loft path ID");
            }
            nlohmann::json curve_points = nlohmann::json::array();
            for (const auto& point : path.curve_points) {
                curve_points.push_back(serialize_curve_point(
                    point, path.id, embedded_construction_ids));
            }
            require_positive(container.sweep3d.thickness, "Sweep/Loft thickness");
            serialized["result_type"] = container.sweep3d.result_type == ProfileResultType::Thin ? "thin" : container.sweep3d.result_type == ProfileResultType::Surface ? "surface" : "solid";
            serialized["thickness"] = container.sweep3d.thickness;
            serialized["thin_mode"] = container.sweep3d.thin_mode == ThinMode::OneSide ? "one_side"
                : container.sweep3d.thin_mode == ThinMode::OtherSide ? "other_side" : "symmetric";
            serialized["path"] = {
                {"id", path.id}, {"entity_id", path.entity_id},
                {"entity_parent_id", path.entity_parent_id},
                {"name", path.name},
                {"x", path.origin.x}, {"y", path.origin.y},
                {"z", path.origin.z},
                {"rotation_x", path.rotation.x},
                {"rotation_y", path.rotation.y},
                {"rotation_z", path.rotation.z},
                {"curve_rounding_enabled", path.curve_rounding_enabled},
                {"curve_type", curve3d_type_key(path.curve_type)},
                {"curve_points", std::move(curve_points)}};
            if(path.curve_type==Curve3DType::Arc)serialized["path"]["curve_start_normal"]=
                {path.curve_start_normal.x,path.curve_start_normal.y,path.curve_start_normal.z};
            serialized["profiles"] = nlohmann::json::array();
            for (const auto& profile : container.sweep3d.profiles) {
                serialized["profiles"].push_back({
                    {"id", profile.id},
                    {"point_id", profile.point_id},
                    {"incoming", profile.incoming},
                    {"correspondence_start_point_id", profile.correspondence_start_point_id},
                    {"correspondence_reversed", profile.correspondence_reversed},
                    {"sketch_id", profile.sketch_id},
                    {"sketch_serialized", profile.sketch_serialized}});
            }
        } else if (container.feature_kind == FeatureKind::ImportedStep) {
            serialized["allow_invalid_geometry"] = container.imported_step.allow_invalid_geometry;
            serialized["import_mesh_deflection"] = container.imported_step.mesh_deflection
                ? nlohmann::json(*container.imported_step.mesh_deflection) : nlohmann::json(nullptr);
            serialized["source_path"] = container.imported_step.source_path;
            serialized["component_path"] = container.imported_step.component_path;
            if (!container.imported_step.frozen_brep ||
                container.imported_step.frozen_brep->empty()) {
                throw std::runtime_error("Imported STEP has no frozen body");
            }
            serialized["frozen_brep"] = *container.imported_step.frozen_brep;
            serialized["topology"] = nlohmann::json::array();
            for (const auto& identity : container.imported_step.topology) {
                if (identity.semantic_key.empty() || identity.shape_locator.empty()) {
                    throw std::runtime_error("Imported STEP has invalid topology identity");
                }
                serialized["topology"].push_back({
                    {"kind", step_topology_kind_name(identity.kind)},
                    {"semantic_key", identity.semantic_key},
                    {"shape_locator", identity.shape_locator}});
            }
        } else if (container.feature_kind == FeatureKind::Shell) {
            serialized["thickness"] = container.shell.thickness;
            if(!container.shell.source_body.empty())serialized["source_body"] = container.shell.source_body;
            const auto face_key=container.shell.thickness==0.?"retained_faces":"removed_faces";
            serialized[face_key] = nlohmann::json::array();
            for (const auto& face : container.shell.selected_faces) {
                serialized[face_key].push_back({
                    {"owner", face.owner_id}, {"key", face.semantic_key}});
            }
        } else {
            serialized["routes"] = nlohmann::json::array();
            for (const auto& route : container.edge_treatment.routes) {
                nlohmann::json serialized_route = nlohmann::json::array();
                for (const auto& edge : route) {
                    serialized_route.push_back({
                        {"owner", edge.owner_id}, {"key", edge.semantic_key}});
                }
                serialized["routes"].push_back(std::move(serialized_route));
            }
            serialized["mode"] = container.feature_kind == FeatureKind::Fillet
                ? fillet_mode_name(container.edge_treatment.fillet_mode)
                : chamfer_mode_name(container.edge_treatment.chamfer_mode);
            serialized["primary_size"] = container.edge_treatment.primary_size;
            serialized["secondary_size"] = container.edge_treatment.secondary_size;
            serialized["angle_degrees"] = container.edge_treatment.angle_degrees;
            serialized["flip"] = container.edge_treatment.flip;
            serialized["reverse"] = container.edge_treatment.reverse;
            serialized["calculation_method"] =
                edge_treatment_calculation_method_name(
                    container.edge_treatment.calculation_method);
            serialized["route_start_vertices"] = nlohmann::json::array();
            for (const auto& vertex :
                 container.edge_treatment.route_start_vertices) {
                serialized["route_start_vertices"].push_back({
                    {"owner", vertex.owner_id},
                    {"key", vertex.semantic_key}});
            }
            serialized["route_end_faces"] = nlohmann::json::array();
            for (std::size_t route_index = 0;
                 route_index < container.edge_treatment.routes.size();
                 ++route_index) {
                const auto ends = route_index <
                        container.edge_treatment.route_end_faces.size()
                    ? container.edge_treatment.route_end_faces[route_index]
                    : EdgeTreatmentParameters::RouteEndFaces{};
                const auto save_face=[](const zima::kernel::FaceReference& face) {
                    return face.valid()
                        ? nlohmann::json{{"owner",face.owner_id},
                            {"key",face.semantic_key}}
                        : nlohmann::json(nullptr);
                };
                const auto save_vertex=[](
                        const zima::kernel::VertexReference& vertex) {
                    return vertex.valid()
                        ? nlohmann::json{{"owner",vertex.owner_id},
                            {"key",vertex.semantic_key}}
                        : nlohmann::json(nullptr);
                };
                serialized["route_end_faces"].push_back({
                    {"first_vertex",save_vertex(ends.first_vertex)},
                    {"last_vertex",save_vertex(ends.last_vertex)},
                    {"first_mode",edge_treatment_route_end_mode_name(
                        ends.first_mode)},
                    {"last_mode",edge_treatment_route_end_mode_name(
                        ends.last_mode)},
                    {"first",save_face(ends.first)},
                    {"last",save_face(ends.last)}});
            }
        }
        serialized_history.push_back(std::move(serialized));
    }
    nlohmann::json calculated_scope=nullptr;
    if (!calculated_boundaries.empty() &&
        calculated_boundaries.size() > expected_operations.size()) {
        throw std::runtime_error(
            "Calculated history boundaries do not match document history");
    }
    if(!calculated_boundaries.empty()&&calculated_boundaries.size()<expected_operations.size()) {
        const auto count=calculated_boundaries.size();
        calculated_scope={{"kind","prefix"},{"operation_count",count},
            {"last_owner",expected_operations[count-1].owner_id}};
        expected_operations.resize(count);
    }
    const auto saved_fingerprints=calculated_boundaries.empty()?std::vector<std::string>{}:
        zima::kernel::history_fingerprints(solid_state_calculation_operations(
            *this,&calculated_boundaries,expected_operations));
    for (std::size_t index = 0; index < calculated_boundaries.size(); ++index) {
        if (calculated_boundaries[index].source_fingerprint !=
            saved_fingerprints.at(index+1)) {
            throw std::runtime_error(
                "Calculated history boundary does not match its parameters");
        }
    }
    nlohmann::json serialized_boundaries;
    const bool final_cache=compact_cache&&!calculated_boundaries.empty()&&
        supports_final_body_cache(expected_operations,calculated_boundaries.back());
    if(final_cache) {
        serialized_boundaries={{"format",final_body_cache_format},
            {"operation_count",calculated_boundaries.size()},
            {"final",serialize_body_result(calculated_boundaries.back(),true,true,nullptr,true,cache_sources)}};
    } else serialized_boundaries=nlohmann::json::array();
    const zima::kernel::ViewerReferenceGeometry empty_references;
    const zima::kernel::ViewerReferenceGeometry* previous_references =
        &empty_references;
    bool previous_has_exact_reference_output = false;
    for (std::size_t boundary_index = 0; !final_cache&&
         boundary_index < calculated_boundaries.size(); ++boundary_index) {
        const auto& boundary = calculated_boundaries[boundary_index];
        const bool reuses_previous_body = boundary_index > 0 &&
            boundary.calculation_errors == calculated_boundaries[boundary_index - 1].calculation_errors &&
            expected_operations[boundary_index].suppressed &&
            expected_operations[boundary_index].body.id == expected_operations[boundary_index - 1].body.id &&
            boundary.body_boundaries.empty() &&
            boundary.kernel_shape == calculated_boundaries[boundary_index - 1].kernel_shape &&
            boundary.kernel_placements.empty() && calculated_boundaries[boundary_index - 1].kernel_placements.empty() &&
            boundary.kernel_compound_bodies.empty() && calculated_boundaries[boundary_index - 1].kernel_compound_bodies.empty();
        // Exact history-output packets may replace a selected reference with
        // its value at that boundary. They are intentionally not an append-only
        // display history. Store the already-supported full packet on both
        // sides of that boundary so native save cannot splice unlike prefixes.
        const bool has_exact_reference_output =
            !boundary.history_reference_coverage.empty();
        // Scoped document boundaries are compacted independently. A loaded
        // exact packet retains its geometry but intentionally loses the live
        // coverage proof. It must not become an append prefix on the next Save.
        const bool previous_scoped_packet = boundary_index > 0 &&
            !expected_operations[boundary_index - 1].body.id.empty() &&
            (!previous_references->vertices.empty() ||
             !previous_references->triangles.empty() ||
             !previous_references->triangle_references.empty() ||
             !previous_references->edges.empty() ||
             !previous_references->points.empty() ||
             !previous_references->axes.empty());
        const bool full_references = !reuses_previous_body &&
            (has_exact_reference_output || previous_has_exact_reference_output ||
             previous_scoped_packet);
        const auto delta = reuses_previous_body || full_references
            ? zima::kernel::ViewerReferenceGeometry{}
            : reference_geometry_delta(boundary.mesh.original_references,
                *previous_references);
        auto serialized = reuses_previous_body
            ? nlohmann::json{{"body_source", "previous_boundary"},
                  {"source_fingerprint", boundary.source_fingerprint}}
            : serialize_body_result(boundary,true,true,
                  full_references?nullptr:&delta,true,cache_sources);
        if (reuses_previous_body) {
            serialized_boundaries.push_back(std::move(serialized));
            previous_references = &boundary.mesh.original_references;
            previous_has_exact_reference_output =
                previous_has_exact_reference_output || has_exact_reference_output;
            continue;
        }
        if (boundary_index < expected_operations.size()) {
            const auto* step = std::get_if<zima::kernel::StepRequest>(
                &expected_operations[boundary_index].primitive);
            if (step != nullptr && step->frozen_brep &&
                boundary.kernel_placements.empty() && boundary.kernel_compound_bodies.empty() &&
                boundary.kernel_shape == *step->frozen_brep) {
                serialized["kernel_shape"] = "";
                serialized["kernel_shape_source"] = "step_parameter";
            }
        }
        if(!full_references)
            serialized["original_references_mode"] = "append";
        serialized_boundaries.push_back(std::move(serialized));
        previous_references = &boundary.mesh.original_references;
        previous_has_exact_reference_output = has_exact_reference_output;
    }
    nlohmann::json serialized_sketches = nlohmann::json::array();
    std::unordered_set<std::string> sketch_ids;
    for (const auto& sketch : sketches) {
        if (sketch.id.empty() || !sketch_ids.insert(sketch.id).second) {
            throw std::runtime_error("Sketch IDs must be non-empty and unique in a Part");
        }
        serialized_sketches.push_back(sketch.serialized_json());
    }
    auto serialized_constructions = nlohmann::json::parse(
        serialize_construction_objects(constructions));
    auto identifiers = dimension_identifiers;
    identifiers.synchronize(dimension_parameters());
    nlohmann::json serialized_relations = relations;
    std::vector<PartHistoryEntry> effective_order = history_order;
    if (effective_order.empty()) {
        for (const auto& value : history) effective_order.push_back(
            {PartHistoryKind::Feature, value.id});
        for (const auto& value : sketches) {
            if (value.owner_container_id.empty()) effective_order.push_back(
                {PartHistoryKind::Sketch, value.id});
        }
        for (const auto& value : constructions) effective_order.push_back(
            {PartHistoryKind::Construction, value.id});
    }
    nlohmann::json serialized_order = nlohmann::json::array();
    std::unordered_set<std::string> ordered_ids;
    for (const auto& entry : effective_order) {
        if (entry.id.empty() || !ordered_ids.insert(entry.id).second) {
            throw std::runtime_error("Part history order contains an invalid entry");
        }
        serialized_order.push_back({
            {"kind", entry.kind == PartHistoryKind::Feature ? "feature"
                : entry.kind == PartHistoryKind::Sketch ? "sketch"
                : "construction"}, {"id", entry.id}});
    }
    const auto standalone_sketch_count = static_cast<std::size_t>(std::count_if(
        sketches.begin(), sketches.end(),
        [](const auto& sketch) { return sketch.owner_container_id.empty(); }));
    if (ordered_ids.size() != history.size() + standalone_sketch_count +
            constructions.size()) {
        throw std::runtime_error("Part history order does not cover every container");
    }
    static_cast<void>(zima::document::parse_named_views(named_views));
    nlohmann::json root = {
        {"format", "zima-cad-cpp"},
        {"format_version", 90},
        {"sketch_truss",truss_studies_json(sketch_trusses,false)},
        {"calculated_scope",std::move(calculated_scope)},
        {"reference_errors", reference_errors},
        {"removed_reference_states",removed_reference_states},
        {"document_id", document_id},
        {"type", "part"},
        {"name", name},
        {"user_parameters", user_parameters},
        {"user_parameter_order", user_parameter_order},
        {"user_parameter_labels", user_parameter_labels},
        {"user_parameter_values", user_parameter_values},
        {"relations", std::move(serialized_relations)},
        {"dimension_identifiers", nlohmann::json::parse(identifiers.serialized())},
        {"dimension_layouts",zima::document::dimension_layouts_json(dimension_layouts)},
        {"body_history", nlohmann::json::parse(body_history.serialized())},
        {"document_units", document_units},
        {"document_precision", document_precision},
        {"physical_parameters", physical_parameters},
        {"physical_parameter_units", physical_parameter_units},
        {"material_parameter_descriptions", material_parameter_descriptions},
        {"family", family_document_json(family)},
        {"family_table", family_table},
        {"named_views", named_views},
        {"sketch_views", serialize_sketch_views(sketch_views)},
        {"sections", nlohmann::json::parse(serialize_sections(sections))},
        {"measurements", nlohmann::json::parse(serialize_measurements(measurements))},
        {"symbol_annotations",symbols::placements_json(symbol_annotations)},
        {"symbol_editor_definition",symbol_editor_definition?nlohmann::json(*symbol_editor_definition):nlohmann::json(nullptr)},
        {"form_outward",form_outward},
        {"form_corner_finish",form_corner_finish},
        {"body_properties", nlohmann::json::parse(serialize_body_properties(body_properties))},
        {"flexibility",flexibility_definitions_json(flexibility)},
        {"body_color", body_color},
        {"appearance", serialize_appearance(appearance)},
        {"face_colors", face_colors},
        {"surface_wire_visibility", surface_wire_visibility},
        {"history_cursor", std::min(history_cursor, effective_order.size())},
    };
    if(bending_tool_default)root["bending_tool_default"]=nlohmann::json::parse(serialize_bending_tool(*bending_tool_default));
    root["history"]=std::move(serialized_history);
    root["sketches"]=std::move(serialized_sketches);
    root["constructions"]=std::move(serialized_constructions);
    root["history_order"]=std::move(serialized_order);
    root["calculated_boundaries"]=std::move(serialized_boundaries);
    // Include default parameter mirrors in the exact definition before
    // hashing it. The INI reader exposes these persisted values unchanged.
    for(const auto& [name,value]:root.at("user_parameters").items())
        if(!root["user_parameter_values"].contains(name)||!root["user_parameter_values"].at(name).contains(""))
            root["user_parameter_values"][name][""]=value;
    apply_document_copy_identity(root, copy);
    root["calculation_definition_fingerprint"] = calculation_definition_fingerprint(root);
    return root;
}
void PartDocument::save(const std::filesystem::path& path,
    const std::vector<zima::kernel::BodyResult>& calculated, const DocumentCopyIdentity& copy) const {
    static_cast<void>(save_with_native_cache(path,calculated,{},copy));
}

NativeCalculatedCachePtr PartDocument::save_with_native_cache(
    const std::filesystem::path& path,
    const std::vector<zima::kernel::BodyResult>& calculated,
    NativeCalculatedCachePtr reuse,const DocumentCopyIdentity& copy,
    const NativeCalculatedCacheReuse reuse_policy) const {
    if(!family.parent_id.empty()&&copy.document_id.empty())throw std::invalid_argument("Save the owning family document instead of an instance.");
    NativeIoProfile profile("Part save");
    CacheStorageSources cache_sources;
    if(reuse&&(reuse->operation_count!=calculated.size()||calculated.empty()||
            reuse->final_source_fingerprint!=calculated.back().source_fingerprint))
        reuse.reset();
    // A partial packet carries a scope descriptor as well as native bytes.
    // Serialize that bounded packet through the validating ordinary path.
    if(reuse&&calculated.size()!=kernel_operations(false,true).size())reuse.reset();
    auto root=reuse
        ?serialized({},copy,true)
        :serialized(calculated,copy,true,&cache_sources);
    profile.phase("document serialization");
    if(reuse&&reuse->definition_fingerprint!=
            root.at("calculation_definition_fingerprint").get<std::string>()) {
        if(reuse_policy==NativeCalculatedCacheReuse::UnchangedCalculatedPacket) {
            // DocumentSession grants this policy only while it still owns the
            // exact immutable calculated packet. Retag the same derived bytes
            // for metadata such as visibility, appearance or history focus.
            reuse=std::make_shared<const NativeCalculatedCache>(
                NativeCalculatedCache{reuse->encoding,
                    root.at("calculation_definition_fingerprint").get<std::string>(),
                    reuse->data,reuse->operation_count,
                    reuse->final_source_fingerprint});
        } else reuse.reset();
    }
    if(!reuse&&root.at("calculated_boundaries").empty()&&!calculated.empty()) {
        // A definition mismatch invalidates reuse; serialize and validate the
        // current immutable packet through the ordinary exact path.
        root=serialized(calculated,copy,true,&cache_sources);
        profile.phase("cache fallback serialization");
    }
    auto written=write_part_ini(std::move(root),path,std::move(reuse),
        calculated.size(),calculated.empty()?std::string{}:
            calculated.back().source_fingerprint,&cache_sources);
    profile.phase("write and commit");
    return written;
}

}  // namespace zima::document
