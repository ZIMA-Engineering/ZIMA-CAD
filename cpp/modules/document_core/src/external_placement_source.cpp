#include <zima/document/external_placement_source.hpp>
#include <zima/document/file_path.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/document/placement_reference_visit.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <nlohmann/json.hpp>
#include <cmath>
#include <stdexcept>
#include <array>
#include <charconv>

namespace zima::document {
namespace {
[[noreturn]] void invalid() {
    // Use the existing localized native-definition diagnostic.
    throw std::invalid_argument("Invalid Feature definition.");
}
void validate(const ExternalPlacementSource& source) {
    if(source.document_id.empty() || source.source_file.empty() ||
        source.dependent_document_id.empty() || source.document_id==source.dependent_document_id ||
        source.context_assembly_id.empty() || source.dependent_instance_path.empty() ||
        source.source_instance_path.empty() || !source.reference_geometry ||
        source.source_to_part.size()>1024) invalid();
    for(const auto& frame:source.source_to_part)
        for(double value:{frame.translation.x,frame.translation.y,frame.translation.z,
                frame.rotation_degrees.x,frame.rotation_degrees.y,frame.rotation_degrees.z})
            if(!std::isfinite(value))invalid();
    const auto& geometry=*source.reference_geometry;
    if(geometry.triangle_references.empty()&&geometry.edges.empty()&&geometry.points.empty()&&geometry.axes.empty())invalid();
    if(geometry.triangles.size()!=3*geometry.triangle_references.size())invalid();
    for(auto vertex:geometry.triangles)if(vertex>=geometry.vertices.size())invalid();
    const auto identity=external_placement_instance_key(source);
    const auto reference=[&](const auto& value) {
        if(value.owner_id.empty()||value.semantic_key.empty()||value.instance_path!=identity)invalid();
    };
    for(const auto& face:geometry.triangle_references)reference(face);
    for(const auto& edge:geometry.edges)reference(edge.reference);
    for(const auto& point:geometry.points)reference(point.reference);
    for(const auto& axis:geometry.axes)reference(axis.reference);
}
}
std::string external_placement_instance_key(const ExternalPlacementSource& source) {
    std::string key;
    // Same unambiguous length-delimited representation as occurrence paths.
    // This is a private reference namespace, never an actual component path.
    for(const std::string_view value:{std::string_view("external-placement"),
            std::string_view(source.context_assembly_id),std::string_view(source.dependent_document_id),
            std::string_view(source.dependent_instance_path),std::string_view(source.document_id),
            std::string_view(source.source_instance_path)})
        key+=std::to_string(value.size())+":"+std::string(value);
    return key;
}
bool ExternalPlacementSource::operator==(const ExternalPlacementSource& other) const {
    if(document_id!=other.document_id||source_file!=other.source_file||
        dependent_document_id!=other.dependent_document_id||context_assembly_id!=other.context_assembly_id||
        dependent_instance_path!=other.dependent_instance_path||source_instance_path!=other.source_instance_path||
        source_to_part!=other.source_to_part||available!=other.available)return false;
    if(reference_geometry==other.reference_geometry)return true;
    return reference_geometry&&other.reference_geometry&&
        serialize_viewer_reference_geometry(*reference_geometry)==
        serialize_viewer_reference_geometry(*other.reference_geometry);
}
nlohmann::json serialize_external_placement_source(const ExternalPlacementSource& source) {
    validate(source);
    auto transforms=nlohmann::json::array();
    for(const auto& frame:source.source_to_part)transforms.push_back({
        {"translation",{frame.translation.x,frame.translation.y,frame.translation.z}},
        {"rotation_degrees",{frame.rotation_degrees.x,frame.rotation_degrees.y,frame.rotation_degrees.z}}});
    return {{"document",source.document_id},{"source_file",path_to_utf8(source.source_file)},
        {"dependent_document",source.dependent_document_id},{"assembly",source.context_assembly_id},
        {"dependent_instance_path",source.dependent_instance_path},{"source_instance_path",source.source_instance_path},
        {"source_to_part",std::move(transforms)},{"available",source.available},
        {"reference_geometry",serialize_viewer_reference_geometry(*source.reference_geometry)}};
}
ExternalPlacementSource load_external_placement_source(const nlohmann::json& value) {
    ExternalPlacementSource source;
    source.document_id=value.at("document");
    source.source_file=std::filesystem::u8path(value.at("source_file").get<std::string>());
    source.dependent_document_id=value.at("dependent_document");source.context_assembly_id=value.at("assembly");
    source.dependent_instance_path=value.at("dependent_instance_path");source.source_instance_path=value.at("source_instance_path");
    source.available=value.at("available");
    const auto& transforms=value.at("source_to_part");
    if(!transforms.is_array()||transforms.size()>1024)invalid();
    const auto vector=[](const auto& row) {
        if(!row.is_array()||row.size()!=3)invalid();
        return kernel::Vec3{row.at(0),row.at(1),row.at(2)};
    };
    for(const auto& frame:transforms)source.source_to_part.push_back({
        vector(frame.at("translation")),vector(frame.at("rotation_degrees"))});
    source.reference_geometry=std::make_shared<const kernel::ViewerReferenceGeometry>(
        load_viewer_reference_geometry(value.at("reference_geometry")));
    validate(source);
    return source;
}
void append_cached_external_placement_geometry(const PartDocument& part,kernel::ViewerReferenceGeometry& geometry) {
    std::vector<const ConstructionReference*> references;
    visit_part_placement_references(part,[&](const auto& reference) {
        if(reference.external_source&&reference.external_source->available&&
                reference.external_source->dependent_document_id==part.document_id)
            references.push_back(&reference);
    });
    if(references.empty())return;
    const PlacementReferenceGeometryIndex existing(geometry);
    std::set<std::tuple<std::string,std::string,std::string>> included;
    std::vector<const ExternalPlacementSource*> pending;
    for(const auto* reference:references) {
        if(!included.emplace(reference->instance_path,reference->owner_id,reference->semantic_key).second||
                existing.contains(*reference))continue;
        const auto& source=*reference->external_source;
        if(!source.reference_geometry)continue;
        pending.push_back(&source);
    }
    // The index borrows strings from geometry; finish all queries before an
    // append can relocate their owning vectors.
    for(const auto* source:pending)history_reference_detail::append(geometry,*source->reference_geometry);
}
void remap_external_placement_document_identity(nlohmann::json& root,const std::string& old_id,
        const std::string& new_id,const std::filesystem::path& source_directory) {
    // Called at the selected reference node by the existing document-copy walk;
    // ordinary documents must not gain another traversal of their geometry.
    auto external=root.find("external_source");
    if(external==root.end()||!external->is_object()||!external->contains("dependent_document"))return;
    auto binding=load_external_placement_source(*external);
    const auto before=external_placement_instance_key(binding);
    if(binding.dependent_document_id==old_id)binding.dependent_document_id=new_id;
    if(binding.context_assembly_id==old_id)binding.context_assembly_id=new_id;
    if(binding.source_file.is_relative()&&!source_directory.empty())
        binding.source_file=std::filesystem::absolute(source_directory/binding.source_file).lexically_normal();
    const auto after=external_placement_instance_key(binding);
    if(before!=after) {
        auto packet=*binding.reference_geometry;
        for(auto& face:packet.triangle_references)face.instance_path=after;
        for(auto& edge:packet.edges) {
            edge.reference.instance_path=after;
            for(auto& face:edge.edge_treatment_side_references)face.instance_path=after;
            for(auto& point:edge.edge_treatment_endpoint_references)point.instance_path=after;
        }
        for(auto& point:packet.points)point.reference.instance_path=after;
        for(auto& axis:packet.axes)axis.reference.instance_path=after;
        binding.reference_geometry=std::make_shared<const kernel::ViewerReferenceGeometry>(std::move(packet));
    }
    *external=serialize_external_placement_source(binding);
}
void remap_external_placement_path(std::string& path,const std::string& old_id,const std::string& new_id) {
    if(!path.starts_with("18:external-placement"))return;
    std::array<std::string,6> fields;
    std::string_view remaining=path;
    for(auto& field:fields) {
        const auto separator=remaining.find(':');
        if(separator==std::string_view::npos)invalid();
        std::size_t count{};
        const auto parsed=std::from_chars(remaining.data(),remaining.data()+separator,count);
        if(parsed.ec!=std::errc{}||parsed.ptr!=remaining.data()+separator||count>remaining.size()-separator-1)invalid();
        field=remaining.substr(separator+1,count);remaining.remove_prefix(separator+1+count);
    }
    if(!remaining.empty()||fields[0]!="external-placement")invalid();
    ExternalPlacementSource binding;
    binding.context_assembly_id=fields[1]==old_id?new_id:fields[1];
    binding.dependent_document_id=fields[2]==old_id?new_id:fields[2];
    binding.dependent_instance_path=fields[3];binding.document_id=fields[4];binding.source_instance_path=fields[5];
    path=external_placement_instance_key(binding);
}
} // namespace zima::document
