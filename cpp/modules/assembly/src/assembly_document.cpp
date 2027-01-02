#include <zima/assembly/frame_copy_sources.hpp>
#include <zima/assembly/edge_axis.hpp>
#include <zima/kernel/plane_contact.hpp>
#include <zima/assembly/point_support.hpp>
#include <zima/document/viewer_mesh_bounds.hpp>
#include <zima/document/cfd_study_storage.hpp>
#include "scene_validation.hpp"
#include <numbers>
#include <zima/assembly/four_bar_closure.hpp>
#include <zima/assembly/component_positions.hpp>
#include "mechanism_serialization.hpp"
#include <zima/document/named_views.hpp>
#include <zima/document/legacy_library_path.hpp>
#include <zima/kernel/exact_surface.hpp>
#include <zima/document/pattern_dimensions.hpp>
#include <zima/document/relation_program.hpp>
#include <zima/document/native_read_capture.hpp>
#include <zima/document/profile_serialization.hpp>
#include <zima/document/component_source.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/document/file_path.hpp>
#include <zima/document/cache_storage.hpp>
#include <zima/document/object_annotation_frames.hpp>
#include <zima/document/dimension_layout_json.hpp>
#include <zima/document/appearance.hpp>
#include <zima/document/derived_copy_json.hpp>
#include <set>
#include <zima/document/placement_json.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <zima/document/document_copy_json.hpp>
#include <zima/assembly/assembly_document.hpp>
#include <zima/assembly/gear_alignment.hpp>
#include <zima/assembly/assembly_format_conversion.hpp>
#include <zima/document/feature_group_json.hpp>
#include <zima/assembly/component_placement_context.hpp>
#include <zima/assembly/scene_reference_geometry.hpp>
#include <zima/assembly/reference_instance_index.hpp>
#include <zima/assembly/scene_composition.hpp>
#include <zima/assembly/physical_properties.hpp>
#include "weld_storage.hpp"
#include "frame_storage.hpp"
#include "component_set_storage.hpp"
#include "weld_dependencies.hpp"
#include <zima/document/versioned_file.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/kernel/assembly_packet_jobs.hpp>
#include <zima/kernel/stable_id.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <iomanip>
#include <iterator>
#include <fstream>
#include <future>
#include <random>
#include <optional>
#include <numbers>
#include <sstream>
#include <string_view>
#include <tuple>
#include <thread>
#include <stdexcept>
#include <unordered_set>
#include <unordered_map>
#include <utility>
#include <mutex>

namespace zima::assembly {
std::vector<WeldSpot> spot_discs(const WeldDefinition& d,const WeldRoute& r) {
    if(!d.is_spot()||!d.count||d.count>1000||!(d.size>0)||!std::isfinite(d.size)||
       !std::isfinite(d.spot_x)||!std::isfinite(d.spot_y)||!std::isfinite(d.spot_angle)||
       !std::isfinite(d.pitch)||(d.count>1&&d.pitch<=d.size))
        throw std::invalid_argument("Check spot diameter, count and pitch. The pitch must exceed the diameter.");
    const double a=std::remainder(d.spot_angle,360.)*std::numbers::pi/180.;
    const auto c=std::cos(a),s=std::sin(a);
    std::vector<WeldSpot> discs;
    discs.reserve(d.count);
    for(unsigned i=0;i<d.count;++i) {
        const double station=(double(i)-.5*(d.count-1))*d.pitch;
        const double u=d.spot_x+station*c,v=d.spot_y+station*s;
        const kernel::Vec3 p{r.start.x+u*r.tangent.x+v*r.first.x,
                             r.start.y+u*r.tangent.y+v*r.first.y,
                             r.start.z+u*r.tangent.z+v*r.first.z};
        if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z))
            throw std::invalid_argument("Invalid weld definition.");
        discs.push_back({p,r.second,.5*d.size});
    }
    return discs;
}
std::vector<kernel::ViewerEdge> spot_wires(const std::vector<WeldSpot>& discs,const std::string& id) {
    std::vector<kernel::ViewerEdge> edges;
    edges.reserve(discs.size());
    for(const auto& disc:discs) {
        const auto n=disc.normal;
        const double h=std::hypot(n.x,n.y);
        const auto x=h>1e-12?kernel::Vec3{-n.y/h,n.x/h,0}:kernel::Vec3{1,0,0};
        const kernel::Vec3 y{n.y*x.z-n.z*x.y,n.z*x.x-n.x*x.z,n.x*x.y-n.y*x.x};
        auto& edge=edges.emplace_back();edge.display_owner_id=id;
        edge.points.reserve(65);
        for(unsigned j=0;j<64;++j) {
            const double a=std::numbers::pi*j/32.,u=disc.radius*std::cos(a),v=disc.radius*std::sin(a);
            const auto p=disc.centre;
            edge.points.push_back({p.x+u*x.x+v*y.x,p.y+u*x.y+v*y.y,p.z+u*x.z+v*y.z});
        }
        edge.points.push_back(edge.points.front());
    }
    return edges;
}
std::vector<kernel::ViewerEdge> spot_wires(const Weld& weld) {
    if(!weld.spots)return {};
    if(!weld.trimmed_spots)return spot_wires(*weld.spots,weld.id);
    std::vector<kernel::ViewerEdge> edges;
    if(weld.route)for(const auto& points:weld.route->outline) {
        auto& edge=edges.emplace_back();edge.display_owner_id=weld.id;edge.points=points;
    }
    return edges;
}
struct AssemblyDocument::SceneCache {
    struct Occurrence {
        std::string source_document_id;
        ComponentSourceKind kind{};
        ComponentPlacement placement;
        kernel::BodySnapshot source;
        std::map<kernel::ObjectEnvelopeKey,kernel::ModelEnvelope> frames;
        std::shared_ptr<const decltype(frames)> completed_frames;
        std::vector<std::shared_ptr<const kernel::ViewerMesh>> inputs,packets;
        std::shared_ptr<const kernel::ViewerMesh> origin;
    };
    // One immutable checkpoint of a successful component solve. A document
    // copy can share the checkpoint, never the decision to use it.
    struct MateInput {
        std::string id,source_id;
        ComponentSourceKind kind;
        kernel::BodySnapshot source;
        std::vector<OccurrenceSnapshot> hierarchy;
        std::vector<ComponentPlacementReference> rows;
        ComponentPlacement placement;
        bool grounded,valid;
        explicit MateInput(const PartOccurrence& c)
            :id(c.occurrence_id),source_id(c.source_document_id),kind(c.source_kind),
             source(c.calculated_source),hierarchy(c.nested_snapshot),rows(c.placement_references),
             placement(c.placement),grounded(c.grounded),valid(c.placement_valid) {}
        bool matches(const PartOccurrence& c,const ComponentPlacement& result) const {
            return id==c.occurrence_id && source_id==c.source_document_id && kind==c.source_kind &&
                source.shares_with(c.calculated_source) && hierarchy==c.nested_snapshot &&
                rows==c.placement_references && (placement==c.placement || result==c.placement) &&
                grounded==c.grounded &&
                valid && c.placement_valid;
        }
    };
    struct MateSolution {
        std::string document_id;
        std::vector<MateInput> inputs;
        // Nested source documents can present their original seed again.
        // Match it exactly and restore the solved pose before any follower.
        std::vector<ComponentPlacement> results;
    };
    std::shared_ptr<const MateSolution> mates;
    std::mutex mutex;
    std::map<std::string,std::shared_ptr<const Occurrence>> occurrences;
};
std::shared_ptr<AssemblyDocument::SceneCache> AssemblyDocument::make_scene_cache() {
    return std::make_shared<SceneCache>();
}
namespace {
void map_component_paths(nlohmann::json& packet, const std::filesystem::path& source_file,
                         const std::filesystem::path& destination_file = {}) {
    const auto source_directory = std::filesystem::absolute(source_file).parent_path();
    for (auto& component : packet.at("components")) {
        auto path = std::filesystem::u8path(component.at("source_path").get<std::string>());
        if (path.empty()) continue;
        if (path.is_relative()) path = source_directory / path;
        path = path.lexically_normal();
        if (destination_file.empty()) document::resolve_legacy_library_path(path,source_file);
        else {
            const auto relative = path.lexically_relative(std::filesystem::absolute(destination_file).parent_path());
            // Different Windows drives cannot be expressed as a relative path.
            if (!relative.empty()) path = relative;
        }
        component["source_path"] = document::path_to_utf8(path);
    }
    for (auto& member : packet.at("family").at("evaluated"))
        map_component_paths(member, source_file, destination_file);
}

using IniSections = std::map<std::string, std::map<std::string, std::string>>;

void validate_preview_wire(const kernel::ViewerReferenceGeometry& wire,
                           const std::string& owner) {
    if (!wire.vertices.empty() || !wire.triangles.empty() ||
        !wire.triangle_references.empty() || !wire.points.empty() || !wire.axes.empty() ||
        std::ranges::any_of(wire.edges, [&](const auto& edge) {
            return edge.reference.owner_id != owner || !edge.reference.valid() ||
                !edge.reference.instance_path.empty() || edge.parameter_seam ||
                edge.construction || edge.overlay || edge.infinite || edge.points.size() < 2 ||
                std::ranges::any_of(edge.points, [](const auto& p) {
                    return !std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z);
                });
        })) throw std::runtime_error("Invalid stored Assembly feature preview wire.");
}

// Keep Assembly placement-reference dimensions consistent with Part feature
// parameters: a numerically zero value is still a valid stored constraint,
// but it must not paint a meaningless dimension in the 3D view.
constexpr double visible_placement_dimension_epsilon = 1.0e-9;

std::string trim_ini(std::string value) {
    const auto first = value.find_first_not_of(" \t\r");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r");
    return value.substr(first, last - first + 1);
}

IniSections read_ini(const std::filesystem::path& path) {
    std::ifstream input(zima::document::native_file_io_path(path));
    if (!input) throw std::runtime_error("Cannot open assembly: " + zima::document::path_to_utf8(path));
    IniSections result;
    std::string line;
    std::string section;
    while (std::getline(input, line)) {
        line = trim_ini(std::move(line));
        if (line.empty() || line.front() == '#' || line.front() == ';') continue;
        if (line.front() == '[' && line.back() == ']') {
            section = trim_ini(line.substr(1, line.size() - 2));
            if (section.empty()) throw std::runtime_error("Invalid INI section");
            result.try_emplace(section);
            continue;
        }
        const auto separator = line.find('=');
        if (section.empty() || separator == std::string::npos) {
            throw std::runtime_error("Invalid INI document line");
        }
        result[section][trim_ini(line.substr(0, separator))] =
            trim_ini(line.substr(separator + 1));
    }
    if (!input.eof()) throw std::runtime_error("Cannot read assembly: " + zima::document::path_to_utf8(path));
    return result;
}

std::string ini_value(
    const IniSections& ini, const std::string& section, const std::string& key,
    std::string fallback = {}) {
    const auto found_section = ini.find(section);
    if (found_section == ini.end()) return fallback;
    const auto found = found_section->second.find(key);
    return found == found_section->second.end() ? fallback : found->second;
}

void write_ini(const std::filesystem::path& path, const IniSections& ini) {
    auto temporary = path;
    temporary += ".tmp";
    temporary = zima::document::native_file_io_path(temporary);
    {
        std::ofstream output(temporary, std::ios::trunc);
        if (!output) throw std::runtime_error("Cannot write assembly: " + zima::document::path_to_utf8(path));
        for (const auto& [section, values] : ini) {
            output << "[" << section << "]\n";
            for (const auto& [key, value] : values) output << key << "=" << value << "\n";
            output << "\n";
        }
        if (!output) throw std::runtime_error("Assembly write failed: " + zima::document::path_to_utf8(path));
    }
    try {
        zima::document::publish_temporary_file(temporary, path);
    } catch (...) {
        std::error_code cleanup_error;
        std::filesystem::remove(temporary, cleanup_error);
        throw;
    }
}

void append_viewer_mesh(zima::kernel::ViewerMesh& target,
                        zima::kernel::ViewerMesh source) {
    // This function owns source; transferring its payload keeps reference and
    // geometry order intact. An empty destination can take the entire storage,
    // including the large triangle/tag arrays following a wire-only Origin.
    const auto append=[](auto& destination,auto& incoming) {
        if(destination.empty())destination=std::move(incoming);
        else if constexpr(requires{destination.reserve_indexed(0);})
            destination.append_transformed(incoming,[](auto&){});
        else destination.insert(destination.end(),std::make_move_iterator(incoming.begin()),
            std::make_move_iterator(incoming.end()));
    };
    const auto append_indices=[&](auto& destination,auto& incoming,std::uint32_t offset) {
        if(offset==0)append(destination,incoming);
        else {
            destination.reserve(destination.size()+incoming.size());
            for(const auto index:incoming)destination.push_back(offset+index);
        }
    };
    append(target.images,source.images);
    const auto offset = static_cast<std::uint32_t>(target.vertices.size());
    append(target.vertices,source.vertices);
    append_indices(target.triangles,source.triangles,offset);
    append(target.triangle_references,source.triangle_references);
    append(target.edges,source.edges);
    target.annotation_frames.merge(source.annotation_frames);
    append(target.points,source.points);
    append(target.axes,source.axes);
    append(target.dimensions,source.dimensions);
    append(target.constraint_markers,source.constraint_markers);
    auto& references = target.original_references;
    auto& incoming = source.original_references;
    const auto reference_offset = static_cast<std::uint32_t>(references.vertices.size());
    append(references.vertices,incoming.vertices);
    append_indices(references.triangles,incoming.triangles,reference_offset);
    append(references.triangle_references,incoming.triangle_references);
    append(references.edges,incoming.edges);
    append(references.points,incoming.points);
    append(references.axes,incoming.axes);
}

void prefix_viewer_mesh_instance(zima::kernel::ViewerMesh& mesh,
                                 const std::string& instance_path) {
    zima::kernel::ReferencePathPrefix paths(instance_path);
    const auto prefix = [&](auto& reference) {
        reference.instance_path = paths(reference.instance_path);
    };
    mesh.triangle_references.transform_records(prefix);
    for (auto& edge : mesh.edges) {
        prefix(edge.reference);
        for (auto& reference : edge.edge_treatment_side_references) prefix(reference);
        for (auto& reference : edge.edge_treatment_endpoint_references) prefix(reference);
    }
    for (auto& point : mesh.points) prefix(point.reference);
    for (auto& axis : mesh.axes) prefix(axis.reference);
    for (auto& dimension : mesh.dimensions) prefix(dimension.reference);
    for (auto& marker : mesh.constraint_markers) prefix(marker.reference);
    mesh.original_references.triangle_references.transform_records(prefix);
    for (auto& edge : mesh.original_references.edges) {
        prefix(edge.reference);
        for (auto& reference : edge.edge_treatment_side_references) prefix(reference);
        for (auto& reference : edge.edge_treatment_endpoint_references) prefix(reference);
    }
    for (auto& point : mesh.original_references.points) prefix(point.reference);
    for (auto& axis : mesh.original_references.axes) prefix(axis.reference);
    decltype(mesh.annotation_frames) frames;
    for (auto& [identity, frame] : mesh.annotation_frames)
        frames.emplace(decltype(mesh.annotation_frames)::key_type{identity.first,
            instance_path + identity.second}, std::move(frame));
    mesh.annotation_frames = std::move(frames);
}

// Flatten immutable prepared packets into the already reserved destination.
// Unlike the owning append above, never replace an empty reserved vector with
// a small leaf's storage: thousands of exact-size regrowths would be quadratic.
void append_prepared_mesh(kernel::ViewerMesh& target,const kernel::ViewerMesh& source,bool include_edges=true) {
    const auto append=[](auto& destination,const auto& incoming) {
        if constexpr(requires{destination.reserve_indexed(0);})
            destination.append_transformed(incoming,[](auto&){});
        else destination.insert(destination.end(),incoming.begin(),incoming.end());
    };
    const auto geometry=[&](auto& destination,const auto& incoming) {
        const auto offset=static_cast<std::uint32_t>(destination.vertices.size());
        append(destination.vertices,incoming.vertices);
        for(const auto index:incoming.triangles)destination.triangles.push_back(offset+index);
        append(destination.triangle_references,incoming.triangle_references);
        if(include_edges)append(destination.edges,incoming.edges);
        append(destination.points,incoming.points);append(destination.axes,incoming.axes);
    };
    geometry(target,source);geometry(target.original_references,source.original_references);
    append(target.images,source.images);append(target.dimensions,source.dimensions);append(target.constraint_markers,source.constraint_markers);
    for(const auto& [key,frame]:source.annotation_frames)target.annotation_frames.try_emplace(key,frame);
}

std::string make_id() {
    return zima::kernel::make_stable_id();
}

class ComponentTransform {
    static constexpr double radians = 3.14159265358979323846 / 180.0;
    double cx,sx,cy,sy,cz,sz;
    zima::kernel::Vec3 translation;
    zima::kernel::Vec3 apply(const zima::kernel::Vec3& source,
            const zima::kernel::Vec3& offset) const {
        const zima::kernel::Vec3 rotated_x{
            source.x, cx * source.y - sx * source.z,
            sx * source.y + cx * source.z};
        const zima::kernel::Vec3 rotated_y{
            cy * rotated_x.x + sy * rotated_x.z, rotated_x.y,
            -sy * rotated_x.x + cy * rotated_x.z};
        return {
            cz * rotated_y.x - sz * rotated_y.y + offset.x,
            sz * rotated_y.x + cz * rotated_y.y + offset.y,
            rotated_y.z + offset.z,
        };
    }
public:
    explicit ComponentTransform(const ComponentPlacement& placement)
        :cx(std::cos(placement.rotation_x*radians)),sx(std::sin(placement.rotation_x*radians)),
         cy(std::cos(placement.rotation_y*radians)),sy(std::sin(placement.rotation_y*radians)),
         cz(std::cos(placement.rotation_z*radians)),sz(std::sin(placement.rotation_z*radians)),
         translation{placement.x,placement.y,placement.z} {}
    // Keep the original three rotations and arithmetic order. Only the six
    // trigonometric values are reused within one occurrence publication.
    zima::kernel::Vec3 point(const zima::kernel::Vec3& source) const {return apply(source,translation);}
    zima::kernel::Vec3 direction(const zima::kernel::Vec3& source) const {return apply(source,{});}
};

zima::kernel::Vec3 transform_point(
    const zima::kernel::Vec3& source, const ComponentPlacement& placement) {
    return ComponentTransform(placement).point(source);
}

zima::kernel::Vec3 transform_direction(
    const zima::kernel::Vec3& source, ComponentPlacement placement) {
    return ComponentTransform(placement).direction(source);
}

struct RotationMatrix {
    double value[3][3]{};
};

double dot(const zima::kernel::Vec3& a, const zima::kernel::Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

zima::kernel::Vec3 cross(const zima::kernel::Vec3& a, const zima::kernel::Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x};
}

double length(const zima::kernel::Vec3& value) {
    return std::sqrt(dot(value, value));
}

zima::kernel::Vec3 multiply(
    const RotationMatrix& matrix, const zima::kernel::Vec3& value) {
    return {
        matrix.value[0][0] * value.x + matrix.value[0][1] * value.y +
            matrix.value[0][2] * value.z,
        matrix.value[1][0] * value.x + matrix.value[1][1] * value.y +
            matrix.value[1][2] * value.z,
        matrix.value[2][0] * value.x + matrix.value[2][1] * value.y +
            matrix.value[2][2] * value.z};
}

RotationMatrix multiply(const RotationMatrix& left, const RotationMatrix& right) {
    RotationMatrix result;
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 3; ++column) {
            for (int index = 0; index < 3; ++index) {
                result.value[row][column] +=
                    left.value[row][index] * right.value[index][column];
            }
        }
    }
    return result;
}

RotationMatrix placement_rotation(const ComponentPlacement& placement) {
    constexpr double radians = 3.14159265358979323846 / 180.0;
    const double cx = std::cos(placement.rotation_x * radians);
    const double sx = std::sin(placement.rotation_x * radians);
    const double cy = std::cos(placement.rotation_y * radians);
    const double sy = std::sin(placement.rotation_y * radians);
    const double cz = std::cos(placement.rotation_z * radians);
    const double sz = std::sin(placement.rotation_z * radians);
    return {{{cy * cz, cz * sx * sy - cx * sz, sx * sz + cx * cz * sy},
             {cy * sz, cx * cz + sx * sy * sz, cx * sy * sz - cz * sx},
             {-sy, cy * sx, cx * cy}}};
}

void set_placement_rotation(ComponentPlacement& placement, const RotationMatrix& rotation) {
    constexpr double degrees = 180.0 / 3.14159265358979323846;
    const double y = std::atan2(-rotation.value[2][0],
        std::hypot(rotation.value[0][0], rotation.value[1][0]));
    const double cy = std::cos(y);
    double x{};
    double z{};
    if (std::abs(cy) > 1.0e-10) {
        x = std::atan2(rotation.value[2][1], rotation.value[2][2]);
        z = std::atan2(rotation.value[1][0], rotation.value[0][0]);
    } else {
        x = 0.0;
        z = std::atan2(-rotation.value[0][1], rotation.value[1][1]);
    }
    placement.rotation_x = x * degrees;
    placement.rotation_y = y * degrees;
    placement.rotation_z = z * degrees;
}

template <typename Reference>
void assign_instance(Reference& reference, zima::kernel::ReferencePathPrefix& paths) {
    // Display-body triangles and edges deliberately have no persistent
    // owner/semantic identity, but still belong to one exact occurrence.
    // Carry that viewer-only occurrence path as well so whole-body colour and
    // wire selection never have to rebuild geometry to discover ownership.
    reference.instance_path = paths(reference.instance_path);
}

const char* source_kind_name(ComponentSourceKind kind) {
    return kind == ComponentSourceKind::Part ? "part" : kind==ComponentSourceKind::Pattern ? "pattern" : "assembly";
}

ComponentSourceKind source_kind_from_name(const std::string& name) {
    if (name == "pattern") return ComponentSourceKind::Pattern;
    if (name == "part") return ComponentSourceKind::Part;
    if (name == "assembly") return ComponentSourceKind::Assembly;
    throw std::runtime_error("Unknown component source kind");
}

const char* dependency_kind_name(ComponentDependencyKind kind) {
    switch (kind) {
    case ComponentDependencyKind::DerivedCopyReference: return "derived_copy_reference";
    case ComponentDependencyKind::PlacementReference: return "placement_reference";
    case ComponentDependencyKind::ExternalSketchReference:
        return "external_sketch_reference";
    }
    throw std::invalid_argument("Unknown component dependency kind");
}

ComponentDependencyKind dependency_kind_from_name(const std::string& name) {
    if(name=="derived_copy_reference")return ComponentDependencyKind::DerivedCopyReference;
    if (name == "placement_reference") {
        return ComponentDependencyKind::PlacementReference;
    }
    if (name == "external_sketch_reference") {
        return ComponentDependencyKind::ExternalSketchReference;
    }
    throw std::runtime_error("Unknown component dependency kind");
}

const char* mate_reference_kind_name(MateReferenceKind kind) {
    switch (kind) {
    case MateReferenceKind::Face: return "face";
    case MateReferenceKind::Axis: return "axis";
    case MateReferenceKind::CylinderFace: return "cylinder_face";
    case MateReferenceKind::SphereFace: return "sphere_face";
    case MateReferenceKind::Point: return "point";
    }
    throw std::invalid_argument("Unknown Assembly mate reference kind");
}

MateReferenceKind mate_reference_kind_from_name(const std::string& name) {
    if (name == "face") return MateReferenceKind::Face;
    if (name == "axis") return MateReferenceKind::Axis;
    if (name == "cylinder_face") return MateReferenceKind::CylinderFace;
    if (name == "sphere_face") return MateReferenceKind::SphereFace;
    if (name == "point") return MateReferenceKind::Point;
    throw std::runtime_error("Unknown Assembly mate reference kind");
}

const char* mate_kind_name(MateKind kind) {
    switch (kind) {
    case MateKind::PlaneCoincident: return "plane_coincident";
    case MateKind::AxisCoincident: return "axis_coincident";
    case MateKind::PointCoincident: return "point_coincident";
    case MateKind::PlaneAngle: return "plane_angle";
    case MateKind::Tangent: return "tangent";
    case MateKind::GearTeeth: return "gear_teeth";
    }
    throw std::invalid_argument("Unknown Assembly mate kind");
}

MateKind mate_kind_from_name(const std::string& name,int version) {
    // 74 -> 75 is additive. Earlier rows retain their exact mate kind and
    // references. Never infer tooth contact from an older pair of faces.
    if(version>=75 && name=="gear_teeth")return MateKind::GearTeeth;
    if (name == "plane_coincident") return MateKind::PlaneCoincident;
    if (name == "axis_coincident") return MateKind::AxisCoincident;
    if (name == "point_coincident") return MateKind::PointCoincident;
    if (name == "plane_angle") return MateKind::PlaneAngle;
    if (name == "tangent") return MateKind::Tangent;
    throw std::runtime_error("Unknown Assembly mate kind");
}

nlohmann::json placement_json(const ComponentPlacement& p) {
    return {{"x",p.x},{"y",p.y},{"z",p.z},{"rotation_x",p.rotation_x},{"rotation_y",p.rotation_y},{"rotation_z",p.rotation_z}};
}
ComponentPlacement read_placement(const nlohmann::json& p) {
    return {p.at("x").get<double>(),p.at("y").get<double>(),p.at("z").get<double>(),
            p.at("rotation_x").get<double>(),p.at("rotation_y").get<double>(),p.at("rotation_z").get<double>()};
}

nlohmann::json serialize_mate_reference(const MateReference& reference) {
    return nlohmann::json{
        {"kind", mate_reference_kind_name(reference.kind)},
        {"instance_path", reference.instance_path.encoded()},
        {"owner_id", reference.owner_id},
        {"semantic_key", reference.semantic_key}};
}

MateReference load_mate_reference(const nlohmann::json& value) {
    return MateReference{
        mate_reference_kind_from_name(value.at("kind").get<std::string>()),
        InstancePath::decode(value.at("instance_path").get<std::string>()),
        value.at("owner_id").get<std::string>(),
        value.at("semantic_key").get<std::string>()};
}

void validate_contact_reference(const ComponentPlacementReference& reference) {
    if(reference.mate_type==MateKind::GearTeeth) {
        const auto valid=[](const MateReference& r) {
            return r.kind==MateReferenceKind::Face&&r.instance_path.occurrence_ids.size()==1&&
                !r.owner_id.empty()&&is_tooth_flank_key(r.semantic_key);
        };
        if(!valid(reference.component_reference)||!valid(reference.target_reference)||
            reference.component_reference.instance_path==reference.target_reference.instance_path||
            reference.offset!=0||reference.flip||reference.lower_limit||reference.upper_limit||!reference.offset_locked)
            throw std::runtime_error("Select an intact involute flank on a cylindrical gear.");
    }
    if(reference.mate_type==MateKind::Tangent &&
        (!round_plane_pair(reference.component_reference.kind,reference.target_reference.kind) ||
         reference.offset!=0 || reference.lower_limit || reference.upper_limit))
        throw std::runtime_error("Tangency requires a sphere or cylinder and a plane, zero offset and no limits.");
}

nlohmann::json serialize_placement_reference(
    const ComponentPlacementReference& reference) {
    validate_contact_reference(reference);
    nlohmann::json serialized{
        {"id", reference.id},
        {"mate_type", mate_kind_name(reference.mate_type)},
        {"component_reference", serialize_mate_reference(reference.component_reference)},
        {"target_reference", serialize_mate_reference(reference.target_reference)},
        {"offset", reference.offset}, {"offset_locked",reference.offset_locked},
        {"flip", reference.flip}};
    if (reference.lower_limit) serialized["lower_limit"] = *reference.lower_limit;
    if (reference.upper_limit) serialized["upper_limit"] = *reference.upper_limit;
    return serialized;
}

ComponentPlacementReference load_placement_reference(const nlohmann::json& value,int version) {
    ComponentPlacementReference reference;
    reference.id=value.at("id").get<std::string>();
    reference.mate_type = mate_kind_from_name(value.at("mate_type").get<std::string>(),version);
    reference.component_reference =
        load_mate_reference(value.at("component_reference"));
    reference.target_reference = load_mate_reference(value.at("target_reference"));
    reference.offset = value.at("offset").get<double>();
    reference.offset_locked=value.value("offset_locked",false);
    reference.flip = value.at("flip").get<bool>();
    if (value.contains("lower_limit")) {
        reference.lower_limit = value.at("lower_limit").get<double>();
    }
    if (value.contains("upper_limit")) {
        reference.upper_limit = value.at("upper_limit").get<double>();
    }
    validate_contact_reference(reference);
    return reference;
}

