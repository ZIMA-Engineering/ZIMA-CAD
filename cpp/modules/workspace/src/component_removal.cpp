#include <zima/workspace/component_operations.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <algorithm>
namespace zima::workspace {
assembly::AssemblyDocument prepare_component_removal(const Workspace& live,const kernel::OcctKernel& kernel,const std::string& owner,const std::string& occurrence) {
    return prepare_component_removal(live,kernel,owner,std::vector<std::string>{occurrence});
}
assembly::AssemblyDocument prepare_component_removal(const Workspace& live,const kernel::OcctKernel& kernel,const std::string& owner,const std::vector<std::string>& occurrences) {
    auto* state=live.open_assembly(owner);
    if(!state)throw ComponentOperationError("unsupported_document","Component commands require an open Assembly.");
    const auto& before=state->session.document();
    const std::set<std::string> selected(occurrences.begin(),occurrences.end());
    const auto validate=[&](const auto& document) {
        for(const auto& occurrence:selected) {
            auto dependencies=component_removal_dependencies(document,occurrence);
            // Selected dependents disappear together. The normal placement solve
            // retains broken mate definitions on survivors for later repair.
            for(const auto& id:selected)dependencies.dependency_components.erase(id);
            if(dependencies.blocked())
                throw ComponentOperationError("component_in_use","Komponentu používá závislý objekt nebo skica sestavy.");
        }
    };
    validate(before);
    // Preserve the existing derived-copy removal path. Ordinary occurrences
    // obtain fresh pre-cut inputs just as GUI did, but never publish the
    // intermediate regeneration before the entire removal succeeds.
    auto next=std::ranges::all_of(selected,[&](const auto& id){return before.find_occurrence(id)->derived_copy.has_value();})?
        before:live.prepare_assembly_calculation(owner);
    validate(next);
    for(auto& cut:next.cuts) {
        std::erase_if(cut.target_occurrence_ids,[&](const auto& id){return selected.contains(id);});
        auto& extrusion=cut.definition.extrusion;
        bool lost_target=false;
        if(!extrusion.target_face.instance_path.empty()) {
            try {
                const auto path=assembly::InstancePath::decode(extrusion.target_face.instance_path);
                lost_target=!path.occurrence_ids.empty()&&selected.contains(path.occurrence_ids.front());
            }catch(const std::invalid_argument&){lost_target=true;}
        }
        if(lost_target&&(extrusion.extent==document::ExtrusionExtent::UpToPlane||extrusion.extent==document::ExtrusionExtent::UpToSurface)) {
            extrusion.extent=document::ExtrusionExtent::Blind;extrusion.target_face={};extrusion.target_surface_triangles.clear();
        }
    }
    for(const auto& id:selected)next.frame_copy_sources.erase(id);
    std::erase_if(next.frame_copy_origins,[&](const auto& link){
        return selected.contains(link.first)||selected.contains(link.second);
    });
    std::erase_if(next.components,[&](const auto& item){return selected.contains(item.occurrence_id);});
    std::erase_if(next.dependencies,[&](const auto& edge){return selected.contains(edge.dependent_occurrence_id);});
    next.calculate_placement_references();
    for(auto& set:next.component_sets)for(const auto& ref:set.supports)if(!ref.instance_path.empty()){
        const auto path=assembly::InstancePath::decode(ref.instance_path);
        if(path.occurrence_ids.empty()||!selected.contains(path.occurrence_ids.front()))continue;
        set.unresolved=true;
        for(const auto& side:set.sides)for(const auto& layer:side)
            if(auto* part=next.find_occurrence(layer.occurrence))part->placement_valid=false;
        break;
    }
    calculate_resolved_assembly_cuts(kernel,next,false,&live);
    return next;
}
void remove_component(Workspace& live,const kernel::OcctKernel& kernel,const std::string& owner,const std::string& occurrence) {
    auto next=prepare_component_removal(live,kernel,owner,occurrence);
    live.open_assembly(owner)->session.commit(std::move(next));
}
} // namespace zima::workspace
