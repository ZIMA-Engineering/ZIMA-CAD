#include <zima/workspace/external_placement_references.hpp>
#include <zima/workspace/reference_sources.hpp>
#include <zima/workspace/document_dependencies.hpp>
#include <zima/workspace/body_link_operations.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <zima/document/placement_reference_visit.hpp>
#include <zima/kernel/inertia.hpp>
#include <zima/assembly/reference_instance_index.hpp>
#include <set>
#include <map>
#include <nlohmann/json.hpp>

namespace zima::workspace {
namespace {
void inverse_frame(std::vector<kernel::KernelRigidPlacement>& frames,const kernel::KernelRigidPlacement& frame) {
    const auto t=frame.translation,r=frame.rotation_degrees;
    frames.push_back({{-t.x,-t.y,-t.z},{}});
    frames.push_back({{},{0,0,-r.z}});frames.push_back({{},{0,-r.y,0}});frames.push_back({{}, {-r.x,0,0}});
}
void update_frames(const Workspace& live,document::ExternalPlacementSource& binding) {
    const auto dependent=assembly::InstancePath::decode(binding.dependent_instance_path);
    const auto source=assembly::InstancePath::decode(binding.source_instance_path);
    const auto target=live.resolve_occurrence(binding.context_assembly_id,dependent);
    const auto input=live.resolve_occurrence(binding.context_assembly_id,source);
    if(!target||target->source_document_id!=binding.dependent_document_id||
            target->source_kind!=assembly::ComponentSourceKind::Part||!input||
            input->source_kind!=assembly::ComponentSourceKind::Part||input->source_document_id!=binding.document_id)
        throw ReferenceQueryError("context_reference","Activate the exact Part occurrence that owns this external reference.");
    // A mirrored/patterned occurrence owns a distinct calculated support. Its
    // standalone source cannot be reconstructed by a rigid placement chain.
    if(live.derived_source_path(binding.context_assembly_id,source)!=source)
        throw ReferenceQueryError("invalid_reference","The external placement reference is unavailable.");
    binding.source_to_part=live.occurrence_placements(binding.context_assembly_id,source);
    std::ranges::reverse(binding.source_to_part);
    for(const auto& frame:live.occurrence_placements(binding.context_assembly_id,dependent))inverse_frame(binding.source_to_part,frame);
}
void qualify(kernel::ViewerReferenceGeometry& geometry,const std::string& key) {
    for(auto& face:geometry.triangle_references)face.instance_path=key;
    for(auto& edge:geometry.edges) {
        edge.reference.instance_path=key;
        for(auto& reference:edge.edge_treatment_side_references)reference.instance_path=key;
        for(auto& reference:edge.edge_treatment_endpoint_references)reference.instance_path=key;
    }
    for(auto& point:geometry.points)point.reference.instance_path=key;
    for(auto& axis:geometry.axes)axis.reference.instance_path=key;
}
OriginalReferenceFilter source_filter(const document::ConstructionReference& reference,const std::string& path) {
    const auto midpoint=kernel::edge_midpoint_source(reference);
    const bool route=reference.semantic_key.starts_with(kernel::placement_route_prefix);
    return [reference,path,midpoint,route](OriginalReferenceKind kind,const auto& owner,const auto& key,const auto& occurrence) {
        if(occurrence!=path||owner!=reference.owner_id)return false;
        return key==reference.semantic_key||(midpoint&&kind==OriginalReferenceKind::Edge&&key==midpoint->semantic_key)||
            (route&&kind==OriginalReferenceKind::Edge&&kernel::is_placement_route_member(key));
    };
}
kernel::ViewerReferenceGeometry refreshed_support(const Workspace& live,
        document::ExternalPlacementSource& binding,const document::ConstructionReference& reference) {
    auto source_reference=reference;source_reference.external_source.reset();
    kernel::ViewerReferenceGeometry geometry;
    if(live.open_assembly(binding.context_assembly_id))update_frames(live,binding);
    // Both contextual and standalone regeneration read the selected native
    // source once. The stored occurrence chain already identifies its frame;
    // enumerating every other occurrence of the same Part would add no data.
    Workspace loaded;
    const Workspace* source=&live;
    if(!live.open_part(binding.document_id)) {
        auto input=read_body_link_source(live,binding.source_file,binding.document_id);
        loaded.add_part(std::move(input.document),std::move(input.calculated),input.path);source=&loaded;
    }
    source_reference.instance_path.clear();
    std::vector<std::pair<kernel::Matrix3,kernel::Vec3>> frames;
    for(const auto& frame:binding.source_to_part)frames.emplace_back(kernel::inertia_frame(frame.rotation_degrees),frame.translation);
    const auto transform=[&](kernel::Vec3 value,bool direction) {
        for(const auto& [rotation,translation]:frames) {
            value=kernel::inertia_transform(rotation,value);
            if(!direction)value={value.x+translation.x,value.y+translation.y,value.z+translation.z};
        }
        return value;
    };
    ReferenceFrame frame;
    frame.point=[&](auto p){return transform(p,false);};frame.direction=[&](auto p){return transform(p,true);};
    frame.surface_point=[&](const auto&,auto p){return transform(p,false);};
    frame.surface_direction=[&](const auto&,auto p){return transform(p,true);};
    const auto filter=source_filter(source_reference,{});
    visit_original_references(*source,binding.document_id,[&](const auto& packet,const auto&) {
        append_original_reference_geometry(geometry,packet,frame,filter);return true;
    });
    const document::PlacementReferenceGeometryIndex index(geometry);
    if(!index.contains(source_reference))throw ReferenceQueryError("missing_reference","The external placement reference is unavailable.");
    geometry=index.select({source_reference});
    qualify(geometry,document::external_placement_instance_key(binding));
    return geometry;
}
}
document::ConstructionReference capture_external_placement_reference(const Workspace& live,
        const assembly::ReferenceInstanceIndex& sources,document::ConstructionReference reference) {
    const auto top=live.displayed_document_id();
    const auto dependent=assembly::InstancePath::decode(live.active_occurrence_path());
    if(dependent.occurrence_ids.empty()||!live.open_part(live.active_document_id()))
        throw ReferenceQueryError("context_reference","Activate the exact Part occurrence that owns this external reference.");
    // The source selector has already transformed its exact analytic supports,
    // curve poles and native points into the displayed root frame. Apply only
    // the inverse dependent occurrence frame, retaining the source identity.
    const auto selected=sources.select({reference});
    ReferenceFrame frame;
    frame.point=[&](auto p){return live.occurrence_point_from_scene(top,dependent,p);};
    frame.direction=[&](auto p){return live.occurrence_direction_from_scene(top,dependent,p);};
    frame.surface_point=[&](const auto&,auto p){return frame.point(p);};
    frame.surface_direction=[&](const auto&,auto p){return frame.direction(p);};
    kernel::ViewerReferenceGeometry local;
    append_original_reference_geometry(local,selected,frame,[](auto,const auto&,const auto&,const auto&){return true;});
    return bind_external_placement_reference(live,live.active_document_id(),std::move(reference),std::move(local));
}
document::ConstructionReference bind_external_placement_reference(const Workspace& live,
        const std::string& dependent,document::ConstructionReference reference,
        kernel::ViewerReferenceGeometry selected_geometry) {
    document::ExternalPlacementSource binding;
    binding.dependent_document_id=dependent;binding.context_assembly_id=live.displayed_document_id();
    binding.dependent_instance_path=live.active_occurrence_path();binding.source_instance_path=reference.instance_path;
    const auto path=assembly::InstancePath::decode(binding.source_instance_path);
    const auto source=live.resolve_occurrence(binding.context_assembly_id,path);
    if(!source||source->source_kind!=assembly::ComponentSourceKind::Part||source->source_document_id==dependent)
        throw ReferenceQueryError("invalid_reference","The external placement reference is unavailable.");
    binding.document_id=source->source_document_id;
    const auto file=live.occurrence_source_file(binding.context_assembly_id,path);
    if(!file||file->empty())throw ReferenceQueryError("source_unavailable","The selected component has no available native source file.");
    binding.source_file=*file;update_frames(live,binding);
    const document::PlacementReferenceGeometryIndex index(selected_geometry);
    if(!index.contains(reference))throw ReferenceQueryError("missing_reference","The external placement reference is unavailable.");
    selected_geometry=index.select({reference});
    const auto scene_path=reference.instance_path;
    reference.instance_path=document::external_placement_instance_key(binding);
    for(auto& branch:reference.branch_sources)if(branch[0]==scene_path)branch[0]=reference.instance_path;
    if(reference.perpendicular_distance&&reference.perpendicular_distance->plane_source&&
            (*reference.perpendicular_distance->plane_source)[0]==scene_path)
        (*reference.perpendicular_distance->plane_source)[0]=reference.instance_path;
    qualify(selected_geometry,reference.instance_path);
    binding.reference_geometry=std::make_shared<const kernel::ViewerReferenceGeometry>(std::move(selected_geometry));
    reference.external_source=std::move(binding);
    return reference;
}
void validate_external_placement_dependencies(const Workspace& live,const document::PartDocument& part) {
    std::set<std::pair<std::string,std::filesystem::path>> visited;
    document::visit_part_placement_references(part,[&](const auto& reference) {
        if(!reference.external_source)return;
        const auto& source=*reference.external_source;
        if(source.dependent_document_id!=part.document_id||reference.instance_path!=document::external_placement_instance_key(source))
            throw ReferenceQueryError("invalid_reference","The external placement reference is unavailable.");
        if(visited.emplace(source.document_id,source.source_file).second)
            require_acyclic_document_dependency(live,part.document_id,source.document_id,source.source_file);
    });
}
void refresh_external_placement_references(const Workspace& live,document::PartDocument& part) {
    // Position and orientation rows often share one support. Refresh its exact
    // source once per explicit regeneration, never once per dependent equation.
    using Key=std::tuple<std::string,std::string,std::string,std::filesystem::path>;
    std::map<Key,document::ExternalPlacementSource> refreshed;
    std::set<std::pair<std::string,std::filesystem::path>> checked;
    document::edit_part_external_placement_references(part,[&](auto& reference) {
        auto binding=*reference.external_source;
        if(binding.dependent_document_id!=part.document_id)
            throw ReferenceQueryError("invalid_reference","The external placement reference is unavailable.");
        const Key key{reference.instance_path,reference.owner_id,reference.semantic_key,binding.source_file};
        if(const auto found=refreshed.find(key);found!=refreshed.end()) {
            reference.external_source=found->second;return;
        }
        try {
            if(!live.open_part(binding.document_id)&&!std::filesystem::is_regular_file(binding.source_file))
                throw ReferenceQueryError("source_unavailable","The selected component has no available native source file.");
            if(!checked.contains({binding.document_id,binding.source_file})) {
                require_acyclic_document_dependency(live,part.document_id,binding.document_id,binding.source_file);
                checked.emplace(binding.document_id,binding.source_file);
            }
            auto geometry=refreshed_support(live,binding,reference);
            binding.reference_geometry=std::make_shared<const kernel::ViewerReferenceGeometry>(std::move(geometry));
            binding.available=true;
        } catch(const DocumentDependencyError& error) {
            if(std::string_view(error.code)!="dependency_unavailable"&&std::string_view(error.code)!="dependency_identity")throw;
            binding.available=false;
        } catch(const ReferenceQueryError&) {binding.available=false;}
        catch(const std::invalid_argument&) {binding.available=false;}
        catch(const std::runtime_error&) {binding.available=false;}
        catch(const nlohmann::json::exception&) {binding.available=false;}
        refreshed.emplace(key,binding);
        reference.external_source=std::move(binding);
    });
}
} // namespace zima::workspace