nlohmann::json serialize_snapshot(const OccurrenceSnapshot& snapshot) {
    nlohmann::json children = nlohmann::json::array();
    for (const auto& child : snapshot.children) children.push_back(serialize_snapshot(child));
    return {
        {"occurrence_id", snapshot.occurrence_id}, {"name", snapshot.name},
        {"source_document_id", snapshot.source_document_id},
        {"source_kind", source_kind_name(snapshot.source_kind)},
        {"manually_suppressed", snapshot.manually_suppressed},
        {"dependency_suppressed", snapshot.dependency_suppressed},
        {"visible", snapshot.visible}, {"grounded", snapshot.grounded},
        {"placement_valid",snapshot.placement_valid},
        {"placement", {
            {"x", snapshot.placement.x}, {"y", snapshot.placement.y},
            {"z", snapshot.placement.z},
            {"rotation_x", snapshot.placement.rotation_x},
            {"rotation_y", snapshot.placement.rotation_y},
            {"rotation_z", snapshot.placement.rotation_z},
        }},
        {"children", std::move(children)},
        {"derived_source_id", snapshot.derived_source_id},{"pattern_group",snapshot.pattern_group},
    };
}

OccurrenceSnapshot load_snapshot(const nlohmann::json& source) {
    OccurrenceSnapshot snapshot;
    snapshot.occurrence_id = source.at("occurrence_id").get<std::string>();
    snapshot.name = source.at("name").get<std::string>();
    snapshot.derived_source_id = source.at("derived_source_id").get<std::string>();
    snapshot.pattern_group=source.at("pattern_group").get<bool>();
    snapshot.source_document_id = source.at("source_document_id").get<std::string>();
    snapshot.source_kind = source_kind_from_name(source.at("source_kind").get<std::string>());
    snapshot.manually_suppressed = source.at("manually_suppressed").get<bool>();
    snapshot.dependency_suppressed = source.at("dependency_suppressed").get<bool>();
    snapshot.visible = source.at("visible").get<bool>();
    snapshot.grounded = source.at("grounded").get<bool>();
    snapshot.placement_valid=source.value("placement_valid",true);
    const auto& placement = source.at("placement");
    snapshot.placement = {
        placement.at("x").get<double>(), placement.at("y").get<double>(),
        placement.at("z").get<double>(),
        placement.at("rotation_x").get<double>(),
        placement.at("rotation_y").get<double>(),
        placement.at("rotation_z").get<double>(),
    };
    if (snapshot.occurrence_id.empty() || snapshot.name.empty() ||
        snapshot.source_document_id.empty()) {
        throw std::runtime_error("Nested Assembly snapshot identity is invalid");
    }
    for (const auto& child : source.at("children")) {
        snapshot.children.push_back(load_snapshot(child));
    }
    if (snapshot.source_kind == ComponentSourceKind::Part &&
        !snapshot.children.empty()) {
        throw std::runtime_error("Part snapshot must not contain child occurrences");
    }
    return snapshot;
}

void validate_snapshot_list(const std::vector<OccurrenceSnapshot>& snapshots) {
    std::unordered_set<std::string> ids;
    for (const auto& snapshot : snapshots) {
        if (snapshot.occurrence_id.empty() || snapshot.name.empty() ||
            snapshot.source_document_id.empty() ||
            !ids.insert(snapshot.occurrence_id).second) {
            throw std::runtime_error("Nested Assembly snapshot identity is invalid");
        }
        if (snapshot.source_kind == ComponentSourceKind::Part &&
            !snapshot.children.empty()) {
            throw std::runtime_error("Part snapshot must not contain child occurrences");
        }
        for (const double value : {
                snapshot.placement.x, snapshot.placement.y, snapshot.placement.z,
                snapshot.placement.rotation_x, snapshot.placement.rotation_y,
                snapshot.placement.rotation_z}) {
            if (!std::isfinite(value)) {
                throw std::runtime_error(
                    "Nested Assembly snapshot placement must be finite");
            }
        }
        validate_snapshot_list(snapshot.children);
    }
}

