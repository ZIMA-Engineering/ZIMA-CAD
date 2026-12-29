#include <zima/workspace/component_operations.hpp>
#include <zima/workspace/document_dependencies.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/native_documents.hpp>
#include <zima/document/metadata.hpp>
#include <set>
namespace zima::workspace {
bool part_source_is_insertable(const PartState& part) {
    if(!part.session.calculated_boundaries().empty()||assembly::is_skeleton_file(part.path))return true;
    try{return part.session.document().kernel_operations().empty();}
    catch(const std::invalid_argument&){return false;}
    catch(const std::runtime_error&){return false;}
}
ComponentRemovalDependencies component_removal_dependencies(const assembly::AssemblyDocument& doc,const std::string& occurrence) {
    if(!doc.find_occurrence(occurrence))throw ComponentOperationError("occurrence_not_found","The requested component occurrence does not exist.");
    const auto uses=[&](const assembly::InstancePath& path){return !path.occurrence_ids.empty()&&path.occurrence_ids.front()==occurrence;};
    ComponentRemovalDependencies result;
    for(const auto& set:doc.component_sets)for(const auto& side:set.sides)
        if(std::ranges::find(side,occurrence,&assembly::SetLayer::occurrence)!=side.end())
            result.dependency_components.insert(set.id);
    const auto uses_row=[&](const auto& row){
        return uses(row.component_reference.instance_path)||uses(row.target_reference.instance_path);
    };
    for(const auto& component:doc.components) {
        if(component.occurrence_id==occurrence)continue;
        if(std::ranges::any_of(component.placement_references,uses_row)||
           std::ranges::any_of(component.positions,[&](const auto& position){
               return std::ranges::any_of(position.references,uses_row);
           }))result.placement_components.insert(component.occurrence_id);
    }
    for(const auto& edge:doc.dependencies)
        if(edge.prerequisite_occurrence_id==occurrence&&edge.dependent_occurrence_id!=occurrence)result.dependency_components.insert(edge.dependent_occurrence_id);
    for(const auto& container:doc.sketch_containers)for(const auto& reference:container.placement.references) {
        if(reference.instance_path.empty()||!uses(assembly::InstancePath::decode(reference.instance_path)))continue;
        for(const auto& sketch:doc.sketches)if(sketch.owner_container_id==container.id)result.sketches.insert(sketch.id);
    }
    for(const auto& sketch:doc.sketches)for(const auto& reference:sketch.external_references) {
        // Root Assembly references carry a local occurrence path without an
        // in-context dependent Part. Both that form and explicit own context
        // must prevent removing the referenced component.
        if((!reference.context_assembly_document_id.empty()&&reference.context_assembly_document_id!=doc.document_id)||reference.source_instance_path.empty())continue;
        try{if(uses(assembly::InstancePath::decode(reference.source_instance_path)))result.sketches.insert(sketch.id);}
        catch(const std::invalid_argument&){/* Preserve the existing GUI removal policy for unreadable references. */}
    }
    return result;
}
std::string insert_component(Workspace& live,const std::string& owner,const std::string& source,const std::optional<std::string>& requested_name) {
    if(!live.open_assembly(owner))throw ComponentOperationError("unsupported_document","Component insertion requires an open owning Assembly.");
    const auto address=live.active_occurrence_path().empty()?std::optional<OccurrenceAddress>{}:
        live.resolve_occurrence(live.displayed_document_id(),assembly::InstancePath::decode(live.active_occurrence_path()));
    if(live.active_document_id()!=owner || (live.displayed_document_id()!=owner && (!address || address->source_document_id!=owner)))
        throw ComponentOperationError("unsupported_context","Activate the owning Assembly before inserting a component.");
    const auto* part=live.open_part(source);const auto* assembly=live.open_assembly(source);
    if(!part && !assembly)throw ComponentOperationError("source_not_open","The component source must be an open Part or Assembly.");
    const auto name=requested_name.value_or(part?part->session.document().name:assembly->session.document().name);
    document::validate_native_metadata_text(name);
    if(name.empty() || name.size()>256)throw ComponentOperationError("invalid_arguments","A component name must contain 1 to 256 bytes.");
    try{require_acyclic_document_dependency(live,owner,source);}
    catch(const DocumentDependencyError& error){throw ComponentOperationError(error.code,error.what());}
    return part?live.insert_open_part(owner,source,name):live.insert_open_assembly(owner,source,name);
}
bool replace_component(Workspace& live,const kernel::OcctKernel& kernel,const std::string& owner,
    const std::string& occurrence,const std::string& source) {
    const auto* state=live.open_assembly(owner);
    if(!state||live.active_document_id()!=owner)
        throw ComponentOperationError("unsupported_context","Edit a component only in its immediate owning Assembly.");
    const auto* item=state->session.document().find_occurrence(occurrence);
    if(!item)throw ComponentOperationError("occurrence_not_found","The requested component occurrence does not exist.");
    if(item->derived_copy||item->source_kind==assembly::ComponentSourceKind::Pattern)
        throw ComponentOperationError("read_only_copy","Replace the original component of a Mirror or Pattern.");
    if(item->source_document_id==source)return false;
    const auto* part=live.open_part(source);const auto* subassembly=live.open_assembly(source);
    if(!part&&!subassembly)
        throw ComponentOperationError("source_not_open","The component source must be an open Part or Assembly.");
    require_acyclic_document_dependency(live,owner,source);
    auto file=item->source_path;if(file.is_relative())file=state->path.parent_path()/file;
    std::string old_name;
    // A missing file cannot supply its old display name. Keep a custom
    // occurrence name unless the previous source name is actually known.
    if(item->source_missing)old_name=item->source_name;
    else if(item->source_kind==assembly::ComponentSourceKind::Part){std::vector<kernel::BodyResult> cache;old_name=read_family_part(&live,file,item->source_document_id,cache).name;}
    else old_name=read_family_assembly(&live,file,item->source_document_id).name;
    auto next=state->session.document();auto* changed=next.find_occurrence(occurrence);
    changed->source_document_id=source;changed->source_path=part?part->path:subassembly->path;
    changed->source_kind=part?assembly::ComponentSourceKind::Part:assembly::ComponentSourceKind::Assembly;
    if(!old_name.empty()&&changed->name==old_name)changed->name=part?part->session.document().name:subassembly->session.document().name;
    const auto remap=[&](auto& rows) {
        for(auto& row:rows)
        for(auto* reference:{&row.component_reference,&row.target_reference})
            if(reference->instance_path.occurrence_ids==std::vector<std::string>{occurrence}&&
               reference->owner_id==item->source_document_id+":origin")reference->owner_id=source+":origin";
    };
    for(auto& component:next.components) {
        remap(component.placement_references);
        for(auto& p:component.positions)remap(p.references);
    }
    if(item->source_missing) {
        // Other files may still be missing. Resolve only the chosen open
        // source and leave mates and cuts to the resumed regeneration.
        if(!native_source_resolver(live)(*changed))
            throw ComponentOperationError("source_unavailable","The selected component has no available native source file.");
        changed->source_missing=false;
        live.open_assembly(owner)->session.commit(std::move(next));
        return true;
    }
    // Existing placement/reference contracts calculate against the replacement's
    // persisted original topology. Never substitute another reference key.
    auto prepared=live;prepared.family_transaction_active=true;
    prepared.open_assembly(owner)->session.commit(std::move(next));
    next=prepared.prepare_assembly_calculation(owner);
    // Missing mate references deliberately remain stored. The existing reference
    // index marks the affected component red until its Properties repair them.
    calculate_resolved_assembly_cuts(kernel,next,false,&prepared);
    live.open_assembly(owner)->session.commit(std::move(next));
    return true;
}
}