// The placement solve and mobility report share these same local reference
// equations. OCCT and scene reconstruction are absent from numerical iterations.
using Motion = std::array<double,6>;
using Jacobian = std::vector<Motion>;
using Vec3 = zima::kernel::Vec3;
struct PlacementPose { Vec3 position; RotationMatrix rotation; };
struct PlacementEquation {
    MateKind kind;
    Vec3 point, direction, target_point, target_direction, angle_axis;
    double value{};
    bool moving_plane{};
    bool cylinder_contact{};
    std::function<Vec3(const PlacementPose&,Vec3,bool)> contact_error;
    std::function<double(Vec3)> travel;
};
struct PlacementSystem { std::vector<PlacementEquation> constraints; double scale{1.0}; bool unresolved_contact{}; };
Vec3 subtract(Vec3 a,Vec3 b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
Vec3 add(Vec3 a,Vec3 b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
Vec3 scaled(Vec3 a,double s) { return {a.x*s,a.y*s,a.z*s}; }
Vec3 unrotate(const RotationMatrix& r,Vec3 v) {
    return {r.value[0][0]*v.x+r.value[1][0]*v.y+r.value[2][0]*v.z,
        r.value[0][1]*v.x+r.value[1][1]*v.y+r.value[2][1]*v.z,
        r.value[0][2]*v.x+r.value[1][2]*v.y+r.value[2][2]*v.z};
}
// The compact original-reference cache keeps the vertices separately
// from the edge. Recover their stable IDs before trimming the reference
// scene so cold and newly calculated occurrences agree on Flip.
void complete_line_endpoints(kernel::ViewerEdge& edge,const kernel::ViewerReferenceGeometry& source) {
    if(edge.edge_treatment_endpoint_references.size()==2||edge.points.size()!=2||!edge_axis(edge))return;
    const auto vertex=[&](Vec3 p) -> const kernel::VertexReference* {
        const kernel::VertexReference* found=nullptr;
        for(const auto& v:source.points) {
            const auto& id=v.reference;
            if(id.instance_path!=edge.reference.instance_path||id.owner_id!=edge.reference.owner_id||
                !id.valid()||length(subtract(v.position,p))>1.e-7)continue;
            if(found&&found->semantic_key!=id.semantic_key)return nullptr;
            found=&id;
        }
        return found;
    };
    const auto* a=vertex(edge.points.front());
    const auto* b=vertex(edge.points.back());
    if(a&&b&&a->semantic_key!=b->semantic_key)edge.edge_treatment_endpoint_references={*a,*b};
}

std::optional<ResolvedAxis> resolve_edge_axis(const kernel::ViewerEdge& edge,
        const kernel::ViewerReferenceGeometry& source) {
    if(edge.edge_treatment_endpoint_references.size()==2||source.points.empty())return edge_axis(edge);
    auto copy=edge;
    complete_line_endpoints(copy,source);
    return edge_axis(copy);
}

using ReferenceSources = std::initializer_list<const zima::kernel::ViewerReferenceGeometry*>;
std::optional<Vec3> reference_direction(const MateReference& reference, ReferenceSources sources) {
    const auto matches = [&](const auto& key) { return key.owner_id == reference.owner_id &&
        key.semantic_key == reference.semantic_key && key.instance_path == reference.instance_path.encoded(); };
    for (const auto* geometry : sources) {
        if (reference.kind == MateReferenceKind::Axis) {
            for (const auto& axis : geometry->axes) if (matches(axis.reference)) return axis.direction;
            for (const auto& edge : geometry->edges) if (matches(edge.reference))
                if (const auto axis=resolve_edge_axis(edge,*geometry)) return axis->direction;
        } else if (reference.kind == MateReferenceKind::CylinderFace) {
            for (const auto& face : geometry->triangle_references)
                if (matches(face) && face.surface && face.surface->kind == kernel::SurfaceGeometry::Kind::Cylinder)
                    return face.surface->axis;
        } else if (reference.kind == MateReferenceKind::Face) {
            for(const auto& face:geometry->triangle_references)if(matches(face)) {
                const auto surface=face.surface?face.surface:face.contour_surface;
                if(surface&&surface->kind==kernel::SurfaceGeometry::Kind::Plane&&length(surface->axis)>1e-12)
                    return scaled(surface->axis,(surface->reversed?-1.:1.)/length(surface->axis));
            }
        }
    }
    return {};
}
Vec3 angular_orientation_axis(const AssemblyDocument& document,const PartOccurrence* component,
        const ComponentPlacementReference& row,Vec3 normal,ReferenceSources sources,bool leaf_surface_frames=false) {
    const auto transverse=[&](Vec3 direction)->std::optional<Vec3> {
        const auto projected=subtract(direction,scaled(normal,dot(normal,direction)));
        if(length(projected)>1e-8)return scaled(projected,1/length(projected));
        return {};
    };
    // The existing hinge axis, then its seating plane, define front/top.
    // These are directed persisted references, independent of the camera and
    // the sign/last solved pose of the moving component.
    if(component)for(const auto kind:{MateKind::AxisCoincident,MateKind::PlaneCoincident})
        for(const auto& other:component->placement_references)if(other.mate_type==kind)
            if(auto direction=reference_direction(other.target_reference,sources)) {
                if(leaf_surface_frames && (other.target_reference.kind==MateReferenceKind::CylinderFace || other.target_reference.kind==MateReferenceKind::Face)) {
                    const auto& path=other.target_reference.instance_path.occurrence_ids;
                    std::vector<ComponentPlacement> placements;
                    if(!path.empty())if(const auto* root=document.find_occurrence(path.front())) {
                        placements.push_back(root->placement);const auto* children=&root->nested_snapshot;
                        for(std::size_t i=1;i<path.size();++i) {
                            const auto child=std::ranges::find(*children,path[i],&OccurrenceSnapshot::occurrence_id);
                            if(child==children->end()){direction.reset();break;}
                            placements.push_back(child->placement);children=&child->children;
                        }
                    }
                    if(direction)for(auto p=placements.rbegin();p!=placements.rend();++p)*direction=transform_direction(*direction,*p);
                }
                if(direction)if(const auto axis=transverse(*direction))return *axis;
            }
    std::string source_id=document.document_id;
    if(!row.target_reference.instance_path.occurrence_ids.empty()) {
        const auto* target=document.find_occurrence(row.target_reference.instance_path.occurrence_ids.front());
        if(target)source_id=target->source_document_id;
    }
    // With no second orienting reference, use the target's own origin frame.
    // Prefer an explicitly referenced Body/container origin when available.
    for(const auto& owner:{row.target_reference.owner_id,source_id+":origin"})
        for(const auto* key:{"origin:axis:x","origin:axis:y","origin:axis:z"}) {
            const MateReference reference{MateReferenceKind::Axis,row.target_reference.instance_path,owner,key};
            if(const auto direction=reference_direction(reference,sources))
                if(const auto axis=transverse(*direction))return *axis;
        }
    for(const auto direction:{Vec3{1,0,0},Vec3{0,1,0},Vec3{0,0,1}})
        if(const auto axis=transverse(direction))return *axis;
    throw std::runtime_error("Orientace úhlové reference není platná.");
}
double signed_plane_angle(Vec3 first,Vec3 second,Vec3 axis) {
    const auto perpendicular=cross(first,second);
    const double angle=std::atan2(length(perpendicular),dot(first,second));
    return dot(axis,perpendicular)<0 ? -angle : angle;
}
PlacementPose placement_pose(const ComponentPlacement& p) { return {{p.x,p.y,p.z},placement_rotation(p)}; }
PlacementPose step_pose(PlacementPose pose,const Motion& step,double factor,double scale) {
    pose.position=add(pose.position,{step[0]*factor*scale,step[1]*factor*scale,step[2]*factor*scale});
    const Vec3 w{step[3]*factor,step[4]*factor,step[5]*factor};
    const double angle=length(w);
    if(angle>1e-16) {
        const auto n=scaled(w,1.0/angle);const double c=std::cos(angle),sn=std::sin(angle),v=1-c;
        const RotationMatrix r{{{c+n.x*n.x*v,n.x*n.y*v-n.z*sn,n.x*n.z*v+n.y*sn},
            {n.y*n.x*v+n.z*sn,c+n.y*n.y*v,n.y*n.z*v-n.x*sn},
            {n.z*n.x*v-n.y*sn,n.z*n.y*v+n.x*sn,c+n.z*n.z*v}}};
        pose.rotation=multiply(r,pose.rotation);
    }
    return pose;
}
PlaneResolution resolve_plane_in_scene(
    const MateReference& reference, const kernel::ViewerMesh& scene) {
    if (reference.kind != MateReferenceKind::Face) {
        return {MateStatus::UnsupportedGeometry, {}};
    }
    const auto& faces=scene.original_references.triangle_references;
    const auto found=std::ranges::find_if(faces,[&](const auto& face) {
        return face.instance_path==reference.instance_path.encoded() &&
            face.owner_id==reference.owner_id && face.semantic_key==reference.semantic_key;
    });
    if(found==faces.end())return {MateStatus::MissingReference,{}};
    // Triangle tags carry semantic face identity and exact authored support.
    // No sample vertex, tessellation index or fitted normal defines a mate.
    const auto surface=found->surface?found->surface:found->contour_surface;
    if(!surface || surface->kind!=kernel::SurfaceGeometry::Kind::Plane)
        return {MateStatus::UnsupportedGeometry,{}};
    const auto magnitude=length(surface->axis);
    if(!std::isfinite(magnitude)||magnitude<=1e-12)
        return {MateStatus::UnsupportedGeometry,{}};
    return {MateStatus::Valid,{surface->origin,
        scaled(surface->axis,(surface->reversed?-1.:1.)/magnitude)}};
}

AxisResolution resolve_axis_in_scene(
    const MateReference& reference, const kernel::ViewerMesh& scene) {
    if (reference.kind == MateReferenceKind::CylinderFace) {
        const auto& faces = scene.original_references.triangle_references;
        const auto found = std::ranges::find_if(faces, [&](const auto& face) {
            return face.instance_path == reference.instance_path.encoded() &&
                face.owner_id == reference.owner_id && face.semantic_key == reference.semantic_key;
        });
        if (found == faces.end()) return {MateStatus::MissingReference, {}};
        if (!found->surface || found->surface->kind != kernel::SurfaceGeometry::Kind::Cylinder)
            return {MateStatus::UnsupportedGeometry, {}};
        const auto& cylinder = *found->surface;
        return {MateStatus::Valid, {cylinder.origin, cylinder.axis}};
    }
    if (reference.kind != MateReferenceKind::Axis) {
        return {MateStatus::UnsupportedGeometry, {}};
    }
    const std::string path = reference.instance_path.encoded();
    const auto& axes = scene.original_references.axes;
    const auto found = std::find_if(axes.begin(), axes.end(),
        [&](const auto& axis) {
            return axis.reference.instance_path == path &&
                axis.reference.owner_id == reference.owner_id &&
                axis.reference.semantic_key == reference.semantic_key;
        });
    if (found != axes.end()) return {MateStatus::Valid, {found->point, found->direction}};
    // Keep the existing axis mate and the exact occurrence/owner/edge key.
    // Losing the segment or changing it into a curve invalidates the mate.
    std::optional<ResolvedAxis> line;
    for(const auto& edge:scene.original_references.edges){
        const auto& r=edge.reference;
        if(r.instance_path!=path||r.owner_id!=reference.owner_id||r.semantic_key!=reference.semantic_key)continue;
        if(line)return {MateStatus::UnsupportedGeometry,{}};
        line=resolve_edge_axis(edge,scene.original_references);
        if(!line)return {MateStatus::UnsupportedGeometry,{}};
    }
    if(!line)return {MateStatus::MissingReference,{}};
    return {MateStatus::Valid,*line};
}

CylinderResolution resolve_cylinder_in_scene(const MateReference& reference, const kernel::ViewerMesh& scene) {
    if(reference.kind!=MateReferenceKind::CylinderFace)return {MateStatus::UnsupportedGeometry,{}};
    const auto& faces=scene.original_references.triangle_references;
    const auto found=std::ranges::find_if(faces,[&](const auto& face) {
        return face.instance_path==reference.instance_path.encoded() &&
            face.owner_id==reference.owner_id && face.semantic_key==reference.semantic_key;
    });
    if(found==faces.end())return {MateStatus::MissingReference,{}};
    const auto surface=found->surface?found->surface:found->contour_surface;
    if(!surface || surface->kind!=kernel::SurfaceGeometry::Kind::Cylinder ||
        !std::isfinite(surface->radius) || surface->radius<=0 ||
        !std::isfinite(surface->origin.x) || !std::isfinite(surface->origin.y) || !std::isfinite(surface->origin.z))
        return {MateStatus::UnsupportedGeometry,{}};
    const double magnitude=length(surface->axis);
    if(!std::isfinite(magnitude)||magnitude<=1e-12)return {MateStatus::UnsupportedGeometry,{}};
    return {MateStatus::Valid,{surface->origin,scaled(surface->axis,1/magnitude)},surface->radius};
}

SphereResolution resolve_sphere_in_scene(const MateReference& reference, const kernel::ViewerMesh& scene) {
    if(reference.kind!=MateReferenceKind::SphereFace)return {MateStatus::UnsupportedGeometry,{}};
    const auto& faces=scene.original_references.triangle_references;
    const auto found=std::ranges::find_if(faces,[&](const auto& face) {
        return face.instance_path==reference.instance_path.encoded() &&
            face.owner_id==reference.owner_id && face.semantic_key==reference.semantic_key;
    });
    if(found==faces.end())return {MateStatus::MissingReference,{}};
    const auto surface=found->surface?found->surface:found->contour_surface;
    if(!surface || surface->kind!=kernel::SurfaceGeometry::Kind::Sphere ||
        !std::isfinite(surface->radius) || surface->radius<=0 ||
        !std::isfinite(surface->origin.x) || !std::isfinite(surface->origin.y) || !std::isfinite(surface->origin.z))
        return {MateStatus::UnsupportedGeometry,{}};
    return {MateStatus::Valid,surface->origin,surface->radius};
}

PointResolution resolve_point_in_scene(
    const MateReference& reference, const kernel::ViewerMesh& scene) {
    if (reference.kind == MateReferenceKind::SphereFace) {
        const auto& faces = scene.original_references.triangle_references;
        const auto found = std::ranges::find_if(faces, [&](const auto& face) {
            return face.instance_path == reference.instance_path.encoded() &&
                face.owner_id == reference.owner_id && face.semantic_key == reference.semantic_key;
        });
        if (found == faces.end()) return {MateStatus::MissingReference, {}};
        const auto surface=found->surface?found->surface:found->contour_surface;
        if (!surface || surface->kind != kernel::SurfaceGeometry::Kind::Sphere)
            return {MateStatus::UnsupportedGeometry, {}};
        return {MateStatus::Valid, surface->origin};
    }
    if (reference.kind != MateReferenceKind::Point) {
        return {MateStatus::UnsupportedGeometry, {}};
    }
    const std::string path = reference.instance_path.encoded();
    const auto& points = scene.original_references.points;
    const auto found = std::find_if(points.begin(), points.end(),
        [&](const auto& point) {
            return point.reference.instance_path == path &&
                point.reference.owner_id == reference.owner_id &&
                point.reference.semantic_key == reference.semantic_key;
        });
    if (found == points.end()) return {MateStatus::MissingReference, {}};
    return {MateStatus::Valid, found->position};
}

kernel::ViewerMesh placement_reference_scene(const AssemblyDocument& document,
    const std::vector<ComponentPlacementReference>& references);

bool has_gear_mate(const PartOccurrence& part) {
    return std::ranges::any_of(part.placement_references,[](const auto& r){return r.mate_type==MateKind::GearTeeth;});
}

// Every projector works in the support's original world frame. Motion of
// the support instead of the point is handled by the inverse rigid transform.
std::optional<PointSupport> point_support_in_scene(const AssemblyDocument& document,const kernel::ViewerMesh& scene,
        const ComponentPlacementReference& row) {
    if(row.mate_type!=MateKind::PointCoincident || !point_support_pair(row.component_reference.kind,row.target_reference.kind) ||
            row.offset!=0. || row.lower_limit || row.upper_limit)return {};
    const bool inverse=row.component_reference.kind!=MateReferenceKind::Point;
    const auto& support=inverse?row.component_reference:row.target_reference;
    const auto point=resolve_point_in_scene(inverse?row.target_reference:row.component_reference,scene);
    if(point.status!=MateStatus::Valid)return {};
    Vec3 origin{},direction{};
    std::function<Vec3(Vec3)> project;
    std::function<double(Vec3,Vec3)> travel;
    std::optional<double> segment_length;
    if(support.kind==MateReferenceKind::Face) {
        const auto plane=resolve_plane_in_scene(support,scene);
        const auto& path=support.instance_path.occurrence_ids;
        if(plane.status!=MateStatus::Valid || path.empty())return {};
        const auto* part=document.find_occurrence(path.front());
        if(!part || part->source_missing || part->suppressed)return {};
        const auto frame=placement_pose(part->placement);
        auto local=support.instance_path;
        local.occurrence_ids.erase(local.occurrence_ids.begin());
        const auto contact=kernel::plane_contact(part->calculated_source,
            {support.owner_id,support.semantic_key,local.encoded()});
        if(!contact.nearest)return {};
        origin=plane.plane.point;
        direction=plane.plane.normal;
        travel=[frame,limit=contact.travel_fraction](Vec3 a,Vec3 b) {
            return limit(unrotate(frame.rotation,subtract(a,frame.position)),unrotate(frame.rotation,subtract(b,frame.position)));
        };
        project=[frame,contact=contact.nearest](Vec3 p) {
            const auto local=unrotate(frame.rotation,subtract(p,frame.position));
            return add(frame.position,multiply(frame.rotation,contact(local)));
        };
    } else {
        const auto line=resolve_axis_in_scene(support,scene);
        if(line.status!=MateStatus::Valid)return {};
        origin=line.axis.point;
        const auto magnitude=length(line.axis.direction);
        if(!std::isfinite(magnitude)||magnitude<1.e-12)return {};
        direction=scaled(line.axis.direction,1./magnitude);
        const auto matches=[&](const auto& value) {
            const auto& id=value.reference;
            return id.instance_path==support.instance_path.encoded() && id.owner_id==support.owner_id &&
                id.semantic_key==support.semantic_key;
        };
        // Datum axes are infinite. A line used as a coaxial reference
        // remains a finite segment when paired with a point.
        if(!std::ranges::any_of(scene.original_references.axes,matches)) {
            const auto& edges=scene.original_references.edges;
            const auto it=std::ranges::find_if(edges,matches);
            if(it==edges.end()||!edge_axis(*it))return {};
            const auto& ends=it->exact_spline?it->exact_spline->poles:it->points;
            const auto span=length(subtract(ends.back(),ends.front()));
            segment_length=span;
            project=[origin,direction,span](Vec3 p) {
                return add(origin,scaled(direction,std::clamp(dot(subtract(p,origin),direction),0.,span)));
            };
        }
    }
    const bool planar=support.kind==MateReferenceKind::Face;
    return PointSupport{point.point,origin,direction,planar,inverse,std::move(project),segment_length,std::move(travel)};
}

bool prepare_point_support(const AssemblyDocument& document,const kernel::ViewerMesh& scene,
        const ComponentPlacementReference& row,const PlacementPose& initial,
        PlacementEquation& equation,Vec3& moving_point) {
    auto resolved=point_support_in_scene(document,scene,row);
    if(!resolved)return false;
    moving_point=resolved->inverse?resolved->origin:resolved->point;
    equation.target_point=resolved->inverse?resolved->point:resolved->origin;
    if(resolved->travel)equation.travel=[limit=resolved->travel,p=resolved->point,reverse=resolved->inverse](Vec3 delta) {
        return limit(p,reverse?subtract(p,delta):add(p,delta));
    };
    equation.contact_error=[c=std::move(*resolved),initial](const PlacementPose& pose,Vec3 delta,bool bounded) {
        const auto offset=c.inverse?multiply(initial.rotation,unrotate(pose.rotation,scaled(delta,-1.))):delta;
        const auto error=c.error(add(c.origin,offset),bounded);
        return c.inverse?scaled(multiply(pose.rotation,unrotate(initial.rotation,error)),-1.):error;
    };
    return true;
}

PlacementSystem make_placement_system(const AssemblyDocument& document,const PartOccurrence& component) {
    PlacementSystem system;
    if(component.placement_references.empty()) return system;
    const auto reference_scene=placement_reference_scene(document,component.placement_references);
    const auto pose=placement_pose(component.placement);
    for(const auto& row:component.placement_references) {
        // A tooth pair indexes the one remaining shaft rotation after the
        // bearing and seating equations have been solved in their own frame.
        if(row.mate_type==MateKind::GearTeeth)continue;
        PlacementEquation equation;equation.kind=row.mate_type;equation.value=row.offset;
        if(!std::isfinite(row.offset)) throw std::runtime_error("Hodnota vazby musí být konečné číslo.");
        Vec3 moving_point{},moving_direction{};
        if(row.mate_type==MateKind::PointCoincident && point_support_pair(row.component_reference.kind,row.target_reference.kind)) {
            if(!prepare_point_support(document,reference_scene,row,pose,equation,moving_point)) {
                system.unresolved_contact=true;continue;
            }
        } else if(row.mate_type==MateKind::PointCoincident) {
            const auto moving=resolve_point_in_scene(row.component_reference,reference_scene),target=resolve_point_in_scene(row.target_reference,reference_scene);
            if(moving.status!=MateStatus::Valid || target.status!=MateStatus::Valid) {
                system.unresolved_contact=true;continue;
            }
            moving_point=moving.point;equation.target_point=target.point;
        } else if(row.mate_type==MateKind::AxisCoincident) {
            const auto moving=resolve_axis_in_scene(row.component_reference,reference_scene),target=resolve_axis_in_scene(row.target_reference,reference_scene);
            if(moving.status!=MateStatus::Valid || target.status!=MateStatus::Valid) {
                system.unresolved_contact=true;continue;
            }
            moving_point=moving.axis.point;moving_direction=moving.axis.direction;
            equation.target_point=target.axis.point;equation.target_direction=target.axis.direction;
        } else if(row.mate_type==MateKind::Tangent) {
            if(row.component_reference.owner_id.empty() || row.target_reference.owner_id.empty())continue;
            validate_contact_reference(row);
            equation.moving_plane=row.component_reference.kind==MateReferenceKind::Face;
            const auto& round=equation.moving_plane?row.target_reference:row.component_reference;
            equation.cylinder_contact=round.kind==MateReferenceKind::CylinderFace;
            Vec3 center{},axis{};double radius{};MateStatus status{};
            if(equation.cylinder_contact) {
                const auto cylinder=resolve_cylinder_in_scene(round,reference_scene);
                center=cylinder.axis.point;axis=cylinder.axis.direction;radius=cylinder.radius;status=cylinder.status;
            } else {
                const auto sphere=resolve_sphere_in_scene(round,reference_scene);
                center=sphere.center;radius=sphere.radius;status=sphere.status;
            }
            const auto plane=resolve_plane_in_scene(equation.moving_plane?row.component_reference:row.target_reference,reference_scene);
            if(status!=MateStatus::Valid || plane.status!=MateStatus::Valid) {
                system.unresolved_contact=true;continue;
            }
            equation.value=(row.flip?-1.:1.)*radius;
            moving_point=equation.moving_plane?plane.plane.point:center;
            equation.target_point=equation.moving_plane?center:plane.plane.point;
            moving_direction=equation.moving_plane?plane.plane.normal:axis;
            equation.target_direction=equation.moving_plane?axis:plane.plane.normal;
        } else {
            const auto moving=resolve_plane_in_scene(row.component_reference,reference_scene),target=resolve_plane_in_scene(row.target_reference,reference_scene);
            if(moving.status!=MateStatus::Valid || target.status!=MateStatus::Valid) {
                system.unresolved_contact=true;continue;
            }
            moving_point=moving.plane.point;moving_direction=moving.plane.normal;
            equation.target_point=target.plane.point;equation.target_direction=target.plane.normal;
        }
        equation.point=unrotate(pose.rotation,subtract(moving_point,pose.position));
        equation.direction=unrotate(pose.rotation,moving_direction);
        if(row.mate_type==MateKind::PlaneAngle) {
            equation.angle_axis=angular_orientation_axis(document,&component,row,equation.target_direction,{&reference_scene.original_references});
            if(row.flip)equation.target_direction=scaled(equation.target_direction,-1);
            // Only the rigid orientation is periodic. Keep authored turns and
            // limits untouched; the solver consumes their equivalent principal angle.
            equation.value=std::remainder(row.offset,360.)*std::numbers::pi/180.0;
        } else if(row.mate_type!=MateKind::PointCoincident && row.mate_type!=MateKind::Tangent) {
            // Flip is an absolute orientation choice, independent of the last
            // preview pose: off aligns directions, on makes them opposite.
            // Choosing the nearest branch here would make toggling back a no-op.
            equation.direction=scaled(equation.direction,row.flip?-1.0:1.0);
        }
        system.scale=std::max(system.scale,length(equation.point));
        system.constraints.push_back(equation);
    }
    return system;
}
std::vector<double> placement_residuals(const PlacementSystem& system,const PlacementPose& pose,bool angles=true,bool bounded=true) {
    std::vector<double> values;
    const auto vector=[&](Vec3 v){values.insert(values.end(),{v.x,v.y,v.z});};
    for(const auto& equation:system.constraints) {
        if(!angles && equation.kind==MateKind::PlaneAngle)continue;
        const auto direction=multiply(pose.rotation,equation.direction);
        const auto delta=subtract(add(pose.position,multiply(pose.rotation,equation.point)),equation.target_point);
        if(equation.contact_error)vector(scaled(equation.contact_error(pose,delta,bounded),1/system.scale));
        else if(equation.kind==MateKind::PointCoincident) vector(scaled(delta,1/system.scale));
        else if(equation.kind==MateKind::Tangent) {
            values.push_back(((equation.moving_plane?-dot(delta,direction):dot(delta,equation.target_direction))-equation.value)/system.scale);
            if(equation.cylinder_contact)values.push_back(dot(direction,equation.target_direction));
        }
        else if(equation.kind==MateKind::PlaneAngle) {
            if(std::abs(equation.value)<1e-10 || std::numbers::pi-std::abs(equation.value)<1e-10)
                vector(subtract(direction,scaled(equation.target_direction,std::abs(equation.value)<1e-10?1.0:-1.0)));
            else values.push_back(std::remainder(signed_plane_angle(equation.target_direction,direction,equation.angle_axis)-equation.value,2*std::numbers::pi));
        } else {
            vector(subtract(direction,equation.target_direction));
            if(equation.kind==MateKind::AxisCoincident)
                vector(scaled(subtract(delta,scaled(equation.target_direction,dot(delta,equation.target_direction))),1/system.scale));
            else values.push_back((dot(delta,equation.target_direction)-equation.value)/system.scale);
        }
    }
    return values;
}
Jacobian placement_jacobian(const PlacementSystem& system,const PlacementPose& pose,bool angles=true,bool bounded=true) {
    Jacobian result(placement_residuals(system,pose,angles,bounded).size());
    constexpr double step=1e-6;
    for(int column=0;column<6;++column) {
        Motion motion{};motion[column]=1;
        const auto plus=placement_residuals(system,step_pose(pose,motion,step,system.scale),angles,bounded);
        const auto minus=placement_residuals(system,step_pose(pose,motion,-step,system.scale),angles,bounded);
        for(std::size_t row=0;row<result.size();++row)result[row][column]=(plus[row]-minus[row])/(2*step);
    }
    return result;
}
double motion_dot(const Motion& a,const Motion& b) {
    double result{};for(int i=0;i<6;++i)result+=a[i]*b[i];return result;
}
std::vector<Motion> nullspace(const Jacobian& jacobian) {
    std::vector<Motion> rows,basis;
    const auto project=[](Motion& value,const std::vector<Motion>& orthogonal) {
        for(int pass=0;pass<2;++pass)for(const auto& axis:orthogonal) {
            const double coefficient=motion_dot(value,axis);
            for(int i=0;i<6;++i)value[i]-=coefficient*axis[i];
        }
    };
    for(auto row:jacobian) {
        project(row,rows);const double norm=std::sqrt(motion_dot(row,row));
        if(norm>1e-7){for(auto& x:row)x/=norm;rows.push_back(row);}
    }
    for(int i=0;i<6;++i) {
        Motion value{};value[i]=1;project(value,rows);project(value,basis);
        const double norm=std::sqrt(motion_dot(value,value));
        if(norm>1e-7){for(auto& x:value)x/=norm;basis.push_back(value);}
    }
    return basis;
}
Motion damped_step(const Jacobian& jacobian,const std::vector<double>& residual,double damping) {
    std::array<std::array<double,7>,6> normal{};
    for(std::size_t row=0;row<jacobian.size();++row)for(int i=0;i<6;++i) {
        for(int j=0;j<6;++j)normal[i][j]+=jacobian[row][i]*jacobian[row][j];
        normal[i][6]-=jacobian[row][i]*residual[row];
    }
    for(int i=0;i<6;++i)normal[i][i]+=damping;
    for(int i=0;i<6;++i) {
        int pivot=i;for(int row=i+1;row<6;++row)if(std::abs(normal[row][i])>std::abs(normal[pivot][i]))pivot=row;
        std::swap(normal[i],normal[pivot]);const double divisor=normal[i][i];
        for(int j=i;j<7;++j)normal[i][j]/=divisor;
        for(int row=0;row<6;++row)if(row!=i) {
            const double factor=normal[row][i];for(int j=i;j<7;++j)normal[row][j]-=factor*normal[i][j];
        }
    }
    Motion result{};for(int i=0;i<6;++i)result[i]=normal[i][6];return result;
}
ComponentPlacement solve_placement(const PlacementSystem& system,const PartOccurrence& component) {
    if(system.constraints.empty() || system.unresolved_contact)return component.placement;
    auto pose=placement_pose(component.placement);
    const auto cost=[](const std::vector<double>& residual){double sum{};for(double x:residual)sum+=x*x;return sum;};
    bool changed=false;
    // A single point contact does not prescribe orientation. Apply its
    // minimum translation and leave all three angular coordinates intact.
    if(system.constraints.size()==1 && system.constraints.front().contact_error) {
        const auto& eq=system.constraints.front();
        const auto delta=subtract(add(pose.position,multiply(pose.rotation,eq.point)),eq.target_point);
        const auto correction=eq.contact_error(pose,delta,true);
        if(length(correction)>1.e-9) {
            pose.position=subtract(pose.position,correction);
            changed=true;
        }
    }
    double damping=1e-6;
    for(int iteration=0;iteration<100;++iteration) {
        const auto residual=placement_residuals(system,pose);
        if(std::ranges::all_of(residual,[](double x){return std::abs(x)<1e-10;})) {
            if(!changed)return component.placement;
            ComponentPlacement result{pose.position.x,pose.position.y,pose.position.z};
            set_placement_rotation(result,pose.rotation);return result;
        }
        const double current_cost=cost(residual);
        const auto jacobian=placement_jacobian(system,pose);
        bool accepted=false;
        for(int attempt=0;attempt<10 && !accepted;++attempt) {
            auto step=damped_step(jacobian,residual,damping);
            const double rotation=std::hypot(step[3],step[4],step[5]);
            if(rotation>0.5)for(auto& x:step)x*=0.5/rotation;
            auto next=step_pose(pose,step,1,system.scale);
            if(cost(placement_residuals(system,next))<current_cost-std::max(1e-25,current_cost*1e-12)) {
                pose=next;damping=std::max(1e-12,damping*0.1);accepted=true;
            } else damping=std::min(1e6,damping*10);
        }
        if(!accepted) {
            // Parallel planes have no preferred angular departure direction.
            // First explore the freedoms left by the other rows, including
            // the coupled translation of a hinge whose axis is off the origin.
            auto directions=nullspace(placement_jacobian(system,pose,false));
            for(int i=3;i<6;++i){Motion direction{};direction[i]=1;directions.push_back(direction);}
            double best_cost=current_cost;
            auto best=pose;
            for(const auto& direction:directions) {
                const double angular=std::hypot(direction[3],direction[4],direction[5]);
                if(angular<1e-8)continue;
                for(double angle:{-0.5,-0.15,0.15,0.5}) {
                    const auto next=step_pose(pose,direction,angle/angular,system.scale);
                    const double score=cost(placement_residuals(system,next));
                    if(score<best_cost-1e-14){best_cost=score;best=next;accepted=true;}
                    // At an antiparallel normal, rotation about the global
                    // origin can worsen a coincident point enough to hide the
                    // angular improvement. Also explore around each authored
                    // point contact, accepting only a lower full-system cost.
                    for(const auto& equation:system.constraints)if(equation.kind==MateKind::PointCoincident && !equation.contact_error) {
                        auto pivoted=next;
                        pivoted.position=subtract(equation.target_point,multiply(next.rotation,equation.point));
                        const double pivot_cost=cost(placement_residuals(system,pivoted));
                        if(pivot_cost<best_cost-1e-14){best_cost=pivot_cost;best=pivoted;accepted=true;}
                    }
                }
            }
            if(accepted){pose=best;damping=1e-6;}else break;
        }
        changed=true;
    }
    throw std::runtime_error("Nelze současně splnit vazby komponenty „"+component.name+"“. Zkontrolujte úhel a ostatní reference.");
}

}  // namespace


// The closing link owns two coaxial mates. The two paths from it to the
// ground form an undirected loop, but keep the placement graph acyclic.
ClosureResult close_planar_four_bar(AssemblyDocument& doc,const std::string& id,bool other) {
    constexpr auto skip=ClosureResult::NotApplicable;
    auto* link=doc.find_occurrence(id);
    const auto usable=[](const PartOccurrence* c) {
        return c&&!c->suppressed&&!c->source_missing&&c->source_kind==ComponentSourceKind::Part;
    };
    const auto unlocked=[](const PartOccurrence& c) {
        return !c.grounded&&std::ranges::none_of(c.value_locks,[](const auto& k){return k.starts_with("placement:");});
    };
    if(!usable(link)||!unlocked(*link))return skip;
    const auto axes=[](const PartOccurrence& c) {
        std::vector<std::size_t> indices;
        for(std::size_t i=0;i<c.placement_references.size();++i) {
            const auto& row=c.placement_references[i];
            if(row.mate_type==MateKind::PlaneCoincident)continue;
            if(row.mate_type!=MateKind::AxisCoincident||row.offset!=0||row.lower_limit||row.upper_limit||
                row.component_reference.instance_path.occurrence_ids.size()!=1||
                row.target_reference.instance_path.occurrence_ids.size()!=1)return std::vector<std::size_t>{};
            indices.push_back(i);
        }
        return indices;
    };
    const auto pins=axes(*link);
    if(pins.size()!=2)return skip;
    const auto partner=[&](const PartOccurrence& c,std::size_t i) {
        return doc.find_occurrence(c.placement_references[i].target_reference.instance_path.occurrence_ids.front());
    };
    // Two limbs with one pivot each, or one limb with two successive pivots
    // and a direct frame pivot. Preserve the first limb whenever possible.
    std::array<std::vector<PartOccurrence*>,2> paths;
    for(unsigned i=0;i<2;++i) {
        auto* current=partner(*link,pins[i]);
        for(;;) {
            if(!usable(current)||current==link||!current->placement_valid||paths[i].size()>=3)return skip;
            paths[i].push_back(current);
            if(current->grounded)break;
            const auto pivot=axes(*current);
            if(pivot.size()!=1)return skip;
            current=partner(*current,pivot.front());
        }
    }
    if(paths[0].size()+paths[1].size()!=4||paths[0].back()!=paths[1].back()||
            paths[0].front()==paths[1].front())return skip;
    const unsigned j=paths[1].size()>=paths[0].size()?1:0;
    auto* swing=paths[j].front();
    if(!unlocked(*swing))return skip;
    const auto joint=axes(*swing).front();
    const auto arm=make_placement_system(doc,*swing);
    const auto bar=make_placement_system(doc,*link);
    if(arm.unresolved_contact||bar.unresolved_contact||
            arm.constraints.size()!=swing->placement_references.size()||
            bar.constraints.size()!=link->placement_references.size())return skip;
    const auto& hinge=arm.constraints[joint];
    const auto& fixed=bar.constraints[pins[1-j]];
    const auto& free=bar.constraints[pins[j]];
    const auto n=hinge.target_direction;
    const auto planar=[&](Vec3 v){return subtract(v,scaled(n,dot(v,n)));};
    const auto axial=[&](const PlacementSystem& sys) {
        return std::ranges::all_of(sys.constraints,[&](const auto& eq){
            return length(cross(n,eq.target_direction))<1e-10;
        });
    };
    if(!axial(arm)||!axial(bar)||std::abs(length(n)-1)>1e-10)return skip;
    const auto valid=[](const PlacementSystem& sys,const PlacementPose& pose) {
        return std::ranges::all_of(placement_residuals(sys,pose),[](double x){return std::isfinite(x)&&std::abs(x)<1e-10;});
    };
    const auto arm_start=placement_pose(swing->placement);
    if(!valid(arm,arm_start))return skip;
    auto open=bar;
    open.constraints.erase(open.constraints.begin()+pins[j]);
    const auto seed=placement_pose(solve_placement(open,*link));
    if(length(subtract(multiply(seed.rotation,free.direction),free.target_direction))>1e-9)return skip;
    const auto seed_tip=add(seed.position,multiply(seed.rotation,free.point));
    const auto u=planar(subtract(seed_tip,fixed.target_point));
    const auto v=planar(subtract(free.target_point,hinge.target_point));
    const auto baseline=planar(subtract(hinge.target_point,fixed.target_point));
    const double r=length(u),s=length(v),d=length(baseline);
    if(std::min({r,s,d})<1e-8)return skip;
    if(d>r+s+1e-9||d<std::abs(r-s)-1e-9)
        throw std::runtime_error("The linkage cannot close at the current crank angle.");
    const auto x=scaled(baseline,1/d);
    const double a=((r-s)*(r+s)+d*d)/(2*d);
    const double h=std::sqrt(std::max(0.,(r-a)*(r+a)));
    const auto y=cross(n,x);
    const auto turn=[&](Vec3 from,Vec3 to){return std::atan2(dot(n,cross(from,to)),dot(from,to));};
    const auto angle_pair=[&](double sign) {
        const auto tip=add(scaled(x,a),scaled(y,sign*h));
        return std::array{turn(u,tip),turn(v,subtract(tip,baseline))};
    };
    auto angles=angle_pair(1);const auto second=angle_pair(-1);
    // The link pose is also the branch seed at confirmation. Use rotation
    // of the follower only to break ties when the seed is on the baseline.
    const auto cost=[](auto p){return std::pair{std::abs(p[0]),std::abs(p[1])};};
    if((cost(second)<cost(angles))!=other)angles=second;
    const auto rotate=[&](PlacementPose start,Vec3 pivot,double angle) {
        const auto local=unrotate(start.rotation,subtract(pivot,start.position));
        auto pose=step_pose(start,{0,0,0,n.x,n.y,n.z},angle,1.);
        pose.position=subtract(pivot,multiply(pose.rotation,local));
        ComponentPlacement p{pose.position.x,pose.position.y,pose.position.z};
        set_placement_rotation(p,pose.rotation);
        return p;
    };
    // Re-resolve the real references including Flip and seating offsets.
    // Nothing is published until both candidates satisfy every original row.
    const auto next_arm=rotate(arm_start,hinge.target_point,angles[1]);
    const auto next_link=rotate(seed,fixed.target_point,angles[0]);
    auto test=doc;
    test.find_occurrence(swing->occurrence_id)->placement=next_arm;
    test.find_occurrence(id)->placement=next_link;
    for(const auto* occurrence:{swing,link}) {
        const auto& c=*test.find_occurrence(occurrence->occurrence_id);
        const auto sys=make_placement_system(test,c);
        if(sys.unresolved_contact||!valid(sys,placement_pose(c.placement)))return skip;
    }
    swing->placement=next_arm;link->placement=next_link;
    return h>1e-8?ClosureResult::Two:ClosureResult::Single;
}

InstancePath InstancePath::child(const std::string& occurrence_id) const {
    if (occurrence_id.empty()) {
        throw std::invalid_argument("Occurrence ID must not be empty");
    }
    auto result = *this;
    result.occurrence_ids.push_back(occurrence_id);
    return result;
}

ComponentPlacement rotate_gear(const ComponentPlacement& source,
                               const document::NativePitchCircle& circle,double degrees) {
    if(degrees==0)return source;
    const auto start=placement_pose(source);
    const auto local=unrotate(start.rotation,subtract(circle.center,start.position));
    const auto n=circle.axis;
    const auto spin=step_pose(start,{0,0,0,n.x,n.y,n.z},degrees*std::numbers::pi/180.,1.);
    const auto pivot=subtract(circle.center,multiply(spin.rotation,local));
    ComponentPlacement value{pivot.x,pivot.y,pivot.z};
    set_placement_rotation(value,spin.rotation);
    return value;
}

std::optional<InstancePath> InstancePath::parent() const {
    if (occurrence_ids.size() < 2) return std::nullopt;
    InstancePath result = *this;
    result.occurrence_ids.pop_back();
    return result;
}

std::string InstancePath::encoded() const {
    std::string result;
    for (const auto& id : occurrence_ids) {
        result += std::to_string(id.size()) + ":" + id;
    }
    return result;
}

InstancePath InstancePath::decode(const std::string& encoded) {
    InstancePath result;
    std::size_t cursor = 0;
    while (cursor < encoded.size()) {
        const auto separator = encoded.find(':', cursor);
        if (separator == std::string::npos || separator == cursor) {
            throw std::invalid_argument("Instance path length is invalid");
        }
        std::size_t parsed = 0;
        unsigned long long length = 0;
        try {
            length = std::stoull(encoded.substr(cursor, separator - cursor), &parsed);
        } catch (const std::exception&) {
            throw std::invalid_argument("Instance path length is invalid");
        }
        if (parsed != separator - cursor || length == 0 ||
            length > encoded.size() - separator - 1) {
            throw std::invalid_argument("Instance path segment is invalid");
        }
        cursor = separator + 1;
        result.occurrence_ids.push_back(encoded.substr(cursor, length));
        cursor += static_cast<std::size_t>(length);
    }
    return result;
}

AssemblyDocument AssemblyDocument::create_default() {
    AssemblyDocument document;
    document.document_id = make_id();
    return document;
}

namespace {
// Assembly packets retain analytic surfaces in the referenced leaf's frame,
// while triangle samples already include the nested placements. The kernel
// transforms a whole copy in one packet frame. Convert analytic data at this
// explicit calculation boundary, then restore its persisted leaf-frame contract.
void copy_surface_frames(kernel::ViewerMesh& mesh,const std::vector<OccurrenceSnapshot>& roots,bool to_packet,bool adjacent_faces=false) {
    std::map<std::string,std::vector<ComponentPlacement>> paths;
    const auto chain=[&](const std::string& encoded)->const std::vector<ComponentPlacement>& {
        auto [entry,inserted]=paths.try_emplace(encoded);if(!inserted||encoded.empty())return entry->second;
        const auto path=InstancePath::decode(encoded);const auto* siblings=&roots;
        for(const auto& id:path.occurrence_ids) {
            const auto found=std::ranges::find(*siblings,id,&OccurrenceSnapshot::occurrence_id);
            if(found==siblings->end())throw std::runtime_error("Calculated copy surface has no exact source occurrence.");
            entry->second.push_back(found->placement);siblings=&found->children;
        }
        return entry->second;
    };
    // transform_records visits stable packet records in place. Only support
    // pointers change, so the three identity strings outlive these lookups.
    using Identity=std::tuple<std::string_view,std::string_view,std::string_view>;
    struct IdentityHash {
        std::size_t operator()(const Identity& key) const {
            auto result=std::hash<std::string_view>{}(std::get<0>(key));
            for(const auto value:{std::get<1>(key),std::get<2>(key)})
                result^=std::hash<std::string_view>{}(value)+0x9e3779b9+(result<<6)+(result>>2);
            return result;
        }
    };
    std::unordered_map<Identity,std::shared_ptr<const kernel::SurfaceGeometry>,IdentityHash> transformed,contours;
    std::map<std::string,kernel::ExactSurfaceTransformCache> exact_surfaces;
    const auto face=[&](kernel::FaceReference& reference) {
        if(reference.exact_surface) {
            const auto& placements=chain(reference.instance_path);
            exact_surfaces[reference.instance_path].apply(reference.exact_surface,
                [&](kernel::Vec3 point) {
                    if(to_packet)for(auto p=placements.rbegin();p!=placements.rend();++p)point=transform_point(point,*p);
                    else for(const auto& p:placements)point=unrotate(placement_rotation(p),subtract(point,{p.x,p.y,p.z}));
                    return point;
                },[&](kernel::Vec3 vector) {
                    if(to_packet)for(auto p=placements.rbegin();p!=placements.rend();++p)vector=transform_direction(vector,*p);
                    else for(const auto& p:placements)vector=unrotate(placement_rotation(p),vector);
                    return vector;
                });
        }
        if(reference.contour_surface) {
            const auto& placements=chain(reference.instance_path);
            if(!placements.empty()) {
                auto [entry,inserted]=contours.try_emplace(Identity{reference.owner_id,reference.semantic_key,reference.instance_path});
                if(inserted) {
                    auto surface=*reference.contour_surface;
                    if(to_packet)for(auto p=placements.rbegin();p!=placements.rend();++p) {
                        surface.origin=transform_point(surface.origin,*p);surface.axis=transform_direction(surface.axis,*p);surface.radial=transform_direction(surface.radial,*p);
                    }else for(const auto& p:placements) {
                        const auto rotation=placement_rotation(p);surface.origin=unrotate(rotation,subtract(surface.origin,{p.x,p.y,p.z}));
                        surface.axis=unrotate(rotation,surface.axis);surface.radial=unrotate(rotation,surface.radial);
                    }
                    entry->second=std::make_shared<const kernel::SurfaceGeometry>(std::move(surface));
                }
                reference.contour_surface=entry->second;
            }
        }
        if(!reference.surface)return;
        const auto& placements=chain(reference.instance_path);if(placements.empty())return;
        auto [entry,inserted]=transformed.try_emplace(Identity{reference.owner_id,reference.semantic_key,reference.instance_path});
        if(inserted) {
            auto surface=*reference.surface;
            if(to_packet)for(auto p=placements.rbegin();p!=placements.rend();++p) {
                surface.origin=transform_point(surface.origin,*p);
                surface.axis=transform_direction(surface.axis,*p);surface.radial=transform_direction(surface.radial,*p);
            }else for(const auto& p:placements) {
                const auto rotation=placement_rotation(p);
                surface.origin=unrotate(rotation,subtract(surface.origin,{p.x,p.y,p.z}));
                surface.axis=unrotate(rotation,surface.axis);surface.radial=unrotate(rotation,surface.radial);
            }
            entry->second=std::make_shared<const kernel::SurfaceGeometry>(std::move(surface));
        }
        reference.surface=entry->second;
    };
    // Consecutive triangle tags usually share one exact authored face. Reuse
    // only its three transformed supports, leaving all per-tag metadata intact.
    // Source pointers participate in the key: equal topology labels alone do
    // not prove that the supporting geometry is unchanged.
    const kernel::FaceReference* previous_result=nullptr;
    std::shared_ptr<const kernel::SurfaceGeometry> previous_surface,previous_contour;
    std::shared_ptr<const kernel::ExactSurfaceGeometry> previous_exact;
    const auto repeated_face=[&](kernel::FaceReference& reference) {
        if(previous_result && reference.surface==previous_surface &&
                reference.contour_surface==previous_contour && reference.exact_surface==previous_exact &&
                reference.owner_id==previous_result->owner_id &&
                reference.semantic_key==previous_result->semantic_key &&
                reference.instance_path==previous_result->instance_path) {
            reference.surface=previous_result->surface;
            reference.contour_surface=previous_result->contour_surface;
            reference.exact_surface=previous_result->exact_surface;
            return;
        }
        previous_surface=reference.surface;
        previous_contour=reference.contour_surface;
        previous_exact=reference.exact_surface;
        face(reference);
        previous_result=&reference;
    };
    mesh.triangle_references.transform_records(repeated_face);
    if(adjacent_faces)for(auto& edge:mesh.edges)edge.edge_treatment_side_references.transform_records(repeated_face);
    // Display and original packets may have distinct material-side metadata.
    transformed.clear();contours.clear();previous_result=nullptr;
    mesh.original_references.triangle_references.transform_records(repeated_face);
    if(adjacent_faces)for(auto& edge:mesh.original_references.edges)edge.edge_treatment_side_references.transform_records(repeated_face);
}
}

void prepare_drawing_scene(const AssemblyDocument& document,kernel::ViewerMesh& mesh) {
    std::erase_if(mesh.dimensions,[](const auto& dimension){return dimension.rotation_handle;});
    copy_surface_frames(mesh,document.occurrence_snapshot(),true,true);
}

kernel::ViewerMesh AssemblyDocument::build_drawing_scene() const {
    auto mesh=build_scene();
    prepare_drawing_scene(*this,mesh);
    return mesh;
}

void validate_scene_input(const AssemblyDocument& document) {
    detail::validate_serialization_scene(document);
}

kernel::ViewerReferenceGeometry scene_reference_geometry(
        const AssemblyDocument& document,kernel::ViewerReferenceGeometry geometry) {
    kernel::ViewerMesh mesh;mesh.original_references=std::move(geometry);
    copy_surface_frames(mesh,document.occurrence_snapshot(),true,true);
    return std::move(mesh.original_references);
}

kernel::BodyResult calculate_component_body(
    const PartOccurrence& occurrence, const kernel::GeometryKernel& kernel) {
    if (is_skeleton(occurrence)) throw std::runtime_error("Skeleton cannot be used in Assembly body operations.");
    const auto calculate = [&](const auto& self, const kernel::BodySnapshot& source,
            const std::vector<OccurrenceSnapshot>& children, std::size_t depth) -> kernel::BodyResult {
        if (depth > 256) throw std::runtime_error("Assembly calculation nesting is too deep");
        if (!source->kernel_shape.empty() || children.empty()) return source;
        std::vector<kernel::PlacedBody> bodies;
        for (const auto& child : children) {
            if (is_skeleton(child) || !child.visible || child.manually_suppressed || child.dependency_suppressed) continue;
            const auto found=source->body_outputs.find(child.occurrence_id);
            if (found==source->body_outputs.end())
                throw std::runtime_error("Assembly calculation is missing a child revision");
            auto body=self(self,found->second,child.children,depth+1);
            if (body.kernel_shape.empty()) continue;
            const auto& p=child.placement;
            bodies.push_back({std::move(body),{p.x,p.y,p.z},
                {p.rotation_x,p.rotation_y,p.rotation_z}});
        }
        for(const auto& [id,body]:source->body_outputs)if(id.starts_with("weld:"))
            bodies.push_back({body.get(),{},{}});
        auto result=bodies.empty()?kernel::BodyResult{}:kernel.compound_bodies(bodies);
        result.mesh = source->mesh;
        result.body_outputs = source->body_outputs;
        std::vector<std::string> excluded;
        const auto collect = [&](const auto& visit, const auto& rows, const InstancePath& parent) -> void {
            for (const auto& row : rows) {
                const auto path = parent.child(row.occurrence_id);
                if (is_skeleton(row)) excluded.push_back(path.encoded());
                else visit(visit, row.children, path);
            }
        };
        collect(collect, children, {});
        const auto hidden = [&](const auto& reference) {
            return std::ranges::any_of(excluded, [&](const auto& path) { return reference.instance_path.starts_with(path); });
        };
        if (!excluded.empty()) {
            const auto filter = [&](auto& geometry) {
                std::vector<std::uint32_t> triangles;
                std::vector<kernel::FaceReference> references;
                for (std::size_t i=0; i<geometry.triangles.size()/3; ++i) {
                    const auto reference = i<geometry.triangle_references.size() ? geometry.triangle_references[i] : kernel::FaceReference{};
                    if (hidden(reference)) continue;
                    references.push_back(reference);
                    triangles.insert(triangles.end(), geometry.triangles.begin()+3*i, geometry.triangles.begin()+3*i+3);
                }
                std::vector<kernel::Vec3> vertices;
                std::map<std::uint32_t,std::uint32_t> indices;
                for (auto& index : triangles) {
                    auto [it, inserted] = indices.emplace(index, static_cast<std::uint32_t>(vertices.size()));
                    if (inserted) vertices.push_back(geometry.vertices.at(index));
                    index=it->second;
                }
                geometry.vertices=std::move(vertices); geometry.triangles=std::move(triangles);
                geometry.triangle_references=std::move(references);
                std::erase_if(geometry.edges,[&](const auto& value){return hidden(value.reference);});
                std::erase_if(geometry.points,[&](const auto& value){return hidden(value.reference);});
                std::erase_if(geometry.axes,[&](const auto& value){return hidden(value.reference);});
            };
            filter(result.mesh); filter(result.mesh.original_references);
            std::erase_if(result.mesh.dimensions,[&](const auto& value){return hidden(value.reference);});
            std::erase_if(result.mesh.constraint_markers,[&](const auto& value){return hidden(value.reference);});
            for (const auto& child : children) if (is_skeleton(child)) result.body_outputs.erase(child.occurrence_id);
        }
        return result;
    };
    return calculate(calculate,occurrence.calculated_source,occurrence.nested_snapshot,0);
}

PartOccurrence AssemblyDocument::create_part_occurrence(
    std::string name,
    std::string source_document_id,
    std::filesystem::path source_path,
    zima::kernel::BodySnapshot calculated_source) {
    if (name.empty() || source_document_id.empty()) {
        throw std::invalid_argument("Part occurrence name and source ID are required");
    }
    return {
        make_id(), std::move(name), std::move(source_document_id),
        std::move(source_path), ComponentSourceKind::Part, {}, false, false, true,
        std::move(calculated_source), {},
    };
}

PartOccurrence AssemblyDocument::create_assembly_occurrence(
    std::string name,
    std::string source_document_id,
    std::filesystem::path source_path,
    const AssemblyDocument& calculated_document, std::string source_fingerprint, bool defer_scene) {
    auto occurrence = create_part_occurrence(
        std::move(name), std::move(source_document_id), std::move(source_path), {});
    occurrence.source_kind = ComponentSourceKind::Assembly;
    zima::kernel::BodyResult snapshot;
    snapshot.source_fingerprint=std::move(source_fingerprint);
    if(defer_scene)detail::validate_serialization_scene(calculated_document);
    else snapshot.mesh = calculated_document.build_scene();
    kernel::ViewerMeshTopology topology;
    kernel::ViewerMesh local;
    if(defer_scene) {
        local=calculated_document.origin_viewer_mesh();
        append_viewer_mesh(local,calculated_document.construction_viewer_mesh());
        topology=kernel::viewer_mesh_topology(local);
    }
    const auto suppressed=calculated_document.effectively_suppressed_occurrences();
    for(const auto& child:calculated_document.components) {
        snapshot.body_outputs.emplace(child.occurrence_id,child.calculated_source);
        if(defer_scene&&child.visible&&!suppressed.contains(child.occurrence_id)) {
            topology.append(child.calculated_source.scene_topology());
            if(child.source_kind==ComponentSourceKind::Part)
                topology.append(kernel::viewer_mesh_topology(document::PartDocument{}.origin_viewer_mesh()));
        }
        if (!is_skeleton(child) && child.visible && !suppressed.contains(child.occurrence_id)) {
            const auto& data=child.calculated_source.scene_independent_data();
            snapshot.volume += data.volume;
            snapshot.surface_area += data.surface_area;
            snapshot.invalid_imported_geometry=snapshot.invalid_imported_geometry||data.invalid_imported_geometry;
            snapshot.calculation_errors.insert(data.calculation_errors.begin(),data.calculation_errors.end());
            snapshot.physical_properties_current=snapshot.physical_properties_current&&data.physical_properties_current;
            snapshot.solid_present=snapshot.solid_present||data.has_solid();
        }
    }
    for(const auto& weld:calculated_document.welds)if(!weld.suppressed) {
        if(weld.definition.is_spot()||weld.interface_only)continue;
        if(!weld.solid){snapshot.physical_properties_current=false;continue;}
        const auto& body=weld.solid->get();
        snapshot.volume+=body.volume;snapshot.surface_area+=body.surface_area;
        snapshot.solid_present=true;
        snapshot.body_outputs.emplace(weld_output_key(weld),*weld.solid);
        if(defer_scene)topology.append(weld.solid->scene_topology());
    }
    occurrence.calculated_source = defer_scene
        ? kernel::BodySnapshot::composed_scene(std::move(snapshot),
            [calculated_document]{return calculated_document.build_scene();},topology,std::move(local.original_references))
        : kernel::BodySnapshot{std::move(snapshot)};
    occurrence.nested_snapshot = calculated_document.occurrence_snapshot();
    occurrence.source_name = calculated_document.name;
    return occurrence;
}

std::vector<OccurrenceSnapshot> AssemblyDocument::occurrence_snapshot() const {
    const auto effectively_suppressed = effectively_suppressed_occurrences();
    std::vector<OccurrenceSnapshot> result;
    result.reserve(components.size());
    for (const auto& component : components) {
        result.push_back({
            component.occurrence_id, component.derived_copy || component.source_path.empty() ? component.name : document::path_to_utf8(component.source_path.filename()), component.source_document_id,
            component.source_kind, component.suppressed,
            !component.suppressed &&
                effectively_suppressed.contains(component.occurrence_id),
            component.visible, component.grounded, component.placement,
            component.nested_snapshot,component.derived_copy ?
                document::primary_derived_copy_source(*component.derived_copy) :
                std::string{},component.derived_copy&&component.derived_copy->pattern.has_value(),component.source_missing,component.source_name,component.placement_valid,
                component.calculated_source.scene_independent_data().invalid_imported_geometry,
                component.density_kg_mm3,component.nested_mass_kg,component.mass_volume_mm3});
    }
    return result;
}

const PartOccurrence* AssemblyDocument::find_occurrence(
    const std::string& occurrence_id) const {
    const auto found = std::find_if(components.begin(), components.end(),
        [&](const PartOccurrence& occurrence) {
            return occurrence.occurrence_id == occurrence_id;
        });
    return found == components.end() ? nullptr : &*found;
}

PartOccurrence* AssemblyDocument::find_occurrence(const std::string& occurrence_id) {
    return const_cast<PartOccurrence*>(std::as_const(*this).find_occurrence(occurrence_id));
}

AssemblyCut* AssemblyDocument::find_cut(const std::string& container_id) {
    const auto found = std::find_if(cuts.begin(), cuts.end(), [&](const auto& cut) {
        return cut.definition.id == container_id;
    });
    return found == cuts.end() ? nullptr : &*found;
}

const AssemblyCut* AssemblyDocument::find_cut(
    const std::string& container_id) const {
    const auto found = std::find_if(cuts.begin(), cuts.end(), [&](const auto& cut) {
        return cut.definition.id == container_id;
    });
    return found == cuts.end() ? nullptr : &*found;
}

zima::document::ConstructionObject AssemblyDocument::create_construction(
    zima::document::ConstructionKind kind) {
    return zima::document::PartDocument::create_construction(kind);
}

zima::document::ConstructionObject* AssemblyDocument::find_construction(
    const std::string& id) {
    for (auto& object : constructions) {
        if (object.id == id) return &object;
        const auto child = std::find_if(object.curve_points.begin(),
            object.curve_points.end(),
            [&](const auto& point) { return point.id == id; });
        if (child != object.curve_points.end()) return &*child;
    }
    return nullptr;
}

const zima::document::ConstructionObject* AssemblyDocument::find_construction(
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

zima::document::PartDocument AssemblyDocument::feature_document() const {
    document::PartDocument carrier;
    carrier.document_id=document_id;carrier.name=name;
    carrier.sketches=sketches;carrier.constructions=constructions;
    carrier.history=sketch_containers;
    for(const auto& feature:cuts)carrier.history.push_back(feature.definition);
    const auto order=complete_history_order();const auto cursor=effective_history_cursor();
    carrier.history_cursor=0;
    for(std::size_t i=0;i<order.size();++i)if(order[i].kind!=HistoryKind::Component&&order[i].kind!=HistoryKind::Weld) {
        carrier.history_order.push_back({order[i].kind==HistoryKind::Construction?
            document::PartHistoryKind::Construction:order[i].kind==HistoryKind::Sketch?
            document::PartHistoryKind::Sketch:document::PartHistoryKind::Feature,order[i].id});
        if(i<cursor)++carrier.history_cursor;
    }
    carrier.user_parameters=user_parameters;carrier.user_parameter_order=user_parameter_order;
    carrier.user_parameter_labels=user_parameter_labels;carrier.user_parameter_values=user_parameter_values;
    carrier.relations=relations;carrier.document_units=document_units;carrier.document_precision=document_precision;
    carrier.dimension_identifiers=dimension_identifiers;carrier.dimension_layouts=dimension_layouts;
    return carrier;
}

zima::kernel::ViewerMesh AssemblyDocument::construction_viewer_mesh(
    const std::string& editing_object_id) const {
    auto carrier = feature_document();
    carrier.symbol_annotations = symbol_annotations;
    for(const auto& component:components)if(component.derived_copy&&component.visible) {
        document::ConstructionObject origin;
        origin.id=component.occurrence_id;origin.entity_id=origin.id+":entity";
        origin.container_origin=document::create_container_origin(origin.id);
        origin.kind=document::ConstructionKind::Point;origin.reference_valid=false;
        const auto& p=component.copy_placement;
        origin.origin={p.x,p.y,p.z};origin.rotation={p.rotation_x,p.rotation_y,p.rotation_z};
        carrier.constructions.push_back(std::move(origin));
    }
    auto result=carrier.construction_viewer_mesh(editing_object_id);
    kernel::ViewerMesh sketch_origins;
    sketch_origins.original_references=carrier.history_origin_reference_geometry_before({});
    append_viewer_mesh(result,sketch_origins);
    const auto order=complete_history_order();const auto cursor=effective_history_cursor();
    for(const auto& feature:cuts)if(is_reference_curve_feature(feature.definition)&&!feature.definition.suppressed) {
        const auto entry=std::ranges::find(order,feature.definition.id,&HistoryEntry::id);
        if(static_cast<std::size_t>(entry-order.begin())<cursor)
            append_viewer_mesh(result,feature.reference_result->mesh);
    }
    // The independently published annotation layer owns the same authored
    // frames as a full scene, including unresolved objects' last valid frames.
    result.annotation_frames=document::part_annotation_envelopes(carrier,result);
    result.annotation_frames.erase(kernel::ObjectEnvelopeKey{});
    return result;
}

zima::kernel::ViewerMesh AssemblyDocument::origin_viewer_mesh() const {
    auto carrier = zima::document::PartDocument::create_default();
    carrier.document_id = document_id;
    return carrier.origin_viewer_mesh();
}

zima::kernel::ViewerMesh AssemblyDocument::origin_viewer_mesh(
    double reference_scene_size) const {
    auto carrier = zima::document::PartDocument::create_default();
    carrier.document_id = document_id;
    return carrier.origin_viewer_mesh(reference_scene_size);
}

#include "selected_occurrence_references.inc"
#include "reference_instance_index.inc"

kernel::ViewerReferenceGeometry selected_scene_reference_geometry(const AssemblyDocument& source,
        const std::vector<document::ConstructionReference>& references) {
    return ReferenceInstanceIndex(source).select(references,true);
}

namespace {
kernel::ViewerMesh placement_reference_scene(const AssemblyDocument& document,
        const std::vector<ComponentPlacementReference>& references) {
    // Keep material-operation inputs on their complete established path. For
    // ordinary component mates, select the exact authored supports before the
    // same occurrence and leaf-surface transformations used by drawing scenes.
    // This is operation-local input preparation, not a second placement solver.
    detail::validate_serialization_scene(document);
    auto selected=document;
    // Reference resolution consumes authored geometry, never its manipulation
    // annotations. Retire only rows on this private geometry carrier; the caller
    // retains the complete equations. This also prevents handle queries from
    // recursively generating their own annotation scene.
    for(auto& component:selected.components)component.placement_references.clear();
    const auto scene=[&] {
        auto result=selected.build_drawing_scene();
        // A standalone layout sketch may not have any material result.
        // Resolve its authored entities in their own current sketch frame.
        for(const auto& sketch:document.sketches) {
            if(sketch.suppressed || !std::ranges::any_of(references,[&](const auto& r) {
                return r.target_reference.instance_path.occurrence_ids.empty() &&
                    r.target_reference.owner_id==sketch.id;
            }))continue;
            if(const auto* feature=document.find_sketch_container(sketch.owner_container_id);
                    feature && feature->suppressed)continue;
            auto geometry=sketch.placement_reference_geometry();
            const auto merge=[](auto& into,auto& from) {
                for(auto& value:from)if(!std::ranges::any_of(into,[&](const auto& other) {
                    return other.reference.instance_path.empty() &&
                        other.reference.owner_id==value.reference.owner_id &&
                        other.reference.semantic_key==value.reference.semantic_key;
                }))into.push_back(std::move(value));
            };
            merge(result.original_references.edges,geometry.edges);
            merge(result.original_references.points,geometry.points);
        }
        return result;
    };
    if(!document.cuts.empty())return scene();
    std::map<std::string,std::vector<document::ConstructionReference>> requested;
    const auto collect=[&](const MateReference& reference) {
        auto path=reference.instance_path;
        if(path.occurrence_ids.empty())return;
        const auto occurrence=path.occurrence_ids.front();
        path.occurrence_ids.erase(path.occurrence_ids.begin());
        requested[occurrence].push_back({path.encoded(),reference.owner_id,reference.semantic_key});
    };
    for(const auto& row:references) {
        collect(row.component_reference);collect(row.target_reference);
        // The signed angle can use the target's Body/container origin or the
        // source origin when no explicit hinge/seating reference determines it.
        auto source_id=document.document_id;
        if(!row.target_reference.instance_path.occurrence_ids.empty())
            if(const auto* source=document.find_occurrence(row.target_reference.instance_path.occurrence_ids.front()))
                source_id=source->source_document_id;
        for(const auto& owner:{row.target_reference.owner_id,source_id+":origin"})
            for(const auto* key:{"origin:axis:x","origin:axis:y","origin:axis:z"})
                collect({MateReferenceKind::Axis,row.target_reference.instance_path,owner,key});
    }
    for(auto& component:selected.components) {
        kernel::BodyResult input;
        if(const auto found=requested.find(component.occurrence_id);found!=requested.end())
            input.mesh.original_references=selected_occurrence_references(component,found->second);
        component.calculated_source=std::move(input);
    }
    return scene();
}
}

kernel::ViewerReferenceGeometry AssemblyDocument::render_placement_geometry() const {
    auto source=*this;
    const auto suppressed=source.effectively_suppressed_occurrences();
    for(auto& component:source.components)
        component.visible=!component.source_missing&&!suppressed.contains(component.occurrence_id);
    return source.build_drawing_scene().original_references;
}
void AssemblyDocument::resolve_render_objects() {
    if(std::ranges::none_of(renders,[](const auto& scene){return !scene.definition.objects.empty();}))return;
    const auto geometry=render_placement_geometry();
    const document::PlacementReferenceGeometryIndex index(geometry);
    for(auto& scene:renders)for(auto& object:scene.definition.objects) {
        auto resolved=object.placement;
        if(document::resolve_placement(resolved,index.select(resolved.references)))object.placement=std::move(resolved);
        else object.placement.reference_valid=false; // Retain the last exact frame for repair.
    }
}
void AssemblyDocument::resolve_constructions() {
    if(constructions.empty()&&sketch_containers.empty())return;
    auto carrier = zima::document::PartDocument::create_default();
    carrier.document_id = document_id;
    carrier.constructions = constructions;
    carrier.history = sketch_containers;
    for(const auto& sketch:sketches)
        if(find_sketch_container(sketch.owner_container_id))carrier.sketches.push_back(sketch);
    // The carrier itself publishes this document's exact Origin. Layouts
    // referring only to that Origin have no component geometry input at all.
    // Keep every other case on the complete established source path, including
    // external Sketch supports and nested Curve/Axis endpoint definitions.
    const auto own_origin=[&](const auto& reference) {
        return reference.instance_path.empty()&&reference.owner_id==document_id+":origin";
    };
    const bool own_origin_only=std::ranges::all_of(constructions,[&](const auto& object) {
        return object.curve_points.empty()&&
            !object.axis_ends[0].up_to&&!object.axis_ends[1].up_to&&
            std::ranges::all_of(object.references,own_origin);
    })&&std::ranges::all_of(sketch_containers,[&](const auto& feature) {
        return feature.feature_kind==document::FeatureKind::Sketch&&
            std::ranges::all_of(feature.placement.references,own_origin);
    })&&std::ranges::all_of(carrier.sketches,[](const auto& sketch) {
        return sketch.external_references.empty()&&sketch.plane_reference_owner_id.empty();
    });
    // The shared placement solver consumes exact supporting surfaces in the
    // same Assembly frame as the points/edges. Ordinary scene packets retain
    // leaf-local surfaces for mates; use the existing frame conversion here.
    if(own_origin_only)carrier.resolve_constructions();
    else {
        auto source_document = *this;
        source_document.constructions.clear();
        // Local constructions and standalone Sketch placement consume only
        // their authored supports, including nested Curve Point references.
        // Select them in each immutable component packet before using the
        // ordinary occurrence/frame transformation below. Do not copy or
        // transform unrelated material merely to solve a few reference rows.
        // External Sketch geometry and material operations retain their
        // complete input path until their additional dependencies are covered.
        const bool local_reference_only=cuts.empty()&&
            std::ranges::all_of(sketch_containers,[](const auto& feature) {
                return feature.feature_kind==document::FeatureKind::Sketch;
            })&&std::ranges::all_of(carrier.sketches,[](const auto& sketch) {
                return sketch.external_references.empty()&&sketch.plane_reference_owner_id.empty();
            });
        if(local_reference_only) {
            detail::validate_serialization_scene(source_document);
            std::map<std::string,std::vector<document::ConstructionReference>> requested;
            const auto collect=[&](auto reference) {
                if(reference.instance_path.empty())return;
                InstancePath path;
                try { path=InstancePath::decode(reference.instance_path); }
                catch(const std::invalid_argument&) { return; } // Missing identity, as in the full resolver.
                const auto occurrence=path.occurrence_ids.front();
                path.occurrence_ids.erase(path.occurrence_ids.begin());
                reference.instance_path=path.encoded();
                requested[occurrence].push_back(std::move(reference));
            };
            for(const auto& owner:sketch_containers)for(const auto& reference:owner.placement.references)collect(reference);
            const auto construction=[&](const auto& self,const document::ConstructionObject& object)->void {
                for(const auto& reference:object.references)collect(reference);
                for(const auto& end:object.axis_ends)if(end.up_to)collect(end.target);
                for(const auto& child:object.curve_points)self(self,child);
            };
            for(const auto& object:constructions)construction(construction,object);
            for(auto& component:source_document.components) {
                kernel::BodyResult selected;
                if(const auto found=requested.find(component.occurrence_id);found!=requested.end()) {
                    selected.mesh.original_references=selected_occurrence_references(component,found->second);
                }
                component.calculated_source=std::move(selected);
            }
        }
        // Retained failed curves are display/repair state, not valid supports.
        // The resolver preserves each dependent frame and marks its reference lost.
        for(auto& cut:source_document.cuts)
            if(is_reference_curve_feature(cut.definition)&&
                    !cut.reference_result.get().calculation_errors.empty())
                cut.reference_result=kernel::BodyResult{};
        carrier.resolve_constructions(source_document.build_drawing_scene().original_references);
    }
    constructions = std::move(carrier.constructions);
    sketch_containers = std::move(carrier.history);
    for(auto& sketch:carrier.sketches)
        *std::ranges::find(sketches,sketch.id,&sketcher::Sketch::id)=std::move(sketch);
    // Cut profiles and component placements keep their last calculated state.
}

ComponentDependency AssemblyDocument::create_dependency(
    std::string dependent_occurrence_id,
    std::string prerequisite_occurrence_id,
    ComponentDependencyKind kind) {
    if (dependent_occurrence_id.empty() || prerequisite_occurrence_id.empty()) {
        throw std::invalid_argument("Component dependency endpoints are required");
    }
    return {
        make_id(), std::move(dependent_occurrence_id),
        std::move(prerequisite_occurrence_id), kind};
}

void AssemblyDocument::add_dependency(ComponentDependency dependency) {
    if (dependency.dependency_id.empty() ||
        find_occurrence(dependency.dependent_occurrence_id) == nullptr ||
        find_occurrence(dependency.prerequisite_occurrence_id) == nullptr ||
        dependency.dependent_occurrence_id == dependency.prerequisite_occurrence_id) {
        throw std::invalid_argument("Component dependency identity is invalid");
    }
    if (std::any_of(dependencies.begin(), dependencies.end(), [&](const auto& existing) {
            return existing.dependency_id == dependency.dependency_id;
        })) {
        throw std::invalid_argument("Component dependency ID must be unique");
    }
    DependencyGraph graph;
    for (const auto& existing : dependencies) {
        graph.add_dependency(
            existing.dependent_occurrence_id,
            existing.prerequisite_occurrence_id);
    }
    graph.add_dependency(
        dependency.dependent_occurrence_id,
        dependency.prerequisite_occurrence_id);
    dependencies.push_back(std::move(dependency));
}

double AssemblyDocument::project_linear_drag_value(
    const zima::kernel::Vec3& axis_point,
    const zima::kernel::Vec3& axis_direction,
    const zima::kernel::Vec3& ray_origin,
    const zima::kernel::Vec3& ray_direction) {
    const double axis_length = length(axis_direction);
    const double ray_length = length(ray_direction);
    if (axis_length <= 1.0e-12 || ray_length <= 1.0e-12) {
        throw std::invalid_argument("Assembly drag direction is invalid");
    }
    const zima::kernel::Vec3 axis{axis_direction.x / axis_length,
        axis_direction.y / axis_length, axis_direction.z / axis_length};
    const zima::kernel::Vec3 ray{ray_direction.x / ray_length,
        ray_direction.y / ray_length, ray_direction.z / ray_length};
    const zima::kernel::Vec3 offset{axis_point.x - ray_origin.x,
        axis_point.y - ray_origin.y, axis_point.z - ray_origin.z};
    const double alignment = dot(axis, ray);
    const double axis_offset = dot(axis, offset);
    const double ray_offset = dot(ray, offset);
    const double denominator = 1.0 - alignment * alignment;
    return std::abs(denominator) > 1.0e-10
        ? (alignment * ray_offset - axis_offset) / denominator
        : -axis_offset;
}

double AssemblyDocument::project_angular_drag_value(
    const zima::kernel::Vec3& center,
    const zima::kernel::Vec3& reference_direction,
    const zima::kernel::Vec3& plane_normal,
    const zima::kernel::Vec3& ray_origin,
    const zima::kernel::Vec3& ray_direction) {
    if(length(reference_direction)<=1e-12 || length(plane_normal)<=1e-12 || length(ray_direction)<=1e-12)
        throw std::invalid_argument("Assembly angular drag direction is invalid");
    const auto normal=scaled(plane_normal,1/length(plane_normal));
    const double denominator=dot(normal,ray_direction);
    if(std::abs(denominator)<=1e-12*length(ray_direction))
        throw std::invalid_argument("Assembly angular drag ray is parallel to its plane");
    const double parameter=dot(normal,subtract(center,ray_origin))/denominator;
    const auto cursor=subtract(add(ray_origin,scaled(ray_direction,parameter)),center);
    if(length(cursor)<=1e-12)throw std::invalid_argument("Assembly angular drag cursor is undefined");
    return std::atan2(dot(normal,cross(reference_direction,cursor)),dot(reference_direction,cursor))*180/std::numbers::pi;
}

kernel::Vec3 PointSupport::error(kernel::Vec3 p,bool bounded) const {
    if(bounded&&project)return subtract(p,project(p));
    const auto offset=subtract(p,origin);
    const auto along=scaled(direction,dot(direction,offset));
    return planar?along:subtract(offset,along);
}

std::optional<PointSupport> resolve_point_support(const AssemblyDocument& document,
        const ComponentPlacementReference& row) {
    return point_support_in_scene(document,placement_reference_scene(document,{row}),row);
}

PlaneResolution AssemblyDocument::resolve_plane(
    const MateReference& reference) const {
    if (reference.kind != MateReferenceKind::Face) return {MateStatus::UnsupportedGeometry, {}};
    return resolve_plane_in_scene(reference, placement_reference_scene(*this,
        {{MateKind::PlaneCoincident,reference,reference}}));
}

AxisResolution AssemblyDocument::resolve_axis(
    const MateReference& reference) const {
    if (!is_axis_reference(reference.kind)) return {MateStatus::UnsupportedGeometry, {}};
    return resolve_axis_in_scene(reference, placement_reference_scene(*this,
        {{MateKind::AxisCoincident,reference,reference}}));
}

PointResolution AssemblyDocument::resolve_point(
    const MateReference& reference) const {
    if (!is_point_reference(reference.kind)) return {MateStatus::UnsupportedGeometry, {}};
    return resolve_point_in_scene(reference, placement_reference_scene(*this,
        {{MateKind::PointCoincident,reference,reference}}));
}

SphereResolution AssemblyDocument::resolve_sphere(const MateReference& reference) const {
    if(reference.kind!=MateReferenceKind::SphereFace)return {MateStatus::UnsupportedGeometry,{}};
    return resolve_sphere_in_scene(reference,placement_reference_scene(*this,
        {{MateKind::PointCoincident,reference,reference}}));
}

CylinderResolution AssemblyDocument::resolve_cylinder(const MateReference& reference) const {
    if(reference.kind!=MateReferenceKind::CylinderFace)return {MateStatus::UnsupportedGeometry,{}};
    return resolve_cylinder_in_scene(reference,placement_reference_scene(*this,
        {{MateKind::AxisCoincident,reference,reference}}));
}


const PartOccurrence* AssemblyDocument::derived_source(const std::string& id) const {
    const auto* source=find_occurrence(id);std::set<std::string> visited;
    while(source&&source->derived_copy) {
        if(!visited.insert(source->occurrence_id).second)throw std::invalid_argument("Cyklická závislost odkazované kopie.");
        source=find_occurrence(document::primary_derived_copy_source(
            *source->derived_copy));
    }
    return source;
}
void AssemblyDocument::calculate_derived_copies(const zima::kernel::GeometryKernel& kernel) {
    if(std::ranges::none_of(components,[](const auto& c){return c.derived_copy.has_value();}))return;
    const auto reference_owners=[&](const document::ConstructionReference& reference) {
        std::set<std::string> owners,visiting;
        std::function<void(const document::ConstructionReference&)> collect;
        collect=[&](const auto& ref) {
            if(ref.owner_id.empty())return;
            if(!ref.instance_path.empty()){owners.insert(InstancePath::decode(ref.instance_path).occurrence_ids.front());return;}
            for(const auto& c:components)if(ref.owner_id==c.occurrence_id+":origin"){owners.insert(c.occurrence_id);return;}
            const auto object=std::ranges::find_if(constructions,[&](const auto& c){return c.id==ref.owner_id||c.entity_id==ref.owner_id||c.container_origin.id==ref.owner_id;});
            if(object==constructions.end())return;
            if(!visiting.insert(object->id).second)throw std::invalid_argument("Cyklická reference konstrukční geometrie.");
            for(const auto& ref:object->references)collect(ref);visiting.erase(object->id);
        };collect(reference);return owners;
    };
    std::set<std::string> visiting,done;
    std::function<void(const std::string&)> calculate;
    calculate=[&](const std::string& id) {
        if(done.contains(id))return;
        auto* result=find_occurrence(id);if(!result)throw std::invalid_argument("Chybí zdrojová komponenta kopie.");
        if(!visiting.insert(id).second)throw std::invalid_argument("Cyklická závislost odkazované kopie.");
        if(!result->derived_copy){
            if(!result->grounded)for(const auto& row:result->placement_references) {
                const auto& ref=row.target_reference;
                for(const auto& owner:reference_owners({ref.instance_path.encoded(),ref.owner_id,ref.semantic_key}))
                    if(owner!=id)calculate(owner);
            }
            visiting.erase(id);done.insert(id);return;
        }
        for(const auto& source_id:result->derived_copy->source_ids)
            calculate(source_id);
        const auto prerequisite=[&](const document::ConstructionReference& ref) {
            for(const auto& owner:reference_owners(ref)) {
                if(owner==id) {
                    if(ref.instance_path.empty()&&ref.owner_id==id+":origin")continue;
                    throw std::invalid_argument("Kopie nemůže odkazovat na vlastní geometrii.");
                }
                calculate(owner);
            }
        };
        prerequisite(result->derived_copy->reference);
        if(result->derived_copy->pattern&&result->derived_copy->pattern->path) {
            if(result->derived_copy->path_plane)prerequisite(*result->derived_copy->path_plane);
            if(!result->derived_copy->path_sketch.empty())
                for(const auto& ref:sketcher::Sketch::from_serialized(result->derived_copy->path_sketch).external_references)
                    prerequisite({ref.source_instance_path,ref.source_owner_id,ref.source_semantic_key});
        }
        for(const auto& ref:result->copy_placement.references) {
            if(ref.instance_path.empty()&&(ref.owner_id==id||ref.owner_id==id+":origin"))
                throw std::invalid_argument("Umístění kopie nemůže záviset na vlastním počátku.");
            prerequisite(ref);
        }
        auto reference_document=*this;
        for(auto& component:reference_document.components)component.visible=true;
        reference_document.resolve_constructions();constructions=reference_document.constructions;
        auto geometry=reference_document.build_scene().original_references;
        const auto append=[&](const kernel::ViewerReferenceGeometry& refs) {
            const auto offset=static_cast<std::uint32_t>(geometry.vertices.size());
            geometry.vertices.insert(geometry.vertices.end(),refs.vertices.begin(),refs.vertices.end());
            for(auto i:refs.triangles)geometry.triangles.push_back(offset+i);
            geometry.triangle_references.insert(geometry.triangle_references.end(),refs.triangle_references.begin(),refs.triangle_references.end());
            geometry.edges.insert(geometry.edges.end(),refs.edges.begin(),refs.edges.end());geometry.points.insert(geometry.points.end(),refs.points.begin(),refs.points.end());
            geometry.axes.insert(geometry.axes.end(),refs.axes.begin(),refs.axes.end());
        };
        append(origin_viewer_mesh().original_references);append(reference_document.construction_viewer_mesh().original_references);
        if(result->derived_copy->pattern&&result->derived_copy->pattern->path)
            append(reference_document.feature_document().sketch_placement_reference_geometry({}));
        if(!document::resolve_placement(result->copy_placement,geometry))throw std::invalid_argument("Chybí reference umístění kontejneru.");
        document::PartDocument::resolve_copy_reference(*result->derived_copy,id,result->copy_placement,geometry);
        std::vector<const PartOccurrence*> sources;
        sources.reserve(result->derived_copy->source_ids.size());
        for(const auto& source_id:result->derived_copy->source_ids) {
            const auto* source=find_occurrence(source_id);
            if(!source)throw std::invalid_argument(
                "Chybí zdrojová komponenta kopie.");
            sources.push_back(source);
        }
        const bool multiple=sources.size()>1;
        std::vector<kernel::PlacedBody> copied_bodies;
        kernel::ViewerMesh combined_mesh;
        std::vector<OccurrenceSnapshot> source_nodes;
        std::optional<double> combined_nested_mass=0.;
        copied_bodies.reserve(sources.size());source_nodes.reserve(sources.size());
        for(const auto* source:sources) {
            auto source_body=calculate_component_body(*source,kernel);
            copy_surface_frames(source_body.mesh,source->nested_snapshot,true);
            if(multiple)prefix_viewer_mesh_instance(source_body.mesh,
                InstancePath{}.child(source->occurrence_id).encoded());
            const auto translation=zima::kernel::Vec3{
                source->placement.x,source->placement.y,source->placement.z};
            const auto rotation=zima::kernel::Vec3{source->placement.rotation_x,
                source->placement.rotation_y,source->placement.rotation_z};
            auto copied=result->derived_copy->pattern
                ? kernel.pattern_body(source_body,*result->derived_copy->pattern,
                    id,translation,rotation,true)
                : kernel.mirror_body(source_body,result->derived_copy->resolved_plane,
                    {},translation,rotation);
            append_viewer_mesh(combined_mesh,copied.mesh);
            copied_bodies.push_back({std::move(copied),{}, {}});
            OccurrenceSnapshot node;
            node.occurrence_id=source->occurrence_id;node.name=source->name;
            node.source_document_id=source->source_document_id.empty()?
                source->occurrence_id:source->source_document_id;
            node.source_kind=source->source_kind;node.visible=true;
            node.grounded=true;node.placement=source->placement;
            node.children=source->nested_snapshot;
            node.derived_source_id=source->derived_copy?
                document::primary_derived_copy_source(*source->derived_copy):
                std::string{};
            node.pattern_group=source->derived_copy&&
                source->derived_copy->pattern.has_value();
            source_nodes.push_back(std::move(node));
            if(source->nested_mass_kg)*combined_nested_mass+=
                *source->nested_mass_kg;
            else if(source->density_kg_mm3)*combined_nested_mass+=
                std::abs(source_body.volume)* *source->density_kg_mm3;
            else combined_nested_mass.reset();
        }
        auto calculated_copy=multiple?
            kernel.compound_bodies(copied_bodies):
            std::move(copied_bodies.front().body);
        if(multiple) {
            calculated_copy.mesh=std::move(combined_mesh);
            // compound_bodies creates generic topology locators. Its authored
            // references are the already transformed source packets above;
            // do not pair those references with unrelated generic locators.
            calculated_copy.kernel_faces={};calculated_copy.kernel_edges={};
            calculated_copy.kernel_vertices={};
        }
        // Build the copy's exact instance hierarchy before restoring surface
        // frames. Multi-source rows retain an explicit source path below each
        // Pattern instance, so equal feature IDs from different Parts cannot
        // be mistaken for one another.
        result->nested_snapshot=multiple?source_nodes:sources.front()->nested_snapshot;
        if(result->derived_copy->pattern) {
            result->nested_snapshot.clear();
            for(unsigned index=1;index<kernel::pattern_instance_count(
                    *result->derived_copy->pattern);++index) {
                if(!kernel::pattern_copy_enabled(*result->derived_copy->pattern,index))continue;
                OccurrenceSnapshot copy;
                copy.occurrence_id=kernel::pattern_copy_id(
                    *result->derived_copy->pattern,index);
                copy.name=result->name+" ("+std::to_string(index+1)+")";
                copy.source_document_id=multiple?result->occurrence_id:
                    sources.front()->source_document_id;
                copy.source_kind=multiple?ComponentSourceKind::Pattern:
                    sources.front()->source_kind;
                copy.visible=true;copy.grounded=true;
                copy.children=multiple?source_nodes:sources.front()->nested_snapshot;
                result->nested_snapshot.push_back(std::move(copy));
            }
        }
        copy_surface_frames(calculated_copy.mesh,result->nested_snapshot,false);
        result->calculated_source=std::move(calculated_copy);
        const auto* primary=sources.front();
        result->density_kg_mm3=multiple?std::optional<double>{}:
            primary->density_kg_mm3;
        result->nested_mass_kg=combined_nested_mass;
        if(result->nested_mass_kg && result->derived_copy->pattern)
            *result->nested_mass_kg*=kernel::pattern_enabled_copy_count(
                *result->derived_copy->pattern);
        result->mass_volume_mm3=std::abs(result->calculated_source->volume);
        result->source_document_id=multiple?result->occurrence_id:
            primary->source_document_id;
        result->source_path=multiple?std::filesystem::path{}:primary->source_path;
        result->source_kind=multiple?ComponentSourceKind::Pattern:
            primary->source_kind;
        result->body_color=primary->body_color;
        result->appearance=primary->appearance;
        result->face_colors=multiple?std::map<std::string,std::string>{}:
            primary->face_colors;
        if(result->derived_copy->pattern)result->source_kind=ComponentSourceKind::Pattern;
        result->placement={};result->placement_references.clear();result->grounded=true;
        visiting.erase(id);done.insert(id);
    };
    // A follower may use a reflected/patterned reference, and another copy
    // may in turn use that follower. Settle this finite dependency chain only
    // during the explicitly requested calculation.
    for(std::size_t pass=0;;++pass) {
        if(pass>components.size())throw std::invalid_argument("Umístění odkazovaných kopií se neustálilo.");
        visiting.clear();done.clear();
        for(const auto& component:components)calculate(component.occurrence_id);
        std::vector<ComponentPlacement> before;for(const auto& component:components)before.push_back(component.placement);
        calculate_placement_references();
        bool changed=false;
        for(std::size_t i=0;i<components.size();++i) {
            const auto& a=before[i];const auto& b=components[i].placement;
            for(double delta:{a.x-b.x,a.y-b.y,a.z-b.z,a.rotation_x-b.rotation_x,a.rotation_y-b.rotation_y,a.rotation_z-b.rotation_z})
                if(std::abs(delta)>1e-8)changed=true;
        }
        if(!changed)break;
    }
    std::erase_if(dependencies,[](const auto& dependency){return dependency.kind==ComponentDependencyKind::DerivedCopyReference;});
    for(const auto& component:components)if(component.derived_copy) {
        std::set<std::string> prerequisite_ids(
            component.derived_copy->source_ids.begin(),
            component.derived_copy->source_ids.end());
        const auto collect=[&](const document::ConstructionReference& ref) {
            const auto owners=reference_owners(ref);prerequisite_ids.insert(owners.begin(),owners.end());prerequisite_ids.erase(component.occurrence_id);
        };
        collect(component.derived_copy->reference);for(const auto& ref:component.copy_placement.references)collect(ref);
        if(component.derived_copy->pattern&&component.derived_copy->pattern->path) {
            if(component.derived_copy->path_plane)collect(*component.derived_copy->path_plane);
            if(!component.derived_copy->path_sketch.empty())
                for(const auto& ref:sketcher::Sketch::from_serialized(component.derived_copy->path_sketch).external_references)
                    collect({ref.source_instance_path,ref.source_owner_id,ref.source_semantic_key});
        }
        for(const auto& id:prerequisite_ids)
            add_dependency(create_dependency(component.occurrence_id,id,ComponentDependencyKind::DerivedCopyReference));
    }
}

namespace {
struct PlacementOrder {
    std::unordered_map<std::string,std::size_t> indices;
    std::vector<std::vector<std::size_t>> followers;
    std::vector<std::size_t> order;
};
void prepare_placement_order(PlacementOrder& context,const AssemblyDocument& document) {
    const auto count=document.components.size();
    auto& indices=context.indices;auto& followers=context.followers;auto& ready=context.order;
    indices.reserve(count);followers.resize(count);ready.reserve(count);
    for(std::size_t i=0;i<count;++i)indices.emplace(document.components[i].occurrence_id,i);
    std::vector<std::size_t> prerequisites(count,0);
    for (std::size_t i = 0; i < count; ++i) {
        const auto& component = document.components[i];
        if (!component.grounded) {
            std::unordered_set<std::size_t> targets;
            for (const auto& row : component.placement_references) {
                const auto& path = row.target_reference.instance_path.occurrence_ids;
                if (path.empty()) continue; // The owning Assembly is stationary.
                const auto target = indices.find(path.front());
                if (target != indices.end() && targets.insert(target->second).second) {
                    followers[target->second].push_back(i);
                    ++prerequisites[i];
                }
            }
        }
        if (prerequisites[i] == 0) ready.push_back(i);
    }
    for (std::size_t cursor = 0; cursor < ready.size(); ++cursor) {
        const auto index = ready[cursor];
        for(const auto follower:followers[index])if(--prerequisites[follower]==0)ready.push_back(follower);
    }
    if(ready.size()!=count)throw std::runtime_error("Assembly placement references contain a cycle.");
}
// This path accepts only component-to-component mates with no Assembly
// geometry or suppression rules. Each equation uses the same reference
// preparation, occurrence transforms and solver as the complete scene.
bool component_mates_only(const AssemblyDocument& doc,const std::vector<bool>& affected) {
    if(!doc.cuts.empty() || !doc.welds.empty() || !doc.constructions.empty() || !doc.sketches.empty() ||
            !doc.sketch_containers.empty() || !doc.mechanisms.empty())return false;
    bool solving=false;
    for(std::size_t i=0;i<doc.components.size();++i) {
        const auto& item=doc.components[i];
        if(item.suppressed || !item.visible || item.source_missing || item.derived_copy)return false;
        if(!affected[i]||item.grounded)continue;
        solving|=!item.placement_references.empty();
        for(const auto& row:item.placement_references) {
            const auto& moving=row.component_reference.instance_path.occurrence_ids;
            if(moving.empty() || moving.front()!=item.occurrence_id ||
                    row.target_reference.instance_path.occurrence_ids.empty() ||
                    (row.mate_type!=MateKind::PlaneCoincident && row.mate_type!=MateKind::AxisCoincident &&
                     row.mate_type!=MateKind::PointCoincident))return false;
        }
    }
    return solving;
}

PlacementSystem component_mate_system(const AssemblyDocument& doc,const PlacementOrder& order,
                                      std::size_t index) {
    const auto& item=doc.components[index];
    std::set<std::size_t> needed{index};
    for(const auto& row:item.placement_references) {
        const auto& id=row.target_reference.instance_path.occurrence_ids.front();
        if(const auto it=order.indices.find(id);it!=order.indices.end())needed.insert(it->second);
    }
    AssemblyDocument input;
    input.document_id=doc.document_id;
    input.components.reserve(needed.size());
    for(const auto i:needed)input.components.push_back(doc.components[i]);
    return make_placement_system(input,item);
}

// Partition just the equations that will run. Sharing a stationary datum
// does not couple two branches. Joining two moving branches does.
std::vector<std::vector<std::size_t>> independent_mate_lanes(const AssemblyDocument& doc,
        const PlacementOrder& graph,const std::vector<bool>& affected,std::size_t workers) {
    const auto count=doc.components.size();
    std::vector<std::size_t> parent(count,count);
    for(const auto i:graph.order) {
        const auto& item=doc.components[i];
        if(affected[i]&&!item.grounded&&!item.placement_references.empty())parent[i]=i;
    }
    const auto root=[&](std::size_t i) {
        while(i!=parent[i]) {
            parent[i]=parent[parent[i]];
            i=parent[i];
        }
        return i;
    };
    for(const auto i:graph.order)if(parent[i]!=count)
        for(const auto child:graph.followers[i])if(parent[child]!=count)
            parent[root(child)]=root(i);

    std::vector<std::vector<std::size_t>> lanes(workers);
    std::vector<std::size_t> assigned(count,workers);
    for(const auto i:graph.order)if(parent[i]!=count) {
        auto& lane=assigned[root(i)];
        if(lane==workers)lane=std::ranges::min_element(lanes,{},[](const auto& v){return v.size();})-lanes.begin();
        lanes[lane].push_back(i);
    }
    return lanes;
}

bool respects_coordinate_locks(const PartOccurrence& component,const ComponentPlacement& result) {
    const auto& before=component.placement;
    const std::array<double,6> changes{result.x-before.x,result.y-before.y,result.z-before.z,
        std::remainder(result.rotation_x-before.rotation_x,360.),std::remainder(result.rotation_y-before.rotation_y,360.),
        std::remainder(result.rotation_z-before.rotation_z,360.)};
    const std::array<const char*,6> locks{"placement:x","placement:y","placement:z",
        "placement:rotation_x","placement:rotation_y","placement:rotation_z"};
    for(std::size_t i=0;i<changes.size();++i)
        if(component.value_locks.contains(locks[i])&&std::abs(changes[i])>1e-8)return false;
    return true;
}

// Index the selected tooth, never its nearest neighbour. The ordinary
// placement must leave just the gear's own rotation. Test a finite rotation
// as well as the actual correction, which may be zero on regeneration.
bool seat_gear(const AssemblyDocument& doc,PartOccurrence& part,const PlacementSystem& supports) {
    const auto& rows=part.placement_references;
    const auto pair=std::ranges::find(rows,MateKind::GearTeeth,&ComponentPlacementReference::mate_type);
    if(pair==rows.end()||rows.size()!=3||
       std::ranges::count(rows,MateKind::AxisCoincident,&ComponentPlacementReference::mate_type)!=1||
       std::ranges::count(rows,MateKind::PlaneCoincident,&ComponentPlacementReference::mate_type)!=1||
       nullspace(placement_jacobian(supports,placement_pose(part.placement))).size()!=1)return false;
    validate_contact_reference(*pair);
    if(pair->component_reference.instance_path.occurrence_ids.front()!=part.occurrence_id)return false;
    const auto moving=resolve_tooth_flank(doc,pair->component_reference);
    const auto fixed=resolve_tooth_flank(doc,pair->target_reference);
    if(!moving||!fixed)return false;
    const auto fit=align_tooth_flanks(*fixed,*moving);
    if(fit.issue!=ToothFitIssue::None)return false;
    const auto respects_supports=[&](const ComponentPlacement& p) {
        for(const double residual:placement_residuals(supports,placement_pose(p)))
            if(!std::isfinite(residual)||std::abs(residual)>1e-8)return false;
        return true;
    };
    const auto& before=part.placement;
    if(!respects_supports(rotate_gear(before,moving->gear,90.)))return false;
    const auto result=rotate_gear(before,moving->gear,fit.turn_degrees);
    if(!respects_supports(result)||!respects_coordinate_locks(part,result))return false;
    part.placement=result;
    const auto checked=resolve_tooth_flank(doc,pair->component_reference);
    if(!checked)return false;
    const auto final_fit=align_tooth_flanks(*fixed,*checked);
    return final_fit.issue==ToothFitIssue::None&&std::abs(final_fit.turn_degrees)<1e-8;
}

std::size_t solve_components(AssemblyDocument& document,const PlacementOrder& graph,
        const std::vector<bool>& affected,bool selective,
        const std::vector<ComponentPlacement>* results=nullptr) {
    const auto count=document.components.size();
    // The dependency graph is reusable; every equation still consumes current
    // exact source geometry and current target poses. Publish only on success.
    auto pending=document;
    const auto visited=static_cast<std::size_t>(std::ranges::count(affected,true));
    const auto calculate=[&](std::size_t index) {
        auto& component=pending.components[index];
        if(!affected[index]) {
            if(results)component.placement=(*results)[index];
            return;
        }
        if(component.suppressed)return;
        component.placement_valid=true;
        if (!component.grounded && !component.placement_references.empty()) {
            const auto system=selective?component_mate_system(pending,graph,index):
                make_placement_system(pending,component);
            component.placement_valid=!system.unresolved_contact;
            for(const auto& row:component.placement_references) {
                const auto& path=row.target_reference.instance_path.occurrence_ids;
                if(path.empty())continue;
                if(const auto target=graph.indices.find(path.front());target!=graph.indices.end())
                    component.placement_valid=component.placement_valid&&pending.components[target->second].placement_valid;
            }
            if(component.placement_valid) {
                const auto retained=component.placement;
                component.placement=solve_placement(system,component);
                if(has_gear_mate(component)&&!seat_gear(pending,component,system)) {
                    component.placement=retained;
                    component.placement_valid=false;
                }
            }
        }
    };
    // Resolve fixed and reused inputs before scheduling. A moving target
    // and every dependent must stay on the same worker, including joins.
    const auto workers=selective && visited>=32 && !std::getenv("ZIMA_CPP_SERIAL_COMPONENT_MATES")
        ?std::clamp(std::thread::hardware_concurrency(),1u,4u):1u;
    if(workers==1) {
        for(const auto i:graph.order)calculate(i);
    } else {
        const auto lanes=independent_mate_lanes(document,graph,affected,workers);
        for(const auto i:graph.order) {
            const auto& item=document.components[i];
            if(!affected[i]||item.grounded||item.placement_references.empty())calculate(i);
        }
        // A compact solve reads only its own occurrence and its targets.
        // On failure the pending copy stays private until all workers exit.
        const auto run=[&](std::size_t lane) {
            for(const auto i:lanes[lane])calculate(i);
        };
        std::vector<std::future<void>> tasks;
        for(std::size_t lane=1;lane<lanes.size();++lane)
            if(!lanes[lane].empty())tasks.push_back(std::async(std::launch::async,run,lane));
        run(0);
        for(auto& task:tasks)task.get();
        if(!tasks.empty())++component_placement_parallel_batches;
    }
    for(std::size_t i=0;i<count;++i)if(affected[i]||results) {
        document.components[i].placement=pending.components[i].placement;
        document.components[i].placement_valid=pending.components[i].placement_valid;
    }
    component_placement_visit_count+=visited;
    return visited;
}
}

struct ComponentPlacementContext::Impl : PlacementOrder {
    std::string document_id;
    std::vector<PartOccurrence> inputs;
};
ComponentPlacementContext::ComponentPlacementContext(const AssemblyDocument& document):impl_(std::make_unique<Impl>()) {
    impl_->document_id=document.document_id;
    impl_->inputs=document.components;
    prepare_placement_order(*impl_,document);
}
ComponentPlacementContext::~ComponentPlacementContext()=default;
bool ComponentPlacementContext::matches(const AssemblyDocument& document) const {
    if(document.document_id!=impl_->document_id||document.components.size()!=impl_->inputs.size())return false;
    return std::ranges::equal(document.components,impl_->inputs,[](const auto& a,const auto& b) {
        return a.occurrence_id==b.occurrence_id&&a.source_document_id==b.source_document_id&&
            a.grounded==b.grounded&&a.suppressed==b.suppressed&&a.source_missing==b.source_missing&&
            a.calculated_source.shares_with(b.calculated_source)&&
            std::ranges::equal(a.placement_references,b.placement_references,[](const auto& x,const auto& y) {
                return x.id==y.id&&x.mate_type==y.mate_type&&x.component_reference==y.component_reference&&x.target_reference==y.target_reference;
            });
    });
}
std::size_t ComponentPlacementContext::solve(AssemblyDocument& document,const std::string& root,bool include_followers) const {
    if(!matches(document))throw std::invalid_argument("The document changed while component properties were open.");
    const auto count=document.components.size();
    std::vector<bool> affected(count,root.empty());
    if(!root.empty()) {
        const auto found=impl_->indices.find(root);
        if(found==impl_->indices.end())throw std::invalid_argument("Assembly occurrence does not exist");
        affected[found->second]=true;
        if(include_followers)for(const auto index:impl_->order)if(affected[index])
            for(const auto follower:impl_->followers[index])affected[follower]=true;
    }
    // A drag or a Properties preview has a specific root. An unconditional
    // context solve keeps the complete scene as a verification path.
    const bool selective=!root.empty() && component_mates_only(document,affected);
    if(selective)detail::validate_serialization_scene(document);
    return solve_components(document,*impl_,affected,selective);
}
void AssemblyDocument::calculate_placement_references() {
    // With no mate rows the full solve only resets placement_valid on active
    // occurrences. Avoid copying both the graph inputs and the nested scene.
    if(std::ranges::none_of(components,[](const auto& c){return !c.placement_references.empty();})) {
        for(auto& c:components)if(!c.suppressed)c.placement_valid=true;
        return;
    }
    PlacementOrder order;
    prepare_placement_order(order,*this);
    std::vector<bool> affected(components.size(),true);
    if(!component_mates_only(*this,affected)) {
        solve_components(*this,order,affected,false);
        return;
    }
    // Validate the entire composition once, including unrelated inputs.
    // No selected pair is allowed to hide an invalid or cyclic source.
    detail::validate_serialization_scene(*this);
    std::shared_ptr<const SceneCache::MateSolution> previous;
    {std::lock_guard lock(scene_cache_->mutex);previous=scene_cache_->mates;}
    if(previous && previous->document_id==document_id && previous->inputs.size()==components.size()) {
        for(std::size_t i=0;i<components.size();++i)
            affected[i]=!previous->inputs[i].matches(components[i],previous->results[i]);
        for(const auto i:order.order)if(affected[i])
            for(const auto child:order.followers[i])affected[child]=true;
    }
    if(std::ranges::none_of(affected,[](bool changed){return changed;})) {
        for(std::size_t i=0;i<components.size();++i)components[i].placement=previous->results[i];
        return;
    }
    auto solved=std::make_shared<SceneCache::MateSolution>();
    solved->document_id=document_id;
    solved->inputs.reserve(components.size());
    for(const auto& item:components)solved->inputs.emplace_back(item);
    solved->results.reserve(components.size());
    const auto visited=solve_components(*this,order,affected,true,previous?&previous->results:nullptr);
    if(std::getenv("ZIMA_CPP_PROFILE_SOURCE_REFRESH"))
        std::fprintf(stderr,"Assembly mate traversal visited %zu of %zu occurrences.\n",visited,components.size());
    for(std::size_t i=0;i<components.size();++i) {
        solved->inputs[i].valid=components[i].placement_valid;
        solved->results.push_back(components[i].placement);
    }
    {std::lock_guard lock(scene_cache_->mutex);scene_cache_->mates=std::move(solved);}
}

zima::kernel::Vec3 AssemblyDocument::placement_reference_angle_axis(const ComponentPlacementReference& reference) const {
    const auto& path=reference.component_reference.instance_path.occurrence_ids;
    const auto* component=path.empty()?nullptr:find_occurrence(path.front());
    auto references=component?component->placement_references:std::vector<ComponentPlacementReference>{};
    references.push_back(reference);
    const auto scene=placement_reference_scene(*this,references);
    const auto direction=reference_direction(reference.target_reference,{&scene.original_references});
    if(!direction)throw std::runtime_error("Chybí orientační reference úhlu.");
    return angular_orientation_axis(*this,component,reference,*direction,{&scene.original_references});
}
std::optional<double> AssemblyDocument::measure_placement_reference(
    const ComponentPlacementReference& reference) const {
    if(reference.mate_type!=MateKind::PlaneCoincident && reference.mate_type!=MateKind::PlaneAngle)return {};
    const auto& path=reference.component_reference.instance_path.occurrence_ids;
    const auto* component=path.empty()?nullptr:find_occurrence(path.front());
    auto references=component?component->placement_references:std::vector<ComponentPlacementReference>{};
    references.push_back(reference);
    const auto scene=placement_reference_scene(*this,references);
    const auto source=resolve_plane_in_scene(reference.component_reference,scene);
    const auto target=resolve_plane_in_scene(reference.target_reference,scene);
    if(source.status!=MateStatus::Valid || target.status!=MateStatus::Valid)return {};
    if(reference.mate_type==MateKind::PlaneAngle) {
        const auto a=source.plane.normal,b=scaled(target.plane.normal,reference.flip?-1.0:1.0);
        const auto direction=reference_direction(reference.target_reference,{&scene.original_references});
        if(!direction)throw std::runtime_error("Chybí orientační reference úhlu.");
        const double principal=signed_plane_angle(b,a,angular_orientation_axis(*this,component,reference,*direction,
            {&scene.original_references}))*180.0/std::numbers::pi;
        const double measured=reference.offset+std::remainder(principal-reference.offset,360.);
        return measured==0.?std::copysign(0.,reference.offset):measured;
    }
    if(!component)return {};
    const Vec3 origin{component->placement.x,component->placement.y,component->placement.z};
    // A planar face's representative point may be any triangle vertex. For
    // tilted planes its distance is arbitrary and would move the origin when
    // the mate aligns the normals. Use the plane's signed distance from the
    // component pivot, preserving that pivot when alignment is applied.
    const double local_offset=dot(subtract(source.plane.point,origin),source.plane.normal);
    return dot(subtract(origin,target.plane.point),target.plane.normal)+
        (reference.flip?-local_offset:local_offset);
}

zima::kernel::Vec3 AssemblyDocument::component_drag_translation(
    const std::string& occurrence_id, const zima::kernel::Vec3& delta) const {
    const auto* component = find_occurrence(occurrence_id);
    if (!component) throw std::invalid_argument("Assembly occurrence does not exist");
    if (component->grounded || has_gear_mate(*component)) return {};
    const auto system = make_placement_system(*this, *component);
    if(system.unresolved_contact)return {};
    const auto pose=placement_pose(component->placement);
    // Stops are unilateral. At an endpoint the user can still drag back.
    auto jacobian = placement_jacobian(system,pose,true,false);
    // An origin handle requests translation. Rotational freedoms remain for
    // their angle controls; dragging must never rotate a seated component.
    for (int i=3;i<6;++i) { Motion row{}; row[i]=1; jacobian.push_back(row); }
    for(int i=0;i<3;++i)if(component->value_locks.contains(i==0?"placement:x":i==1?"placement:y":"placement:z")){Motion row{};row[i]=1;jacobian.push_back(row);}
    const Motion requested{delta.x,delta.y,delta.z,0,0,0};
    Motion projected{};
    for (const auto& motion : nullspace(jacobian)) {
        const double amount = motion_dot(requested,motion);
        for (int i=0;i<3;++i) projected[i] += amount*motion[i];
    }
    const Vec3 motion{projected[0],projected[1],projected[2]};
    const auto admissible=[&](Vec3 shift) {
        for(const auto& eq:system.constraints)if(eq.contact_error) {
            const auto start=add(pose.position,multiply(pose.rotation,eq.point));
            if(length(eq.contact_error(pose,subtract(add(start,shift),eq.target_point),true))>1.e-8)return false;
        }
        return true;
    };
    double fraction=1.;
    for(const auto& eq:system.constraints)if(eq.travel)fraction=std::min(fraction,eq.travel(motion));
    if(admissible(scaled(motion,fraction)))return scaled(motion,fraction);
    // Keep coordinate locks and other mates intact even at a trim corner.
    double lo=0.,hi=fraction;
    for(int i=0;i<48;++i) {
        const double mid=(lo+hi)*.5;
        if(admissible(scaled(motion,mid)))lo=mid;else hi=mid;
    }
    return scaled(motion,lo);
}

int AssemblyDocument::remaining_degrees_of_freedom(const std::string& occurrence_id) const {
    return component_constraint_state(occurrence_id).remaining_dof;
}

std::optional<ComponentPlacement> AssemblyDocument::component_axis_rotation(
        const std::string& id,std::size_t index,double degrees) const {
    const auto* component=find_occurrence(id);
    if(!component||component->grounded||component->suppressed||component->derived_copy||
            !std::isfinite(degrees)||index>=component->placement_references.size())return {};
    const auto& row=component->placement_references[index];
    if(row.mate_type!=MateKind::AxisCoincident||has_gear_mate(*component))return {};
    const auto axis=resolve_axis(row.target_reference);
    if(axis.status!=MateStatus::Valid||length(axis.axis.direction)<=1e-12)return {};
    const auto system=make_placement_system(*this,*component);
    if(system.unresolved_contact)return {};
    const auto direction=scaled(axis.axis.direction,1/length(axis.axis.direction));
    const Motion motion{0,0,0,direction.x,direction.y,direction.z};
    const auto turn=step_pose({{},placement_rotation({})},motion,degrees*std::numbers::pi/180.,1).rotation;
    auto pose=placement_pose(component->placement);
    pose.position=add(axis.axis.point,multiply(turn,subtract(pose.position,axis.axis.point)));
    pose.rotation=multiply(turn,pose.rotation);
    // Validate the same exact equations used by ordinary placement. A lever
    // cannot release an independent mate or silently turn it into a parameter.
    for(const double residual:placement_residuals(system,pose))
        if(!std::isfinite(residual)||std::abs(residual)>1e-8)return {};
    auto result=component->placement;
    result.x=pose.position.x;result.y=pose.position.y;result.z=pose.position.z;
    set_placement_rotation(result,pose.rotation);
    if(!respects_coordinate_locks(*component,result))return {};
    return result;
}

ComponentConstraintState AssemblyDocument::component_constraint_state(const std::string& occurrence_id) const {
    const auto* component = find_occurrence(occurrence_id);
    if (!component) throw std::invalid_argument("Assembly occurrence does not exist");
    if (component->grounded || (component->placement_valid&&has_gear_mate(*component))) return {0, {false,false,false,false,false,false}};
    const auto system = make_placement_system(*this, *component);
    if (system.constraints.empty()) return {};
    const auto pose = placement_pose(component->placement);
    const auto basis = nullspace(placement_jacobian(system, pose,true,false));
    ComponentConstraintState state;
    state.remaining_dof = static_cast<int>(basis.size());
    state.coordinate_free.fill(false);
    // Mobility is computed in physical world translations/rotations, not in
    // Euler coordinates (which lose rank at RY=90 degrees). Convert actual
    // free motions back to the displayed coordinates only after counting DOF.
    auto base = component->placement;
    set_placement_rotation(base, pose.rotation);
    const std::array<double,3> initial{base.rotation_x,base.rotation_y,base.rotation_z};
    for (const auto& motion : basis) {
        for (int i=0;i<3;++i) if (std::abs(motion[i])>1e-7) state.coordinate_free[i]=true;
        for (double sign : {-1.0,1.0}) {
            auto shifted=base;
            set_placement_rotation(shifted,step_pose(pose,motion,sign*1e-4,system.scale).rotation);
            const std::array<double,3> angles{shifted.rotation_x,shifted.rotation_y,shifted.rotation_z};
            for(int i=0;i<3;++i)
                if(std::abs(std::remainder(angles[i]-initial[i],360.0))>1e-5) state.coordinate_free[i+3]=true;
        }
    }
    return state;
}

std::unordered_set<std::string>
AssemblyDocument::effectively_suppressed_occurrences() const {
    std::unordered_set<std::string> result;
    for (const auto& component : components) {
        if (component.suppressed) result.insert(component.occurrence_id);
    }
    bool changed = true;
    while (changed) {
        changed = false;
        for (const auto& dependency : dependencies) {
            if (result.contains(dependency.prerequisite_occurrence_id) &&
                result.insert(dependency.dependent_occurrence_id).second) {
                changed = true;
            }
        }
    }
    return result;
}

static void append_occurrence_frames(kernel::ViewerMesh& scene,const kernel::ViewerMesh& source_mesh,
        const PartOccurrence& component) {
    const std::string path=InstancePath{}.child(component.occurrence_id).encoded();
    kernel::ReferencePathPrefix reference_paths(path);
    const ComponentTransform transform(component.placement);
    for(auto [key,frame]:kernel::object_envelopes(source_mesh)) {
        frame.origin=transform.point(frame.origin);
        for(auto& axis:frame.axes)axis=transform.direction(axis);
        kernel::EdgeReference reference{key.first,"frame",key.second};assign_instance(reference,reference_paths);
        scene.annotation_frames[{key.first,reference.instance_path}]=frame;
        if(key.first.empty()&&key.second.empty()){scene.annotation_frames[{component.occurrence_id,path}]=frame;scene.annotation_frames[{component.source_document_id,path}]=frame;}
    }
}
void append_occurrence_mesh(kernel::ViewerMesh& scene,const kernel::ViewerMesh& source_mesh,
        const PartOccurrence& component,double* frame_milliseconds,bool prepare_frames) {
    const auto now=[frame_milliseconds]{return frame_milliseconds?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};};
    const auto milliseconds=[&](auto begin){return std::chrono::duration<double,std::milli>(now()-begin).count();};
    const std::string path=InstancePath{}.child(component.occurrence_id).encoded();
    kernel::ReferencePathPrefix reference_paths(path);
    const ComponentTransform transform(component.placement);
    for(auto image:source_mesh.images) {
        assign_instance(image.reference,reference_paths);
        for(auto& point:image.corners)point=transform.point(point);
        for(auto& point:image.surface_vertices)point=transform.point(point);
        scene.images.push_back(std::move(image));
    }
    const auto frames_started=now();
    if(prepare_frames)append_occurrence_frames(scene,source_mesh,component);
    if(frame_milliseconds)*frame_milliseconds+=milliseconds(frames_started);

    const std::uint32_t vertex_offset =
        static_cast<std::uint32_t>(scene.vertices.size());
    for (const auto& vertex : source_mesh.vertices) {
        scene.vertices.push_back(transform.point(vertex));
    }
    for (const auto index : source_mesh.triangles) {
        detail::validate_scene_triangle_index(index, source_mesh.vertices.size(), false);
        scene.triangles.push_back(vertex_offset + index);
    }
    scene.triangle_references.append_transformed(source_mesh.triangle_references,[&](auto& reference) {
        assign_instance(reference, reference_paths);
    });
    for (auto edge : source_mesh.edges) {
        if(edge.annotation)kernel::transform_annotation(*edge.annotation,[&](auto p){return transform.point(p);});
        assign_instance(edge.reference, reference_paths);
        for(auto& reference:edge.edge_treatment_side_references)assign_instance(reference,reference_paths);
        for(auto& reference:edge.edge_treatment_endpoint_references)assign_instance(reference,reference_paths);
        if (edge.exact_spline) for (auto& point : edge.exact_spline->poles)
            point = transform.point(point);
        for (auto& point : edge.points) {
            point = transform.point(point);
        }
        for (auto& side : edge.edge_treatment_side_directions) {
            for (auto& direction : side) {
                direction = transform.direction(direction);
            }
        }
        scene.edges.push_back(std::move(edge));
    }
    for (auto point : source_mesh.points) {
        assign_instance(point.reference, reference_paths);
        point.position = transform.point(point.position);
        scene.points.push_back(std::move(point));
    }
    for(auto marker:source_mesh.constraint_markers) {
        assign_instance(marker.reference,reference_paths);
        marker.position=transform.point(marker.position);
        scene.constraint_markers.push_back(std::move(marker));
    }
    for (auto axis : source_mesh.axes) {
        assign_instance(axis.reference, reference_paths);
        axis.point = transform.point(axis.point);
        axis.direction = transform.direction(axis.direction);
        scene.axes.push_back(std::move(axis));
    }
    for (auto dimension : source_mesh.dimensions) {
        assign_instance(dimension.reference, reference_paths);
        dimension.witness_first = transform.point(dimension.witness_first);
        dimension.witness_second = transform.point(dimension.witness_second);
        dimension.line_first = transform.point(dimension.line_first);
        dimension.line_second = transform.point(dimension.line_second);
        dimension.plane_normal = transform.direction(dimension.plane_normal);
        if(dimension.measurement_direction)dimension.measurement_direction=transform.direction(*dimension.measurement_direction);
        if(dimension.label_position)dimension.label_position=transform.point(*dimension.label_position);
        scene.dimensions.push_back(std::move(dimension));
    }
    auto& target_references = scene.original_references;
    const auto& source_references = source_mesh.original_references;
    const auto reference_offset =
        static_cast<std::uint32_t>(target_references.vertices.size());
    for (const auto& vertex : source_references.vertices) {
        target_references.vertices.push_back(
            transform.point(vertex));
    }
    for (const auto index : source_references.triangles) {
        detail::validate_scene_triangle_index(index, source_references.vertices.size(), true);
        target_references.triangles.push_back(reference_offset + index);
    }
    target_references.triangle_references.append_transformed(source_references.triangle_references,[&](auto& reference) {
        assign_instance(reference, reference_paths);
    });
    for (auto edge : source_references.edges) {
        assign_instance(edge.reference, reference_paths);
        for(auto& reference:edge.edge_treatment_side_references)assign_instance(reference,reference_paths);
        for(auto& reference:edge.edge_treatment_endpoint_references)assign_instance(reference,reference_paths);
        if (edge.exact_spline) for (auto& point : edge.exact_spline->poles)
            point = transform.point(point);
        for (auto& point : edge.points) {
            point = transform.point(point);
        }
        for (auto& side : edge.edge_treatment_side_directions) {
            for (auto& direction : side) {
                direction = transform.direction(direction);
            }
        }
        target_references.edges.push_back(std::move(edge));
    }
    for (auto point : source_references.points) {
        assign_instance(point.reference, reference_paths);
        point.position = transform.point(point.position);
        target_references.points.push_back(std::move(point));
    }
    for (auto axis : source_references.axes) {
        assign_instance(axis.reference, reference_paths);
        axis.point = transform.point(axis.point);
        axis.direction = transform.direction(axis.direction);
        target_references.axes.push_back(std::move(axis));
    }

}

zima::kernel::ViewerMesh AssemblyDocument::build_scene() const {
    const bool profile=std::getenv("ZIMA_CPP_PROFILE_NATIVE_IO")!=nullptr;
    const auto now=[profile]{return profile?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};};
    const auto milliseconds=[&](auto begin){return std::chrono::duration<double,std::milli>(now()-begin).count();};
    const auto started=now();
    double component_frames_ms=0;
    detail::validate_scene_definition(*this);
    zima::kernel::ViewerMesh scene;
    std::unordered_set<std::string> occurrence_ids;
    const auto effectively_suppressed = effectively_suppressed_occurrences();
    // Component packets and their built-in Origins are already calculated.
    // Reserve their complete vector sizes before transforming/appending them;
    // growing these large arrays repeatedly relocates earlier occurrences.
    // The owning Assembly's datums remain a separate packet below.
    const auto visible_component=[&](const auto& component) {
        return component.visible&&!effectively_suppressed.contains(component.occurrence_id);
    };
    const auto part_origin=std::ranges::any_of(components,[&](const auto& component) {
        return visible_component(component)&&component.source_kind==ComponentSourceKind::Part;
    })?document::PartDocument{}.origin_viewer_mesh():kernel::ViewerMesh{};
    const auto reserve_components=[&](auto field) {
        std::size_t count{};
        for(const auto& component:components)if(visible_component(component)) {
            count+=field(component.calculated_source->mesh).size();
            if(component.source_kind==ComponentSourceKind::Part)count+=field(part_origin).size();
        }
        if constexpr(requires{field(scene).reserve_indexed(count);})field(scene).reserve_indexed(count);
        else field(scene).reserve(count);
    };
    reserve_components([](auto& mesh)->auto&{return mesh.vertices;});
    reserve_components([](auto& mesh)->auto&{return mesh.triangles;});
    reserve_components([](auto& mesh)->auto&{return mesh.triangle_references;});
    reserve_components([](auto& mesh)->auto&{return mesh.edges;});
    reserve_components([](auto& mesh)->auto&{return mesh.points;});
    reserve_components([](auto& mesh)->auto&{return mesh.axes;});
    reserve_components([](auto& mesh)->auto&{return mesh.dimensions;});
    reserve_components([](auto& mesh)->auto&{return mesh.constraint_markers;});
    reserve_components([](auto& mesh)->auto&{return mesh.images;});
    reserve_components([](auto& mesh)->auto&{return mesh.original_references.vertices;});
    reserve_components([](auto& mesh)->auto&{return mesh.original_references.triangles;});
    reserve_components([](auto& mesh)->auto&{return mesh.original_references.triangle_references;});
    reserve_components([](auto& mesh)->auto&{return mesh.original_references.edges;});
    reserve_components([](auto& mesh)->auto&{return mesh.original_references.points;});
    reserve_components([](auto& mesh)->auto&{return mesh.original_references.axes;});
    const auto components_started=now();
    const bool incremental=std::getenv("ZIMA_DISABLE_ASSEMBLY_SCENE_REUSE")==nullptr;
    const bool parallel_edges=incremental&&std::getenv("ZIMA_SERIAL_ASSEMBLY_PACKET_COPY")==nullptr&&
        (std::getenv("ZIMA_FORCE_ASSEMBLY_PACKET_COPY_THREADS")||
            (scene.edges.capacity()+scene.original_references.edges.capacity()>=65536&&std::thread::hardware_concurrency()>=3));
    // In a material assembly without placement dimensions the datum prefix
    // can be prepared from the immutable leaves before flattening. Copy both
    // edge streams straight into their final positions while appending the
    // other fields. Mates and cuts keep their separate input scene.
    const auto displays_dimension=[](const auto& row) {
        return row.mate_type!=MateKind::AxisCoincident&&
            (row.mate_type==MateKind::PlaneAngle||!(std::abs(row.offset)<=visible_placement_dimension_epsilon));
    };
    const bool direct=parallel_edges&&cuts.empty()&&std::ranges::none_of(components,[&](const auto& part) {
        return std::ranges::any_of(part.placement_references,displays_dimension);
    });
    // A plain material scene has only its own Origin plus occurrence paths
    // with disjoint prefixes. Authored annotations and welds may contribute
    // additional samples, so keep their complete frame pass.
    const bool separate_frames=direct&&sketches.empty()&&constructions.empty()&&
        sketch_containers.empty()&&welds.empty();
    std::size_t reused_frame_sets{};
    decltype(scene_cache_->occurrences) previous,next;
    if(incremental){std::lock_guard lock(scene_cache_->mutex);previous=scene_cache_->occurrences;}
    std::vector<std::shared_ptr<const kernel::ViewerMesh>> packets;
    std::size_t reused_packets{},built_packets{},reused_triangles{},built_triangles{};
    for (const auto& component : components) {
        detail::validate_scene_occurrence(component, occurrence_ids);
        if (effectively_suppressed.contains(component.occurrence_id) ||
            !component.visible) continue;
        // Keep the original whole-source path as an independent verification
        // oracle, including its transform order and frame preparation.
        if(!incremental) {
            append_occurrence_mesh(scene,component.calculated_source->mesh,component,&component_frames_ms);
            if(component.source_kind==ComponentSourceKind::Part) {
                document::PartDocument origin;origin.document_id=component.source_document_id;
                append_occurrence_mesh(scene,origin.origin_viewer_mesh(),component,&component_frames_ms);
            }
            continue;
        }
        const auto found=previous.find(component.occurrence_id);
        const auto old=found==previous.end()?nullptr:found->second;
        const bool same_frame=old&&old->placement==component.placement&&
            old->source_document_id==component.source_document_id&&old->kind==component.source_kind;
        const bool same_source=same_frame&&old->source.shares_with(component.calculated_source);
        const auto& source=component.calculated_source->mesh;
        auto prepared=std::make_shared<SceneCache::Occurrence>();
        prepared->source_document_id=component.source_document_id;prepared->kind=component.source_kind;
        prepared->placement=component.placement;prepared->source=component.calculated_source;
        if(component.calculated_source.composed_scene_local_references())prepared->inputs=source.assembly_packets;
        if(same_source) {
            prepared->frames=old->frames;prepared->packets=old->packets;
            for(const auto& packet:prepared->packets){++reused_packets;reused_triangles+=packet->triangles.size()/3;}
        } else {
            const auto frames_started=now();
            kernel::ViewerMesh frames;append_occurrence_frames(frames,source,component);
            prepared->frames=std::move(frames.annotation_frames);
            component_frames_ms+=milliseconds(frames_started);
            // Match immutable leaves before dispatch. A changed parent frame
            // invalidates every transform, even for an identical input packet.
            const auto& inputs=prepared->inputs;
            auto& output=prepared->packets;
            output.resize(inputs.empty()?1:inputs.size());
            const auto input_at=[&](std::size_t i)->const kernel::ViewerMesh& {
                return inputs.empty()?source:*inputs[i];
            };
            std::vector<std::size_t> changed;
            std::size_t triangle_count{};
            for(std::size_t i=0;i<output.size();++i) {
                if(same_frame&&!inputs.empty()) {
                    const auto match=std::find(old->inputs.begin(),old->inputs.end(),inputs[i]);
                    if(match!=old->inputs.end()) {
                        output[i]=old->packets[match-old->inputs.begin()];
                        ++reused_packets;reused_triangles+=output[i]->triangles.size()/3;
                        continue;
                    }
                }
                changed.push_back(i);
                triangle_count+=input_at(i).triangles.size()/3;
            }
            const auto prepare=[&](std::size_t i) {
                const auto& input=input_at(i);
                auto packet=std::make_shared<kernel::ViewerMesh>();
                const auto reserve=[](auto& out,const auto& in) {
                    out.vertices.reserve(in.vertices.size());out.triangles.reserve(in.triangles.size());
                    out.edges.reserve(in.edges.size());out.points.reserve(in.points.size());out.axes.reserve(in.axes.size());
                };
                reserve(*packet,input);
                reserve(packet->original_references,input.original_references);
                append_occurrence_mesh(*packet,input,component,nullptr,false);
                // Prepared occurrence packets are immutable. Repeated scene
                // publication shares their exact adjacent supports and inward
                // samples instead of allocating them again for every edge.
                // Ordinary mutable access detaches through the same complete-
                // record container already used for triangle references.
                for(auto* edges:{&packet->edges,&packet->original_references.edges})
                    for(auto& edge:*edges) {
                        if(!edge.edge_treatment_side_references.empty())edge.edge_treatment_side_references.compact();
                        if(!edge.edge_treatment_side_directions.empty())edge.edge_treatment_side_directions.compact();
                    }
                output[i]=std::move(packet);
            };
            const bool parallel=parallel_edges&&(std::getenv("ZIMA_FORCE_ASSEMBLY_PACKET_COPY_THREADS")||
                (changed.size()>=8&&triangle_count>=65536));
            const auto started=now();
            const auto workers=kernel::detail::prepare_assembly_packets(changed,parallel,prepare);
            if(profile&&workers>1)std::fprintf(stderr,
                "Native IO Assembly parallel transforms=%.3f ms packets=%zu triangles=%zu workers=%zu\n",
                milliseconds(started),changed.size(),triangle_count,workers);
            built_packets+=changed.size();built_triangles+=triangle_count;
        }
        const auto first_packet=packets.size();
        for(const auto& packet:prepared->packets) {
            if(!direct)append_prepared_mesh(scene,*packet,!parallel_edges);
            packets.push_back(packet);
        }
        if (component.source_kind == ComponentSourceKind::Part) {
            // A Part's built-in Origin is defined by its persisted document
            // identity and occurrence placement, just like this Assembly's
            // own Origin. It is independent of the calculated solid cache.
            if(same_frame&&old->origin)prepared->origin=old->origin;
            else {
                document::PartDocument origin;origin.document_id=component.source_document_id;
                auto packet=std::make_shared<kernel::ViewerMesh>();
                append_occurrence_mesh(*packet,origin.origin_viewer_mesh(),component);
                prepared->origin=std::move(packet);
            }
            if(!direct)append_prepared_mesh(scene,*prepared->origin,!parallel_edges);
            packets.push_back(prepared->origin);
        }
        if(separate_frames) {
            if(same_source&&old->completed_frames) {
                prepared->completed_frames=old->completed_frames;
                ++reused_frame_sets;
            } else {
                auto bounds=std::make_shared<decltype(prepared->frames)>(prepared->frames);
                if(prepared->origin)
                    for(const auto& [key,frame]:prepared->origin->annotation_frames)(*bounds)[key]=frame;
                std::vector<const kernel::ViewerMesh*> samples;
                for(auto i=first_packet;i<packets.size();++i)samples.push_back(packets[i].get());
                kernel::include_object_samples(*bounds,samples);
                prepared->completed_frames=std::move(bounds);
            }
        }
        const auto& frames=separate_frames?*prepared->completed_frames:prepared->frames;
        for(const auto& [key,frame]:frames)scene.annotation_frames[key]=frame;
        if(!separate_frames&&prepared->origin)
            for(const auto& [key,frame]:prepared->origin->annotation_frames)scene.annotation_frames[key]=frame;
        next.emplace(component.occurrence_id,std::move(prepared));
    }
    const auto build_datums=[&](double size) {
        // A mate can reference the owning Assembly's datums, not just components.
        auto datums = origin_viewer_mesh(size);
        append_viewer_mesh(datums, construction_viewer_mesh());
        for(const auto& weld:welds)if(!weld.suppressed&&weld.interface_only&&weld.route) {
            for(const auto& line:weld.route->outline) {
                kernel::ViewerEdge edge;edge.points=line;
                edge.reference.owner_id="assembly-weld:"+weld.id;edge.display_owner_id=weld.id;
                datums.edges.push_back(std::move(edge));
            }
        }
        for(const auto& weld:welds)if(!weld.suppressed&&weld.spots) {
            for(auto& edge:spot_wires(weld)) {
                edge.reference.owner_id="assembly-weld:"+weld.id;
                datums.edges.push_back(std::move(edge));
            }
        }
        for(const auto& weld:welds)if(!weld.suppressed&&weld.solid) {
            auto deposit=weld.solid->get().mesh;
            for(auto& edge:deposit.edges) {
                edge.reference={"assembly-weld:"+weld.id,{},{}};
                edge.display_owner_id=weld.id;
            }
            // Presentation tag only. An empty semantic key cannot become a
            // persistent face reference to an unowned fragment of the deposit.
            deposit.triangle_references.assign(deposit.triangles.size()/3,
                kernel::FaceReference{"assembly-weld:"+weld.id,{},{}});
            append_viewer_mesh(datums,std::move(deposit));
        }
        return datums;
    };
    if(direct) {
        const auto size=document::detail::viewer_bounds_diagonal([&](auto sample,const auto& include) {
            for(const auto& packet:packets)sample(*packet,include);
        });
        auto prefix=std::make_shared<const kernel::ViewerMesh>(build_datums(size));
        for(const auto& [key,frame]:prefix->annotation_frames)scene.annotation_frames[key]=frame;
        packets.insert(packets.begin(),std::move(prefix));
    }
    const auto copy_edges=[&] {
        // Both immutable input streams keep their original packet/edge order.
        // Resize before launching workers. Each worker writes disjoint element
        // ranges and never resizes a vector or changes topology/placement/frames.
        // Join before any datum/bounds/picking consumer observes the scene.
        const auto copy_started=now();
        struct EdgeRange {
            const std::vector<kernel::ViewerEdge>* source;
            std::vector<kernel::ViewerEdge>* target;
            std::size_t target_first,first,last;
        };
        std::vector<EdgeRange> ranges;ranges.reserve(packets.size()*2);
        std::size_t total{};
        const auto inventory=[&](auto& target,auto edges) {
            std::size_t count{};
            for(const auto& packet:packets) {
                const auto& input=edges(*packet);
                if(!input.empty())ranges.push_back({&input,&target,count,total,total+input.size()});
                count+=input.size();total+=input.size();
            }
            target.resize(count);
        };
        inventory(scene.edges,[](const auto& packet)->const auto&{return packet.edges;});
        inventory(scene.original_references.edges,[](const auto& packet)->const auto&{return packet.original_references.edges;});
        const auto workers=std::min<std::size_t>(total,std::clamp(std::thread::hardware_concurrency(),2u,4u));
        const auto copy=[&](std::size_t worker) {
            const auto first=total*worker/workers,last=total*(worker+1)/workers;
            for(const auto& range:ranges) {
                if(range.last<=first)continue;
                if(range.first>=last)break;
                const auto begin=std::max(first,range.first),end=std::min(last,range.last);
                std::copy_n(range.source->begin()+(begin-range.first),end-begin,
                    range.target->begin()+range.target_first+(begin-range.first));
            }
        };
        std::vector<std::future<void>> pending;
        for(std::size_t worker=1;worker<workers;++worker)
            pending.push_back(std::async(std::launch::async,copy,worker));
        if(workers)copy(0);
        for(auto& task:pending)task.get();
        if(profile)std::fprintf(stderr,"Native IO Assembly parallel edge copy=%.3f ms display=%zu reference=%zu\n",
            milliseconds(copy_started),scene.edges.size(),scene.original_references.edges.size());
    };
    if(direct) {
        auto pending=std::async(std::launch::async,copy_edges);
        for(const auto& packet:packets)append_prepared_mesh(scene,*packet,false);
        pending.get();
    } else if(parallel_edges)copy_edges();
    if(incremental){std::lock_guard lock(scene_cache_->mutex);scene_cache_->occurrences=std::move(next);}
    const auto component_dimension_count=scene.dimensions.size();
    const auto components_ms=milliseconds(components_started);
    const auto datums_started=now();
    kernel::ViewerMesh datums;
    if(!direct)datums=build_datums(zima::document::viewer_mesh_bounds_diagonal(scene));
    const auto find_plane = [&](const MateReference& reference)
        -> std::optional<ResolvedPlane> {
        // The occurrence is fixed for this witness, even when its face is
        // near the end of a large indexed triangle stream.
        const auto occurrence=reference.instance_path.encoded();
        for(const auto* geometry:{&scene.original_references,&datums.original_references}) {
            const auto found=std::ranges::find_if(geometry->triangle_references,[&](const auto& face) {
                return face.instance_path==occurrence&&face.owner_id==reference.owner_id&&face.semantic_key==reference.semantic_key;
            });
            if(found==geometry->triangle_references.end())continue;
            const auto surface=found->surface?found->surface:found->contour_surface;
            if(!surface||surface->kind!=kernel::SurfaceGeometry::Kind::Plane)continue;
            ResolvedPlane result{surface->origin,scaled(surface->axis,surface->reversed?-1.:1.)};
            const auto& path=reference.instance_path.occurrence_ids;
            std::vector<ComponentPlacement> placements;
            if(!path.empty()) {
                const auto* root=find_occurrence(path.front());if(!root)return std::nullopt;
                placements.push_back(root->placement);const auto* children=&root->nested_snapshot;
                for(std::size_t i=1;i<path.size();++i) {
                    const auto child=std::ranges::find(*children,path[i],&OccurrenceSnapshot::occurrence_id);
                    if(child==children->end())return std::nullopt;
                    placements.push_back(child->placement);children=&child->children;
                }
            }
            for(auto p=placements.rbegin();p!=placements.rend();++p) {
                result.point=transform_point(result.point,*p);result.normal=transform_direction(result.normal,*p);
            }
            return result;
        }
        return std::nullopt;
    };
    // Embedded placement-reference rows (PartOccurrence::placement_references,
    // the Python-style per-component reference table) get a 3D dimension
    // overlay -- witness/line/value construction using find_axis/find_plane
    // -- giving interactive-viewer parity (double-click to open Properties,
    // drag to adjust). The dimension's semantic key encodes the owning
    // occurrence + row index so a double click / drag site can look the row
    // back up without a separate top-level id:
    // "placement-reference:<occurrence_id>:<row_index>".
    for (const auto& component : components) {
        for (std::size_t index = 0; index < component.placement_references.size();
             ++index) {
            const auto& row = component.placement_references[index];
            // Ordinary Assembly manipulation is an explicitly bounded driving
            // dimension. A free coaxial joint belongs to mechanism control.
            if(!displays_dimension(row))continue;
            zima::kernel::ViewerDimension dimension;
            dimension.reference = {document_id,
                "placement-reference:" + component.occurrence_id + ":" +
                    std::to_string(index), {}};
            if (row.mate_type == MateKind::PlaneCoincident) {
                const auto moving = find_plane(row.component_reference);
                const auto target = find_plane(row.target_reference);
                if (!moving || !target) continue;
                const auto& normal = target->normal;
                const zima::kernel::Vec3 basis = std::abs(normal.x) < 0.9
                    ? zima::kernel::Vec3{1.0, 0.0, 0.0}
                    : zima::kernel::Vec3{0.0, 1.0, 0.0};
                auto side = cross(normal, basis);
                const double side_length = length(side);
                side = {side.x * 10.0 / side_length, side.y * 10.0 / side_length,
                        side.z * 10.0 / side_length};
                // Face vertices can be displaced tangentially. Project one
                // anchor onto the other plane so the annotation measures only
                // normal separation and all its geometry lies in one plane.
                const auto separation = dot(subtract(moving->point,target->point),normal);
                const auto projected = subtract(moving->point,scaled(normal,separation));
                dimension.witness_first = projected;
                dimension.witness_second = moving->point;
                dimension.line_first = add(projected,side);
                dimension.line_second = {moving->point.x + side.x,
                                         moving->point.y + side.y,
                                         moving->point.z + side.z};
                dimension.value = row.offset;
                dimension.label_prefix.clear();
                // The measured direction and the deliberately chosen side
                // offset define one stable dimension plane.  Do not leave
                // the default global-Z plane on an arbitrarily oriented mate.
                dimension.plane_normal = cross(normal, side);
            } else if (row.mate_type == MateKind::PlaneAngle) {
                const auto moving = find_plane(row.component_reference);
                const auto target = find_plane(row.target_reference);
                if (!moving || !target) continue;
                dimension.witness_first = target->point;
                dimension.witness_second = target->point;
                const auto ray=scaled(target->normal,row.flip?-1.0:1.0);
                dimension.line_first = add(target->point,scaled(ray,30));
                dimension.line_second = {
                    target->point.x + moving->normal.x * 30.0,
                    target->point.y + moving->normal.y * 30.0,
                    target->point.z + moving->normal.z * 30.0};
                dimension.value = row.offset;
                dimension.label_prefix.clear();
                dimension.unit_suffix = " °";
                dimension.kind = zima::kernel::ViewerDimensionKind::Angular;
                dimension.sweep_degrees = row.offset;
                const auto orientation=angular_orientation_axis(*this,&component,row,target->normal,{&scene.original_references,&datums.original_references},true);
                auto normal=cross(ray,moving->normal);
                if(length(normal)<1e-10)normal=orientation;
                else if(dot(normal,orientation)<0)normal=scaled(normal,-1);
                dimension.plane_normal=normal;
                // Presentation only: anchor the plane-angle arc at the existing
                // hinge, without altering any placement equation or parameter.
                Vec3 center = target->point;
                bool hinge = false;
                for (const auto& reference : component.placement_references) {
                    if (reference.mate_type != MateKind::AxisCoincident) continue;
                    const auto resolved=resolve_axis(reference.target_reference);
                    if(resolved.status!=MateStatus::Valid)continue;
                    const auto& axis=resolved.axis;
                    if(length(axis.direction)>1e-12 && length(normal)>1e-12 &&
                        length(cross(axis.direction,normal))<=1e-6*length(axis.direction)*length(normal)) {
                        center=axis.point;hinge=true;
                    }
                    if (hinge) break;
                }
                if (!hinge) {
                    const auto first = scaled(target->normal, 1/length(target->normal));
                    const auto second = scaled(moving->normal, 1/length(moving->normal));
                    const auto middle = scaled(add(target->point, moving->point), .5);
                    const double cosine = dot(first, second), determinant = 1-cosine*cosine;
                    if (determinant > 1e-12) {
                        const double a = dot(first, subtract(target->point, middle));
                        const double b = dot(second, subtract(moving->point, middle));
                        center = add(middle, add(scaled(first,(a-cosine*b)/determinant),
                                                 scaled(second,(b-cosine*a)/determinant)));
                    }
                }
                const auto first_ray = cross(normal, ray);
                const auto second_ray = cross(normal, moving->normal);
                if (length(first_ray)>1e-12 && length(second_ray)>1e-12) {
                    dimension.witness_first = dimension.witness_second = center;
                    dimension.line_first = add(center, scaled(first_ray,30/length(first_ray)));
                    dimension.line_second = add(center, scaled(second_ray,30/length(second_ray)));
                    dimension.rotation_handle = hinge && !component.grounded &&
                        !component.suppressed && !row.offset_locked && (row.lower_limit||row.upper_limit);
                }
            } else {
                continue;
            }
            if(dimension.rotation_handle) {
                auto handle=dimension;
                handle.motion_lower_limit=row.lower_limit;handle.motion_upper_limit=row.upper_limit;
                handle.reference.semantic_key+=":handle";
                scene.dimensions.push_back(std::move(handle));
                dimension.rotation_handle=false;
            }
            if(row.mate_type==MateKind::PlaneAngle)dimension.sweep_degrees=std::clamp(row.offset,-360.,360.);
            if(row.mate_type!=MateKind::AxisCoincident && std::abs(row.offset)>visible_placement_dimension_epsilon)
                scene.dimensions.push_back(std::move(dimension));
        }
    }
    detail::validate_scene_cut_targets(*this, [&](const auto& target) {
        return std::ranges::any_of(scene.original_references.triangle_references,
            [&](const auto& reference) { return reference == target; });
    });
    detail::validate_scene_alignment(scene.triangles.size(), scene.triangle_references.size(), false);
    detail::validate_scene_alignment(scene.original_references.triangles.size(),
        scene.original_references.triangle_references.size(), true);
    // Keep ordered immutable leaves for a parent Assembly. Only native
    // composed snapshots certify these packets as their current geometry.
    std::vector<std::shared_ptr<const kernel::ViewerMesh>> composition;
    if(!direct)composition.push_back(std::make_shared<const kernel::ViewerMesh>(datums));
    composition.insert(composition.end(),packets.begin(),packets.end());
    if(scene.dimensions.size()>component_dimension_count) {
        auto dimensions=std::make_shared<kernel::ViewerMesh>();
        dimensions->dimensions.assign(scene.dimensions.begin()+component_dimension_count,scene.dimensions.end());
        composition.push_back(std::move(dimensions));
    }
    zima::kernel::ViewerMesh result = std::move(datums);
    // The intermediate scene is complete and no longer read. Transfer its
    // owned vectors instead of copying every occurrence packet twice.
    if(direct)result=std::move(scene);
    else append_viewer_mesh(result,std::move(scene));
    zima::document::PartDocument frame_source;frame_source.constructions=constructions;frame_source.sketches=sketches;frame_source.history=sketch_containers;
    for(const auto& cut:cuts)frame_source.history.push_back(cut.definition);
    const auto datums_ms=milliseconds(datums_started);
    const auto envelopes_started=now();
    if(separate_frames) {
        auto& root=result.annotation_frames[{}];
        if(!root.valid)root=kernel::model_envelope(result);
        kernel::include_object_samples(result.annotation_frames,std::array{packets.front().get()});
        if(profile)std::fprintf(stderr,"Assembly completed occurrence frames reused=%zu\n",reused_frame_sets);
    } else result.annotation_frames=zima::document::part_annotation_envelopes(frame_source,result);
    if(incremental)result.assembly_packets=std::move(composition);
    if(std::getenv("ZIMA_CPP_PROFILE_COMMAND"))std::fprintf(stderr,
        "Assembly occurrence preparation document=%s reused_packets=%zu built_packets=%zu reused_triangles=%zu built_triangles=%zu\n",
        document_id.c_str(),reused_packets,built_packets,reused_triangles,built_triangles);
    if(profile)std::fprintf(stderr,
        "Native IO Assembly scene total=%.3f ms components=%.3f ms component_frames=%.3f ms datums=%.3f ms final_envelopes=%.3f ms occurrences=%zu triangles=%zu\n",
        milliseconds(started),components_ms,component_frames_ms,datums_ms,milliseconds(envelopes_started),components.size(),result.triangles.size()/3);
    return result;
}

zima::kernel::ViewerMesh AssemblyDocument::build_scene_with_part_override(
    const std::string& occurrence_id,
    zima::kernel::BodySnapshot calculated_source) const {
    auto transient = *this;
    const auto found = std::find_if(
        transient.components.begin(), transient.components.end(),
        [&](const PartOccurrence& occurrence) {
            return occurrence.occurrence_id == occurrence_id;
        });
    if (found == transient.components.end()) {
        throw std::invalid_argument("Rollback occurrence does not exist in Assembly");
    }
    found->calculated_source = std::move(calculated_source);
    return transient.build_scene();
}

bool AssemblyDocument::owns_component_result(const std::string& id) const {
    const auto component=std::ranges::find(components,id,&PartOccurrence::occurrence_id);
    return component!=components.end() && (component->derived_copy ||
        std::ranges::any_of(cuts,[&](const auto& cut) {
            return !cut.definition.suppressed &&
                !(cut.definition.feature_kind==document::FeatureKind::Feature&&cut.definition.feature.sketch_only()) &&
                std::ranges::find(cut.target_occurrence_ids,id)!=cut.target_occurrence_ids.end();
        }));
}

void AssemblyDocument::hydrate_sources(const std::filesystem::path& path, const SourceResolver& resolver,
        const LoadedPartSink& retain_part, const LoadedAssemblySink& retain_assembly) {
    const bool profile=std::getenv("ZIMA_CPP_PROFILE_NATIVE_IO")!=nullptr;
    const auto now=[profile]{return profile?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};};
    const auto milliseconds=[&](auto begin){return std::chrono::duration<double,std::milli>(now()-begin).count();};
    const auto started=now();
    double part_read_ms=0,part_source_ms=0,nested_read_ms=0,nested_scene_ms=0;
    std::set<std::string> visiting;
    std::map<std::pair<std::filesystem::path,std::string>,PartOccurrence> sources;
    using SourceKey=std::pair<std::filesystem::path,std::string>;
    const auto source_file=[](const PartOccurrence& component,const std::filesystem::path& owner_path) {
        auto file=component.source_path;
        if(!file.empty()&&file.is_relative())file=owner_path.parent_path()/file;
        if(!file.empty())file=std::filesystem::absolute(file).lexically_normal();
        return file;
    };
    struct PartRead {
        LoadedPartSource source;
        double read_ms{},source_ms{};
    };
    const auto read_part=[&,retain=bool(retain_part)](const SourceKey& key) {
        const auto read_started=now();
        PartRead measured;
        auto& result=measured.source;result.path=key.first;
        if(retain)result.modified=std::filesystem::last_write_time(key.first);
        result.document=document::PartDocument::load(key.first,&result.boundaries,retain?&result.native_cache:nullptr);
        auto& part=result.document;
        if(part.document_id!=key.second) {
            bool found=false;
            for(const auto& [id,packet]:part.family.evaluated)if(packet->at("document_id")==key.second) {
                part=document::PartDocument::from_serialized(*packet,&result.boundaries);
                result.native_cache.reset();found=true;break;
            }
            if(!found)throw std::runtime_error("Part source document identity mismatch");
        }
        if(result.boundaries.empty()&&!part.kernel_operations().empty())
            throw std::runtime_error("Native Part source has no saved calculated geometry: "+document::path_to_utf8(key.first));
        measured.read_ms=milliseconds(read_started);
        const auto source_started=now();
        auto body=document::component_source(part,result.boundaries);
        body.body_boundaries.clear();body.body_inputs.clear();result.geometry=std::move(body);
        measured.source_ms=milliseconds(source_started);
        return measured;
    };
    // Bound both concurrent parsing and completed-but-unconsumed documents.
    // Open-document resolution, native read capture and ownership transfer stay
    // on the caller. Workers only read independent closed native Part files.
    unsigned read_count=std::clamp(std::thread::hardware_concurrency()/2,1u,4u);
    if(const auto* value=std::getenv("ZIMA_NATIVE_SOURCE_READ_THREADS")) {
        const auto requested=std::strtol(value,nullptr,10);
        if(requested>=1&&requested<=4)read_count=static_cast<unsigned>(requested);
    }
    struct PendingPart { PartOccurrence occurrence;std::future<PartRead> read; };
    std::map<SourceKey,PendingPart> pending_parts;
    const auto prefetch_parts=[&](const AssemblyDocument& owner,
            const std::filesystem::path& owner_path,std::size_t first) {
        auto i=first;
        for(;i<owner.components.size()&&pending_parts.size()<read_count;++i) {
            const auto& component=owner.components[i];
            // Do not read ahead across a subassembly's depth-first dependency
            // traversal. Keep at most read_count unique Parts in flight.
            if(component.source_kind!=ComponentSourceKind::Part)break;
            if(component.derived_copy)continue;
            const auto file=source_file(component,owner_path);
            const SourceKey key{file,component.source_document_id};
            if(sources.contains(key)||pending_parts.contains(key))continue;
            document::NativeReadCapture::observe(file);
            auto source=component;source.source_path=file;source.source_missing=false;
            if(resolver&&resolver(source)) {
                sources.emplace(key,std::move(source));continue;
            }
            if(file.empty()||!std::filesystem::is_regular_file(file)) {
                source.calculated_source={};source.nested_snapshot.clear();source.source_missing=true;
                sources.emplace(key,std::move(source));continue;
            }
            pending_parts.emplace(key,PendingPart{std::move(source),
                std::async(read_count>1?std::launch::async:std::launch::deferred,read_part,key)});
        }
        return i;
    };
    const auto hydrate=[&](const auto& self,AssemblyDocument& owner,const std::filesystem::path& owner_path)->void {
        if(visiting.size()>=256 || !visiting.insert(owner.document_id).second)
            throw std::runtime_error("Cyclic Assembly source dependency");
        // Refill a freed slot before waiting for the next Part. The cursor
        // stays local to this owner and never rescans repeated occurrences.
        std::size_t next_read{};
        for(std::size_t component_index=0;component_index<owner.components.size();++component_index) {
            auto& component=owner.components[component_index];
            const auto file=source_file(component,owner_path);
            document::NativeReadCapture::observe(file);
            const bool preserve_result = owner.owns_component_result(component.occurrence_id);
            if(component.derived_copy) {
                auto check=component;
                component.source_missing=!component.derived_copy && (file.empty() || !std::filesystem::is_regular_file(file)) && !(resolver && resolver(check));
                continue;
            }
            const auto key=std::pair{file,component.source_document_id};
            if(component.source_kind==ComponentSourceKind::Part&&pending_parts.size()<read_count)
                next_read=prefetch_parts(owner,owner_path,std::max(component_index,next_read));
            if(!sources.contains(key)) {
                const auto pending=pending_parts.find(key);
                auto source=pending!=pending_parts.end()?std::move(pending->second.occurrence):component;
                source.source_path=file;
                source.source_missing=false;
                if(pending!=pending_parts.end()||!(resolver && resolver(source))) {
                    if(pending==pending_parts.end()&&(file.empty() || !std::filesystem::is_regular_file(file))) {
                        source.calculated_source={};source.nested_snapshot.clear();source.source_missing=true;
                    } else if(component.source_kind==ComponentSourceKind::Part) {
                        auto measured=pending!=pending_parts.end()?pending->second.read.get():read_part(key);
                        if(pending!=pending_parts.end())pending_parts.erase(pending);
                        part_read_ms+=measured.read_ms;part_source_ms+=measured.source_ms;
                        auto loaded=std::move(measured.source);
                        const auto& part=loaded.document;
                        source.calculated_source=loaded.geometry;
                        source.source_name=part.name;
                        source.nested_snapshot.clear();
                        source.body_color=part.body_color;source.face_colors=part.face_colors;
                        source.appearance=document::component_appearance(part);
                        capture_part_mass(source,part);
                        capture_gear_source(source,part);
                        if(retain_part)retain_part(std::move(loaded));
                    } else {
                        const auto modified=retain_assembly?std::filesystem::last_write_time(file):std::filesystem::file_time_type{};
                        const auto nested_read_started=now();
                        auto nested=AssemblyDocument::load(file,{},false);
                        if(nested.document_id!=component.source_document_id) {
                            bool found=false;
                            for(const auto& [id,packet]:nested.family.evaluated)
                                if(packet->at("document_id")==component.source_document_id) {
                                    nested=AssemblyDocument::from_serialized(*packet);found=true;break;
                                }
                            if(!found)throw std::runtime_error("Assembly source document identity mismatch");
                        }
                        nested_read_ms+=milliseconds(nested_read_started);
                        self(self,nested,file);
                        const auto nested_scene_started=now();
                        const auto stamp=retain_assembly?"assembly-display:"+component.source_document_id+
                            ":file:"+std::to_string(modified.time_since_epoch().count()):std::string{};
                        const auto loaded=create_assembly_occurrence(component.name,component.source_document_id,file,nested,stamp);
                        source.source_name=nested.name;
                        source.calculated_source=loaded.calculated_source;
                        source.nested_snapshot=loaded.nested_snapshot;
                        capture_nested_mass(source,nested);
                        nested_scene_ms+=milliseconds(nested_scene_started);
                        if(retain_assembly)retain_assembly({file,modified,std::move(nested)});
                    }
                }
                sources.emplace(key,std::move(source));
            }
            const auto& source=sources.at(key);
            component.source_missing=source.source_missing;
            component.source_name=source.source_name;
            if (preserve_result) continue;
            component.calculated_source=source.calculated_source;
            component.gear_source=source.gear_source;
            component.nested_snapshot=source.nested_snapshot;
            component.body_color=source.body_color;component.face_colors=source.face_colors;
            component.appearance=source.appearance;component.density_kg_mm3=source.density_kg_mm3;
            component.mass_volume_mm3=source.mass_volume_mm3;component.nested_mass_kg=source.nested_mass_kg;
            // An unmodified occurrence's input is its current native source,
            // shared by all reference-only history boundaries. The saved input
            // map retains boundary membership, not another copy of that source.
            for(auto& cut:owner.cuts)
                if(auto input=cut.input_component_bodies.find(component.occurrence_id);
                        input!=cut.input_component_bodies.end())
                    input->second=component.calculated_source;
        }
        detail::invalidate_detached_welds(owner);
        visiting.erase(owner.document_id);
    };
    hydrate(hydrate,*this,path);
    if(profile)std::fprintf(stderr,
        "Native IO Assembly hydration total=%.3f ms part_read=%.3f ms part_source=%.3f ms nested_read=%.3f ms nested_scene=%.3f ms sources=%zu read_threads=%u\n",
        milliseconds(started),part_read_ms,part_source_ms,nested_read_ms,nested_scene_ms,sources.size(),read_count);
    native_source_path=path;
}

AssemblyDocument AssemblyDocument::load(const std::filesystem::path& path, const SourceResolver& resolver,
        bool resolve_sources, const LoadedPartSink& retain_part, const LoadedAssemblySink& retain_assembly) {
    document::NativeReadCapture::observe(path);
    const auto ini = read_ini(path);
    const auto payload_version=AssemblyFormatConversion::payload_version(ini_value(ini,"Document","format_version"));
    if (ini_value(ini, "Document", "type") != "assembly") {
        throw std::runtime_error("Unsupported ZIMA-CAD Assembly document format");
    }
    const auto root_section = "Container." +
        ini_value(ini, "Document", "document_id");
    const auto assembly_json = ini_value(ini, root_section, "param.cpp_assembly");
    if (assembly_json.empty()) {
        throw std::runtime_error("Assembly INI is missing its root Container data");
    }
    nlohmann::json root;
    try {
        auto storage=nlohmann::json::parse(assembly_json);
        // A retained 42/56 Assembly has a direct native payload. Only that
        // version may omit the cache envelope. Both forms go through the
        // same path mapping and complete structural validation below.
        if(payload_version==56&&storage.value("format","")=="zima-cad-cpp"&&
           storage.value("type","")=="assembly"&&storage.at("format_version")==56)
            root=std::move(storage);
        else root=zima::document::unpack_cache_storage(std::move(storage));
    } catch (const nlohmann::json::exception&) {
        throw std::runtime_error("Assembly INI contains invalid Container data");
    }
    if(root.at("format_version")!=payload_version)throw std::runtime_error("Invalid Assembly Container data");
    map_component_paths(root, path);
    auto document=from_serialized(root);
    document.native_source_path=path;
    if(resolve_sources)document.hydrate_sources(path,resolver,retain_part,retain_assembly);
    return document;
}
AssemblyDocument AssemblyDocument::from_serialized(const nlohmann::json& root) {
    const auto conversion=AssemblyFormatConversion::plan(root);
    conversion.validate_source(root);
    if (root.value("format", "") != "zima-cad-cpp" ||
        root.value("type", "") != "assembly") {
        throw std::runtime_error("Invalid Assembly Container data");
    }
    std::map<std::string,zima::kernel::BodySnapshot> operation_geometries;
    std::set<std::string> loading_geometries;
    const auto load_geometry=[&](const auto& self,const std::string& id)->zima::kernel::BodySnapshot {
        if(const auto found=operation_geometries.find(id);found!=operation_geometries.end())return found->second;
        if(loading_geometries.size()>=256||!loading_geometries.insert(id).second)
            throw std::runtime_error("Cyclic Assembly source geometry");
        const auto& packet=root.at("operation_geometries").at(id);
        std::map<std::string,zima::kernel::BodySnapshot> outputs;
        for(const auto& [child,reference]:packet.at("source_outputs").items())
            outputs.emplace(child,self(self,reference.get<std::string>()));
        auto body=zima::document::load_body_result(packet,std::move(outputs));
        zima::kernel::BodySnapshot result(std::move(body));
        operation_geometries.emplace(id,result);
        loading_geometries.erase(id);
        return result;
    };
    AssemblyDocument document;
    document.mechanisms=detail::mechanisms_from_json(root.at("mechanisms"),conversion.source_version);
    if(conversion.source_version>=68)document.fem_studies=root.at("fem_studies").get<std::vector<FemStudy>>();
    else if(conversion.source_version>=58)for(auto study:root.at("fem_studies")) {
        // Keep all pre-existing studies mechanically identical until opt-in.
        if(conversion.source_version<67)study["welds"]=nlohmann::json::array();
        else for(auto& selection:study.at("welds"))selection["spot"]=false;
        document.fem_studies.push_back(study.get<FemStudy>());
    }
    // Explicit 64 -> 65 conversion, preserving all existing FEM and mate records.
    // 78 -> 79. Earlier Assemblies have no frame associations.
    if(root.contains("frame_copy_origins")){
        const auto& links=root.at("frame_copy_origins");
        if(conversion.source_version<82||!links.is_object())throw std::runtime_error("Invalid Assembly Container data");
        links.get_to(document.frame_copy_origins);
        for(const auto& [copy,origin]:document.frame_copy_origins)
            if(copy.empty()||origin.empty()||document.frame_copy_origins.contains(origin))
                throw std::runtime_error("Invalid Assembly Container data");
    }
    if(conversion.source_version>=79&&root.contains("frames"))document.frames=detail::read_frames(root.at("frames"),conversion.source_version);
    if(conversion.source_version>=65)document.sketch_trusses=document::read_truss_studies(root.at("sketch_truss"),true,conversion.source_version);
    else document.sketch_trusses.clear();
    // Older Assemblies have no deposits. Retain the entire authored history.
    if(conversion.source_version>=66)
        document.welds=detail::load_welds(root.at("welds"),conversion.source_version,[&](const auto& id){return load_geometry(load_geometry,id);});
    else document.welds.clear();
    conversion.initialize_extension(document);
    validate_fem_studies(document.fem_studies);
    document.document_id = root.at("document_id").get<std::string>();
    document.name = root.at("name").get<std::string>();
    const auto& cursor=root.at("history_cursor");
    if(!cursor.is_number_integer())throw std::runtime_error("Invalid Assembly Container data");
    document.history_cursor=cursor.get<std::size_t>();
    if(!root.at("history_order").is_array())throw std::runtime_error("Invalid Assembly Container data");
    for(const auto& entry:root.at("history_order")) {
        const auto kind=entry.at("kind").get<std::string>();
        const auto type=kind=="component"?HistoryKind::Component:kind=="sketch"?HistoryKind::Sketch:
            kind=="cut"?HistoryKind::Cut:kind=="construction"?HistoryKind::Construction:kind=="weld"?HistoryKind::Weld:
            throw std::runtime_error("Invalid Assembly Container data");
        document.history_order.push_back({type,entry.at("id").get<std::string>()});
    }
    if(document.history_cursor>document.history_order.size())throw std::runtime_error("Invalid Assembly Container data");
    document.user_parameters =
        root.at("user_parameters").get<std::map<std::string, std::string>>();
    document.user_parameter_order =
        root.at("user_parameter_order").get<std::vector<std::string>>();
    document.user_parameter_labels = root.at("user_parameter_labels").get<
        decltype(document.user_parameter_labels)>();
    document.user_parameter_values = root.at("user_parameter_values").get<
        decltype(document.user_parameter_values)>();
    document.relations = root.at("relations").get<std::string>();
    static_cast<void>(zima::document::RelationProgram(document.relations));
    document.document_units = root.at("document_units").get<decltype(document.document_units)>();
    document.document_precision = root.at("document_precision").get<decltype(document.document_precision)>();
    document.family=zima::document::family_document_from_json(root.at("family"));
    document.cfd_studies=zima::document::read_cfd_studies(root,conversion.source_version>=76);
    document.family_table = root.at("family_table").get<std::string>();
    document.named_views = root.value("named_views", std::string("[]"));
    document.sketch_views = zima::document::parse_sketch_views(root.value("sketch_views", std::string("{}")));
    static_cast<void>(zima::document::parse_named_views(document.named_views));
    document.sections=zima::document::parse_sections(root.value("sections",nlohmann::json::array()).dump());
    document.renders=root.at("renders").get<std::vector<zima::document::RenderScene>>();
    zima::document::validate_render_scenes(document.renders);
    if(conversion.source_version>=87)document.exploded_views=read_explosions(root.at("explosions").dump());
    // 87 -> 88. No grouping is inferred from old occurrence order.
    if(conversion.source_version>=88)document.feature_groups=zima::document::read_feature_groups(root.at("feature_groups"));
    else document.feature_groups.clear();
    if(conversion.source_version>=86&&root.contains("tolerances"))zima::document::load_tolerances(root.at("tolerances").dump(),document.tolerance_studies,conversion.source_version>=87?&document.manufacturing_tolerance:nullptr);
    document.measurements=zima::document::parse_measurements(root.value("measurements",nlohmann::json::array()).dump());
    document.symbol_annotations=symbols::placements_from_json(root.value("symbol_annotations",nlohmann::json::array()));
    document.dimension_layouts=zima::document::dimension_layouts_from_json(root.value("dimension_layouts",nlohmann::json::array()));
    document.dimension_identifiers = zima::document::DimensionIdentifiers::from_serialized(root.at("dimension_identifiers").dump());
    for (const auto& value : root.at("sketches")) {
        document.sketches.push_back(zima::sketcher::Sketch::from_serialized(
            value.get<std::string>()));
    }
    for(const auto& value:root.at("sketch_containers")) {
        zima::document::HistoryContainer container;
        container.feature_kind=zima::document::FeatureKind::Sketch;
        value.at("id").get_to(container.id);value.at("feature_id").get_to(container.feature_id);
        value.at("feature_parent_id").get_to(container.feature_parent_id);
        value.at("name").get_to(container.name);value.at("suppressed").get_to(container.suppressed);
        value.at("placement").get_to(container.placement);value.at("value_locks").get_to(container.value_locks);
        container.container_origin=zima::document::create_container_origin(container.id);
        document.sketch_containers.push_back(std::move(container));
    }
    for (const auto& value : root.at("cuts")) {
        AssemblyCut cut;
        auto& feature = cut.definition;
        feature.id = value.at("id").get<std::string>();
        feature.feature_id = value.at("feature_id").get<std::string>();
        feature.feature_parent_id =
            value.at("feature_parent_id").get<std::string>();
        feature.container_origin =
            zima::document::create_container_origin(feature.id);
        if (feature.feature_parent_id != feature.id) {
            throw std::runtime_error("Assembly cut feature parent is invalid");
        }
        feature.name = value.at("name").get<std::string>();
        const auto kind = value.at("kind").get<std::string>();
        feature.feature_kind = kind == "extrusion"
            ? zima::document::FeatureKind::Extrusion
            : kind == "revolution" ? zima::document::FeatureKind::Revolution
            : kind == "feature" ? zima::document::FeatureKind::Feature
            : throw std::runtime_error("Invalid Assembly cut kind");
        feature.combine_mode = zima::document::CombineMode::Subtract;
        feature.suppressed = value.at("suppressed").get<bool>();
        value.at("placement").get_to(feature.placement);
        value.at("value_locks").get_to(feature.value_locks);
        zima::document::load_profile_parameters(feature, value);
        if(is_reference_curve_feature(feature)) {
            feature.combine_mode=document::CombineMode::Add;
            cut.reference_result=document::load_body_result(value.at("reference_result"));
        }
        cut.target_occurrence_ids = value.at("targets").get<std::vector<std::string>>();
        cut.project_to_parts=conversion.source_version>=88&&value.value("project_to_parts",false);
        for (const auto& [occurrence_id, body] : value.at("input_component_bodies").items()) {
            cut.input_component_bodies.emplace(
                occurrence_id, zima::document::load_body_result(body));
        }
        auto wire = zima::document::load_viewer_reference_geometry(value.at("preview_wire"));
        validate_preview_wire(wire, feature.id);
        cut.preview_wire = std::move(wire.edges);
        if (feature.id.empty()) {
            throw std::runtime_error("Invalid Assembly cut definition");
        }
        document.cuts.push_back(std::move(cut));
    }
    document.constructions =
        zima::document::deserialize_construction_objects(
            root.at("constructions").dump());
    std::unordered_set<std::string> occurrence_ids;
    const auto appearance_images=zima::document::deserialize_surface_images(root.value("appearance_images",std::string("{}")));
    for (const auto& source : root.at("components")) {
        PartOccurrence component;
        component.occurrence_id = source.at("occurrence_id").get<std::string>();
        component.value_locks=source.value("value_locks",std::set<std::string>{});
        component.name = source.at("name").get<std::string>();
        component.source_document_id = source.at("source_document_id").get<std::string>();
        component.source_path = std::filesystem::u8path(source.at("source_path").get<std::string>());
        component.source_kind = source_kind_from_name(
            source.at("source_kind").get<std::string>());
        component.suppressed = source.at("suppressed").get<bool>();
        component.visible = source.at("visible").get<bool>();
        component.grounded = source.at("grounded").get<bool>();
        component.placement_valid=source.value("placement_valid",true);
        component.bom_ignore_variant = source.value("bom_ignore_variant",false);
        if(!source.at("derived_copy").is_null()) {
            component.derived_copy=source.at("derived_copy").get<document::DerivedCopyParameters>();
            component.copy_placement=source.at("copy_placement").get<document::Placement>();
        }
        if (component.occurrence_id.empty() || component.name.empty() ||
            component.source_document_id.empty() ||
            !occurrence_ids.insert(component.occurrence_id).second) {
            throw std::runtime_error("Assembly component identity is invalid");
        }
        component.placement=read_placement(source.at("placement"));
        // Versions through 62 have no authored positions.
        if(conversion.source_version>=63&&source.contains("positions")) {
            const auto& positions=source.at("positions");
            if(!positions.is_array())throw std::runtime_error("Invalid Assembly Container data");
            for(const auto& record:positions) {
                ComponentPosition item{record.at("id").get<std::string>(),record.at("name").get<std::string>(),
                    read_placement(record.at("placement")),{}};
                const auto& mates=record.at("mates");
                if(!mates.is_object())throw std::runtime_error("Invalid Assembly Container data");
                for(const auto& [id,v]:mates.items())
                    item.mates.emplace(id,PositionMateValue{mate_kind_from_name(v.at("kind").get<std::string>(),conversion.source_version),
                        v.at("offset").get<double>(),v.at("flip").get<bool>()});
                if(record.contains("references")) {
                    if(conversion.source_version<64||!record.at("references").is_array())
                        throw std::runtime_error("Invalid Assembly Container data");
                    for(const auto& r:record.at("references"))item.references.push_back(load_placement_reference(r,conversion.source_version));
                } else if(conversion.source_version>=64)
                    throw std::runtime_error("Invalid Assembly Container data");
                component.positions.push_back(std::move(item));
            }
            validate_positions(component);
        }
        for (const double value : {
                component.placement.x, component.placement.y, component.placement.z,
                component.placement.rotation_x, component.placement.rotation_y,
                component.placement.rotation_z}) {
            if (!std::isfinite(value)) {
                throw std::runtime_error("Assembly component placement must be finite");
            }
        }
        if(!source.at("operation_geometry").is_null()) component.calculated_source =
            load_geometry(load_geometry,source.at("operation_geometry").get<std::string>());
        if(source.contains("density_kg_mm3")&&!source.at("density_kg_mm3").is_null())component.density_kg_mm3=source.at("density_kg_mm3").get<double>();
        if(source.contains("nested_mass_kg")&&!source.at("nested_mass_kg").is_null())component.nested_mass_kg=source.at("nested_mass_kg").get<double>();
        component.mass_volume_mm3=source.value("mass_volume_mm3",0.0);
        for (const auto& snapshot : source.at("nested_snapshot")) {
            component.nested_snapshot.push_back(load_snapshot(snapshot));
        }
        validate_snapshot_list(component.nested_snapshot);
        if (component.source_kind == ComponentSourceKind::Part &&
            !component.nested_snapshot.empty()) {
            throw std::runtime_error("Part occurrence must not contain an Assembly snapshot");
        }
        for (const auto& reference : component.calculated_source->mesh.triangle_references) {
            if (component.source_kind == ComponentSourceKind::Part &&
                !reference.instance_path.empty()) {
                throw std::runtime_error("Source Part packet contains an occurrence path");
            }
        }
        for (const auto& reference : component.calculated_source->mesh
                 .original_references.triangle_references) {
            if (component.source_kind == ComponentSourceKind::Part &&
                !reference.instance_path.empty()) {
                throw std::runtime_error(
                    "Source Part reference packet contains an occurrence path");
            }
        }
        if (source.contains("placement_references")) {
            for (const auto& reference_json : source.at("placement_references")) {
                component.placement_references.push_back(
                    load_placement_reference(reference_json,conversion.source_version));
            }
            if (component.placement_references.size() > max_component_mates) {
                throw std::runtime_error(
                    "Assembly component placement reference row limit exceeded");
            }
        }
        if(conversion.source_version==63)
            for(auto& item:component.positions)expand_legacy_position(item,component);
        if(source.contains("active_position_id")) {
            if(conversion.source_version<64)throw std::runtime_error("Invalid Assembly Container data");
            component.active_position_id=source.at("active_position_id").get<std::string>();
        }
        validate_positions(component);
        if (source.contains("body_color_override") &&
            !source.at("body_color_override").is_null()) {
            component.body_color_override =
                source.at("body_color_override").get<std::string>();
        }
        component.body_color =
            source.value("body_color", std::string("#B9C2CC"));
        component.appearance = zima::document::deserialize_appearance(source.value("appearance",std::string("{}")),&appearance_images);
        if(source.contains("appearance_override") && !source.at("appearance_override").is_null()) component.appearance_override=zima::document::deserialize_appearance(source.at("appearance_override").get<std::string>(),&appearance_images);
        component.face_colors = source.value("face_colors",
            std::map<std::string, std::string>{});
        document.components.push_back(std::move(component));
    }
    if(root.contains("component_sets"))detail::read_sets(document,root.at("component_sets"));
    // 82 -> 83. Earlier documents always have explicit occurrence rows,
    // even if the list happens to equal the members of a complete frame.
    if(root.contains("frame_copy_sources")) {
        const auto& links=root.at("frame_copy_sources");
        if(conversion.source_version<83||!links.is_object())throw std::runtime_error("Invalid Assembly Container data");
        links.get_to(document.frame_copy_sources);
        for(const auto& [id,rows]:document.frame_copy_sources) {
            const auto* copy=document.find_occurrence(id);
            if(!copy||!copy->derived_copy||!follows_frame(document,rows))
                throw std::runtime_error("Invalid Assembly Container data");
            // Failed edits keep the previous published occurrences for repair.
            const bool failed=std::ranges::any_of(rows,[&](const auto& row) {
                const auto* f=source_frame(document,row);return f&&f->unresolved;
            });
            if(!failed&&expand_frame_sources(document,rows)!=copy->derived_copy->source_ids)
                throw std::runtime_error("Invalid Assembly Container data");
        }
    }
    for (const auto& source : root.at("dependencies")) {
        ComponentDependency dependency;
        dependency.dependency_id = source.at("dependency_id").get<std::string>();
        dependency.dependent_occurrence_id =
            source.at("dependent_occurrence_id").get<std::string>();
        dependency.prerequisite_occurrence_id =
            source.at("prerequisite_occurrence_id").get<std::string>();
        dependency.kind = dependency_kind_from_name(source.at("kind").get<std::string>());
        document.add_dependency(std::move(dependency));
    }
    for(const auto& component:root.at("components")) {
        const auto id=component.at("occurrence_id").get<std::string>();
        if(document.owns_component_result(id)==component.at("operation_geometry").is_null())
            throw std::runtime_error("Assembly operation result ownership does not match its stored geometry");
    }
    static_cast<void>(document.build_scene());
    document.validate_sketch_containers();
    document.validate_history();
    document.synchronize_dimension_identifiers();
    return document;
}

std::vector<zima::document::DimensionParameter> AssemblyDocument::dimension_parameters() const {
    auto owned=feature_document();
    auto result = owned.dimension_parameters();
    for (const auto& component : components) {
        if(component.derived_copy)zima::document::append_pattern_dimension_parameters(result,
            component.occurrence_id,component.name,*component.derived_copy);
        for (const auto* key : {"x", "y", "z", "rotation_x", "rotation_y", "rotation_z"})
            result.push_back({component.occurrence_id,
                std::string("parameter:placement:") + key, component.name,std::string_view(key).size()==1?zima::document::DimensionQuantity::Length:zima::document::DimensionQuantity::Angle});
        // Match the existing Assembly-owned dimension identity exactly.
        for (std::size_t i = 0; i < component.placement_references.size(); ++i) {
            const auto& reference = component.placement_references[i];
            const auto key = "placement-reference:" + component.occurrence_id + ":" + std::to_string(i);
            const auto quantity=reference.mate_type==MateKind::PlaneAngle?zima::document::DimensionQuantity::Angle:zima::document::DimensionQuantity::Length;
            result.push_back({document_id, key, component.name,quantity});
            if (reference.lower_limit)
                result.push_back({document_id, key + ":lower_limit", component.name,quantity});
            if (reference.upper_limit)
                result.push_back({document_id, key + ":upper_limit", component.name,quantity});
        }
    }
    return result;
}
void AssemblyDocument::synchronize_dimension_identifiers() {
    dimension_identifiers.synchronize(dimension_parameters());
}

nlohmann::json AssemblyDocument::serialized(
    const zima::document::DocumentCopyIdentity& copy) const {
    document::validate_render_scenes(renders);
    validate_fem_studies(fem_studies);
    if (std::ranges::count_if(components, [](const auto& value) { return is_skeleton(value); }) > 1)
        throw std::runtime_error("An Assembly can contain only one Skeleton.");
    nlohmann::json operation_geometries=nlohmann::json::object();
    std::map<const zima::kernel::BodyResult*,std::string> geometry_ids;
    const auto geometry_id=[&](const auto& self,const zima::kernel::BodySnapshot& snapshot)->std::string {
        if(const auto found=geometry_ids.find(&snapshot.get());found!=geometry_ids.end())return found->second;
        const auto id=std::to_string(geometry_ids.size());
        geometry_ids.emplace(&snapshot.get(),id);
        auto packet=zima::document::serialize_body_result(snapshot,false,false);
        packet["source_outputs"]=nlohmann::json::object();
        for(const auto& [child,body]:snapshot->body_outputs)
            packet["source_outputs"][child]=self(self,body);
        operation_geometries[id]=std::move(packet);
        return id;
    };
    auto identifiers = dimension_identifiers;
    identifiers.synchronize(dimension_parameters());
    detail::validate_serialization_scene(*this);
    auto constructions_json = nlohmann::json::parse(
        zima::document::serialize_construction_objects(constructions));
    nlohmann::json components_json = nlohmann::json::array();
    zima::document::SurfaceImages appearance_images;
    for (const auto& component : components) {
        validate_snapshot_list(component.nested_snapshot);
        nlohmann::json nested_snapshot = nlohmann::json::array();
        for (const auto& snapshot : owns_component_result(component.occurrence_id) ? component.nested_snapshot : std::vector<OccurrenceSnapshot>{}) {
            nested_snapshot.push_back(serialize_snapshot(snapshot));
        }
        components_json.push_back({
            {"occurrence_id", component.occurrence_id}, {"value_locks",component.value_locks},
            {"name", component.name},
            {"source_document_id", component.source_document_id},
            {"source_path", zima::document::path_to_utf8(component.source_path)},
            {"source_kind", source_kind_name(component.source_kind)},
            {"density_kg_mm3",component.density_kg_mm3?nlohmann::json(*component.density_kg_mm3):nlohmann::json(nullptr)},
            {"nested_mass_kg",component.nested_mass_kg?nlohmann::json(*component.nested_mass_kg):nlohmann::json(nullptr)},
            {"mass_volume_mm3",component.mass_volume_mm3},
            {"suppressed", component.suppressed},
            {"visible", component.visible},
            {"grounded", component.grounded},
            {"placement_valid",component.placement_valid},
            {"bom_ignore_variant", component.bom_ignore_variant},
            {"derived_copy",component.derived_copy?nlohmann::json(*component.derived_copy):nlohmann::json(nullptr)},
            {"copy_placement",component.derived_copy?nlohmann::json(component.copy_placement):nlohmann::json(nullptr)},
            {"placement",placement_json(component.placement)},
            {"operation_geometry", owns_component_result(component.occurrence_id) ? nlohmann::json(geometry_id(geometry_id,component.calculated_source)) : nlohmann::json(nullptr)},
            {"nested_snapshot", std::move(nested_snapshot)},
            {"placement_references", [&component] {
                nlohmann::json references = nlohmann::json::array();
                for (const auto& reference : component.placement_references) {
                    references.push_back(serialize_placement_reference(reference));
                }
                return references;
            }()},
            {"body_color_override", component.body_color_override
                ? nlohmann::json(*component.body_color_override)
                : nlohmann::json(nullptr)},
            {"body_color", component.body_color},
            {"appearance", owns_component_result(component.occurrence_id)?zima::document::serialize_appearance(component.appearance,&appearance_images):std::string("{}")},
            {"appearance_override",component.appearance_override ? nlohmann::json(zima::document::serialize_appearance(*component.appearance_override,&appearance_images)) : nlohmann::json(nullptr)},
            {"face_colors", component.face_colors},
        });
        validate_positions(component);
        if(!component.positions.empty()) {
            components_json.back()["active_position_id"]=component.active_position_id;
            auto& positions=components_json.back()["positions"]=nlohmann::json::array();
            for(const auto& item:component.positions) {
                auto mates=nlohmann::json::object();
                for(const auto& [id,v]:item.mates)
                    mates[id]={{"kind",mate_kind_name(v.kind)},{"offset",v.offset},{"flip",v.flip}};
                auto references=nlohmann::json::array();
                for(const auto& row:item.references)references.push_back(serialize_placement_reference(row));
                positions.push_back({{"references",std::move(references)},{"id",item.id},{"name",item.name},{"placement",placement_json(item.placement)},
                                     {"mates",std::move(mates)}});
            }
        }
        if(!owns_component_result(component.occurrence_id)) {
            for(const auto* key:{"density_kg_mm3","nested_mass_kg","mass_volume_mm3","body_color","appearance","face_colors"})
                components_json.back().erase(key);
        }
    }
    nlohmann::json dependencies_json = nlohmann::json::array();
    for (const auto& dependency : dependencies) {
        dependencies_json.push_back({
            {"dependency_id", dependency.dependency_id},
            {"dependent_occurrence_id", dependency.dependent_occurrence_id},
            {"prerequisite_occurrence_id", dependency.prerequisite_occurrence_id},
            {"kind", dependency_kind_name(dependency.kind)},
        });
    }
    nlohmann::json relations_json = relations;
    validate_sketch_containers();
    nlohmann::json sketch_containers_json=nlohmann::json::array();
    for(const auto& container:sketch_containers)sketch_containers_json.push_back({
        {"id",container.id},{"feature_id",container.feature_id},{"feature_parent_id",container.feature_parent_id},
        {"name",container.name},{"suppressed",container.suppressed},{"placement",container.placement},{"value_locks",container.value_locks}});
    nlohmann::json sketches_json = nlohmann::json::array();
    for (const auto& sketch : sketches) sketches_json.push_back(sketch.serialized());
    nlohmann::json cuts_json = nlohmann::json::array();
    for (const auto& cut : cuts) {
        const auto& feature = cut.definition;
        if (feature.feature_kind != zima::document::FeatureKind::Extrusion &&
            feature.feature_kind != zima::document::FeatureKind::Revolution &&
            feature.feature_kind != zima::document::FeatureKind::Feature) {
            throw std::runtime_error("Assembly cut must be an Extrusion or Revolution");
        }
        nlohmann::json input_bodies = nlohmann::json::object();
        for (const auto& [occurrence_id, body] : cut.input_component_bodies) {
            // Only Assembly-owned material needs an independent historical
            // packet. Ordinary Part/subassembly geometry is already durable in
            // its native source, and hydration restores this shared input.
            // Keep the occurrence key: it records presence at this boundary.
            input_bodies[occurrence_id] =
                owns_component_result(occurrence_id)
                    ?zima::document::serialize_body_result(body.get())
                    :zima::document::serialize_body_result(zima::kernel::BodyResult{});
        }
        if (feature.feature_parent_id != feature.id) {
            throw std::runtime_error("Assembly cut feature parent is invalid");
        }
        kernel::ViewerReferenceGeometry wire;
        wire.edges = cut.preview_wire;
        validate_preview_wire(wire, feature.id);
        nlohmann::json saved_cut = {{"id", feature.id}, {"feature_id", feature.feature_id},
            {"feature_parent_id", feature.feature_parent_id}, {"name", feature.name},
            {"kind", feature.feature_kind == zima::document::FeatureKind::Feature ? "feature":
                feature.feature_kind == zima::document::FeatureKind::Extrusion ? "extrusion" : "revolution"},
            {"suppressed", feature.suppressed}, {"placement", feature.placement},
            {"value_locks", feature.value_locks}, {"targets", cut.target_occurrence_ids},
            {"input_component_bodies", std::move(input_bodies)},
            {"preview_wire", zima::document::serialize_viewer_reference_geometry(wire)}};
        if(cut.project_to_parts)saved_cut["project_to_parts"]=true;
        zima::document::save_profile_parameters(feature, saved_cut);
        if(is_reference_curve_feature(feature))saved_cut["reference_result"]=document::serialize_body_result(cut.reference_result.get());
        cuts_json.push_back(std::move(saved_cut));
    }
    static_cast<void>(zima::document::parse_named_views(named_views));
    auto history_json=nlohmann::json::array();
    for(const auto& entry:complete_history_order()) {
        const auto kind=entry.kind==HistoryKind::Component?"component":entry.kind==HistoryKind::Sketch?"sketch":
            entry.kind==HistoryKind::Cut?"cut":entry.kind==HistoryKind::Weld?"weld":"construction";
        history_json.push_back({{"kind",kind},{"id",entry.id}});
    }
    const bool version88=!feature_groups.empty()||std::ranges::any_of(cuts,[&](const auto& cut) {
        return cut.project_to_parts||std::ranges::any_of(cut.target_occurrence_ids,[&](const auto& id) {
            return std::ranges::find(welds,id,&Weld::id)!=welds.end();
        });
    });
    auto weld_data=detail::save_welds(welds,[&](const auto& body){return geometry_id(geometry_id,body);});
    nlohmann::json root = {
        {"format", "zima-cad-cpp"}, {"format_version", version88?88:exploded_views.empty()&&manufacturing_tolerance==zima::document::ManufacturingTolerance{}?86:87},
        {"welds",std::move(weld_data)},
        {"sketch_truss",document::truss_studies_json(sketch_trusses,true)},
        {"renders",renders},
        {"mechanisms",detail::mechanisms_json(mechanisms)},
        {"fem_studies",fem_studies},
        {"history_order",std::move(history_json)},{"history_cursor",effective_history_cursor()},
        {"type", "assembly"}, {"document_id", document_id}, {"name", name},
        {"user_parameters", user_parameters},
        {"user_parameter_order", user_parameter_order},
        {"user_parameter_labels", user_parameter_labels},
        {"user_parameter_values", user_parameter_values},
        {"relations", std::move(relations_json)},
        {"dimension_identifiers", nlohmann::json::parse(identifiers.serialized())},
        {"dimension_layouts",zima::document::dimension_layouts_json(dimension_layouts)},
        {"document_units", document_units},
        {"document_precision", document_precision},
        {"family", zima::document::family_document_json(family)},
        {"cfd_studies", zima::document::store_cfd_studies(cfd_studies)},
        {"family_table", family_table},
        {"named_views", named_views},
        {"sketch_views", zima::document::serialize_sketch_views(sketch_views)},
        {"sections",nlohmann::json::parse(zima::document::serialize_sections(sections))},
        {"measurements",nlohmann::json::parse(zima::document::serialize_measurements(measurements))},
        {"symbol_annotations",symbols::placements_json(symbol_annotations)},
        {"sketches", std::move(sketches_json)},
        {"sketch_containers",std::move(sketch_containers_json)},
        {"cuts", std::move(cuts_json)},
        {"constructions", std::move(constructions_json)},
        {"components", std::move(components_json)},
        {"operation_geometries",std::move(operation_geometries)},
        {"dependencies", std::move(dependencies_json)},
    };
    if(version88)root["feature_groups"]=zima::document::store_feature_groups(feature_groups);
    if(root.at("format_version")>=87)root["explosions"]=nlohmann::json::parse(store_explosions(exploded_views));
    if(!tolerance_studies.empty()||root.at("format_version")>=87)root["tolerances"]=nlohmann::json::parse(zima::document::store_tolerances(tolerance_studies,root.at("format_version")>=87?&manufacturing_tolerance:nullptr));
    if(!component_sets.empty())root["component_sets"]=detail::save_sets(*this);
    if(!frames.empty())root["frames"]=detail::save_frames(frames);
    if(!frame_copy_sources.empty())root["frame_copy_sources"]=frame_copy_sources;
    for(const auto& [copy,origin]:frame_copy_origins){
        const auto* a=find_occurrence(copy);
        const auto* b=find_occurrence(origin);
        if(a&&b&&a->source_document_id==b->source_document_id)
            root["frame_copy_origins"][copy]=origin;
    }
    if(!appearance_images.empty())root["appearance_images"]=zima::document::serialize_surface_images(appearance_images);
    zima::document::apply_document_copy_identity(root, copy);
    return root;
}
void AssemblyDocument::save(const std::filesystem::path& path,
    const zima::document::DocumentCopyIdentity& copy,
    const std::filesystem::path& reference_file) const {
    if(!family.parent_id.empty()&&copy.document_id.empty())throw std::invalid_argument("Save the owning family document instead of an instance.");
    auto root=serialized(copy);
    const auto owner = reference_file.empty() ? path : reference_file;
    map_component_paths(root, native_source_path.empty() ? owner : native_source_path, owner);
    const auto saved_id = root.at("document_id").get<std::string>();
    const auto saved_name = root.at("name").get<std::string>();
    IniSections ini;
    ini["Document"] = {
        {"format_version", root.at("format_version")==88?"74":exploded_views.empty()&&manufacturing_tolerance==zima::document::ManufacturingTolerance{}?"72":"73"},
        {"type", "assembly"},
        {"document_id", saved_id},
        {"name", saved_name},
        {"family_table", family_table},
    };
    ini["DocumentUnits"] = document_units;
    ini["DocumentPrecision"] = document_precision;
    std::string order;
    for (const auto& value : user_parameter_order) {
        if (!order.empty()) order += ", ";
        order += value;
    }
    ini["UserParameters"]["Order"] = order;
    for (const auto& [key, languages] : user_parameter_labels) {
        for (const auto& [language, value] : languages) {
            ini["UserParameterLabels"][key + (language.empty() ? "" : "\\" + language)] =
                value;
        }
    }
    auto parameter_values=user_parameter_values;
    for(const auto& [name,value]:user_parameters)if(!parameter_values[name].contains(""))parameter_values[name][""]=value;
    ini["UserParameterValues"]["Data"]=nlohmann::json(parameter_values).dump();
    if (!relations.empty()) ini["Relations"]["Data"] = root.at("relations").dump();

    std::string container_items = saved_id;
    const auto add_container = [&](const std::string& id, const std::string& name,
                                   const std::string& kind, const nlohmann::json& data) {
        if (!id.empty()) {
            container_items += "," + id;
            auto& section = ini["Container." + id];
            section["id"] = id;
            section["name"] = name;
            section["kind"] = "container";
            section["TYPE"] = kind;
            section["param.cpp_kind"] = kind;
            if (kind != "OCCURRENCE") section["param.cpp_data"] = data.dump();
        }
    };
    auto& root_container = ini["Container." + saved_id];
    root_container = {
        {"id", saved_id}, {"name", saved_name}, {"kind", "container"},
        {"TYPE", "ASSEMBLY"}, {"param.cpp_kind", "assembly"},
        {"param.cpp_assembly", zima::document::pack_cache_storage(root).dump()},
    };
    for (const auto& component : components) {
        const auto component_json = std::find_if(
            root.at("components").begin(), root.at("components").end(),
            [&](const nlohmann::json& value) {
                return value.at("occurrence_id").get<std::string>() ==
                    component.occurrence_id;
            });
        add_container(component.occurrence_id, component.name, "OCCURRENCE",
                      *component_json);
    }
    for (const auto& cut : cuts) {
        const auto cut_json = std::find_if(
            root.at("cuts").begin(), root.at("cuts").end(),
            [&](const nlohmann::json& value) {
                return value.at("id").get<std::string>() == cut.definition.id;
            });
        add_container(cut.definition.id, cut.definition.name, "FEATURE", *cut_json);
        ini["Children." + cut.definition.id]["items"] = cut.definition.feature_id;
        ini["Entity." + cut.definition.feature_id] = {
            {"id", cut.definition.feature_id}, {"name", cut.definition.name},
            {"kind", cut.definition.feature_kind == zima::document::FeatureKind::Feature ? "feature":
                cut.definition.feature_kind ==
                zima::document::FeatureKind::Extrusion ? "protrusion" : "revolve"},
            {"tree_exposure", "internal"},
            {"param.cpp_data", cut_json->dump()},
        };
    }
    for (const auto& construction : constructions) {
        const auto construction_json = std::find_if(
            root.at("constructions").begin(), root.at("constructions").end(),
            [&](const nlohmann::json& value) {
                return value.at("id").get<std::string>() == construction.id;
            });
        add_container(construction.id, construction.name, "CONSTRUCTION",
                      *construction_json);
        ini["Children." + construction.id]["items"] = construction.entity_id;
        ini["Entity." + construction.entity_id] = {
            {"id", construction.entity_id}, {"name", construction.name},
            {"kind", construction.kind == zima::document::ConstructionKind::Point
                ? "point" : construction.kind == zima::document::ConstructionKind::Axis
                    ? "axis" : "plane"},
            {"tree_exposure", "internal"},
            {"param.cpp_data", construction_json->dump()},
        };
    }
    ini["Containers"]["items"] = container_items;
    ini["CachedBodies"] = {
        {"encoding", "zima-cpp-assembly-data"},
        {"data", "{}"},
    };
    write_ini(path, ini);
}

bool DependencyGraph::reaches(
    const std::string& start,
    const std::string& target,
    std::unordered_set<std::string>& visited) const {
    if (start == target) return true;
    if (!visited.insert(start).second) return false;
    const auto found = edges_.find(start);
    if (found == edges_.end()) return false;
    return std::any_of(found->second.begin(), found->second.end(),
        [&](const std::string& dependency) {
            return reaches(dependency, target, visited);
        });
}

bool DependencyGraph::would_create_cycle(
    const std::string& owner_document_id,
    const std::string& dependency_document_id) const {
    if (owner_document_id.empty() || dependency_document_id.empty() ||
        owner_document_id == dependency_document_id) return true;
    std::unordered_set<std::string> visited;
    return reaches(dependency_document_id, owner_document_id, visited);
}

void DependencyGraph::add_dependency(
    const std::string& owner_document_id,
    const std::string& dependency_document_id) {
    if (would_create_cycle(owner_document_id, dependency_document_id)) {
        throw std::invalid_argument("Assembly dependency would create a cycle");
    }
    edges_[owner_document_id].insert(dependency_document_id);
}

AssemblyDocument exploded_display(const AssemblyDocument& d,const std::string& id,
        const std::string& step,bool before) {
    auto v=std::ranges::find(d.exploded_views,id,&ExplodedView::id);
    if(v==d.exploded_views.end())throw std::invalid_argument("Missing exploded view.");
    auto end=v->steps.size();
    if(!step.empty()) {
        auto s=std::ranges::find(v->steps,step,&ExplosionStep::id);
        if(s==v->steps.end())throw std::invalid_argument("Missing explosion step.");
        end=std::size_t(s-v->steps.begin())+(before?0:1);
    }
    const auto state=ExplosionPlayer(d,*v).sample(double(end));
    auto out=d;
    for(std::size_t i=0;i<out.components.size();++i) {
        auto& c=out.components[i];
        c.visible=state.visible[i];
        const auto& delta=state.poses[i];
        if(delta==kernel::RigidTransform{})continue;
        auto& p=c.placement;
        auto t=delta.point({p.x,p.y,p.z});
        p.x=t.x;p.y=t.y;p.z=t.z;
        if(delta.rotation!=kernel::RigidTransform{}.rotation) {
            RotationMatrix change{};
            for(int r=0;r<3;++r)for(int col=0;col<3;++col)
                change.value[r][col]=delta.rotation[3*r+col];
            set_placement_rotation(p,multiply(change,placement_rotation(p)));
        }
    }
    return out;
}

}  // namespace zima::assembly
