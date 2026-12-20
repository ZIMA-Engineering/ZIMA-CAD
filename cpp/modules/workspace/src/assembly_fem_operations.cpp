#include <zima/workspace/assembly_fem_operations.hpp>
#include <zima/workspace/assembly_fem_sources.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/document/component_source.hpp>
#include "fem_condition_validation.hpp"
#include <algorithm>
#include <set>

namespace zima::workspace {
namespace {
const assembly::FemStudy* find_study(const assembly::AssemblyDocument& doc,const std::string& id) {
    const auto found=std::ranges::find(doc.fem_studies,id,&assembly::FemStudy::id);
    return found==doc.fem_studies.end()?nullptr:&*found;
}
AssemblyState& current(Workspace& live,const AssemblyFemEdit& edit) {
    auto* state=live.open_assembly(edit.document_id);
    if(!state||state->runtime_identity!=edit.runtime_identity||state->session.data_generation()!=edit.generation)
        throw std::invalid_argument("The Assembly changed while FEM properties were open.");
    const auto* initial=find_study(state->session.document(),edit.study_id);
    if(bool(initial)!=edit.initial.has_value()||(initial&&*initial!=*edit.initial))
        throw std::invalid_argument("The Assembly changed while FEM properties were open.");
    return *state;
}
}
AssemblyFemEdit prepare_assembly_fem_edit(const Workspace& live,const std::string& document_id,const std::string& study_id) {
    const auto* state=live.open_assembly(document_id);
    if(!state)throw std::invalid_argument("The requested FEM study does not exist.");
    AssemblyFemEdit edit{document_id,study_id.empty()?kernel::make_stable_id():study_id,
        state->session.data_generation(),state->runtime_identity,{}};
    if(!study_id.empty()) {
        const auto* value=find_study(state->session.document(),study_id);
        if(!value)throw std::invalid_argument("The requested FEM study does not exist.");
        edit.initial=*value;
    }
    return edit;
}
bool commit_assembly_fem(Workspace& live,const AssemblyFemEdit& edit,assembly::FemStudy value) {
    auto& state=current(live,edit);
    if(value.id!=edit.study_id)throw std::invalid_argument("The requested FEM study does not exist.");
    assembly::validate_fem_study(value);
    if(edit.initial&&*edit.initial==value)return false;
    auto next=state.session.document();
    if(edit.initial)*std::ranges::find(next.fem_studies,edit.study_id,&assembly::FemStudy::id)=std::move(value);
    else next.fem_studies.push_back(std::move(value));
    state.session.commit(std::move(next));return true;
}
bool remove_assembly_fem(Workspace& live,const AssemblyFemEdit& edit) {
    auto& state=current(live,edit);
    if(!edit.initial)return false;
    auto next=state.session.document();
    std::erase_if(next.fem_studies,[&](const auto& study){return study.id==edit.study_id;});
    state.session.commit(std::move(next));return true;
}
bool commit_assembly_fem_condition(Workspace& live,const AssemblyFemEdit& edit,assembly::FemStudyCondition value) {
    auto& state=current(live,edit);
    if(!edit.initial)throw std::invalid_argument("The requested FEM study does not exist.");
    auto next=*edit.initial;
    const auto previous=std::ranges::find(next.conditions,value.definition.id,
        [](const auto& condition){return condition.definition.id;});
    const auto* old=previous==next.conditions.end()?nullptr:&previous->definition;
    if(previous!=next.conditions.end()&&*previous==value&&value.definition.calculation_error.empty())return false;
    auto validation=next;
    const auto apply=[](assembly::FemStudy& study,const assembly::FemStudyCondition& condition) {
        const auto row=std::ranges::find(study.conditions,condition.definition.id,
            [](const auto& item){return item.definition.id;});
        if(row==study.conditions.end())study.conditions.push_back(condition);else *row=condition;
    };
    apply(validation,value);assembly::validate_fem_study(validation);
    if(value.definition.distance) {
        for(const auto& id:value.definition.distance->point_ids) {
            const auto point=std::ranges::find(next.conditions,id,[](const auto& row){return row.definition.id;});
            const bool retained=old&&old->distance&&std::ranges::find(old->distance->point_ids,id)!=old->distance->point_ids.end();
            if((point!=next.conditions.end()&&point->definition.kind!=document::FemConditionKind::MeasurementPoint)||
                    (point==next.conditions.end()&&!retained))
                throw std::invalid_argument("Select measurement points from the same FEM Body.");
        }
    } else {
        value.definition.calculation_error.clear();
        const auto validate=[&](document::FemCondition& definition) {
            auto domain=next;domain.sources=value.targets;domain.conditions.clear();domain.connections.clear();domain.welds.clear();
            auto sources=read_assembly_fem_sources(live,edit.document_id,domain);
            auto placement_mesh=sources.aggregate.mesh;
            document::append_component_mesh(placement_mesh,state.session.document().origin_viewer_mesh());
            auto geometry=placement_mesh.original_references;
            if(geometry.triangle_references.empty()) {
                geometry.vertices=placement_mesh.vertices;geometry.triangles=placement_mesh.triangles;
                geometry.triangle_references=placement_mesh.triangle_references;
            }
            fem_condition_detail::validate_on_source(definition,old,sources.aggregate,std::move(geometry),edit.document_id,
                previous!=next.conditions.end()&&previous->targets!=value.targets);
        };
        // Target replacement changes the acknowledgement even if the condition's
        // coordinate/face fields are unchanged. This key is disposable UI state.
        auto key=edit.study_id;
        for(const auto& target:value.targets)for(const auto* field:{&target.instance_path,&target.source_document_id,&target.body_id})
            key+=':'+std::to_string(field->size())+':'+*field;
        // The shared generation guard covers open documents. Closed native
        // sources and their parent Assemblies also invalidate a failed OK when
        // the file changes between confirmations. This runs only on explicit OK.
        std::set<std::string> checked;
        for(const auto& target:value.targets) {
            assembly::InstancePath prefix;
            for(const auto& occurrence:assembly::InstancePath::decode(target.instance_path).occurrence_ids) {
                prefix=prefix.child(occurrence);if(!checked.insert(prefix.encoded()).second)continue;
                const auto resolved=live.resolve_occurrence(edit.document_id,prefix);
                if(resolved&&(live.open_part(resolved->source_document_id)||live.open_assembly(resolved->source_document_id)))continue;
                key+=':'+prefix.encoded();
                try {
                    const auto file=live.occurrence_source_file(edit.document_id,prefix);
                    if(file&&std::filesystem::is_regular_file(*file))
                        key+=':'+std::to_string(std::filesystem::file_size(*file))+':'+
                            std::to_string(std::filesystem::last_write_time(*file).time_since_epoch().count());
                    else key+=":unavailable";
                }catch(const std::filesystem::filesystem_error&){key+=":unavailable";}
                catch(const std::invalid_argument&){key+=":unavailable";}
            }
        }
        if(auto* attempt=ModelingConfirmationAttempt::current();attempt&&attempt->applies(state.session.document()))
            attempt->validate(value.definition,key,validate,document::FemReferenceScope::Assembly);
        else validate(value.definition);
    }
    apply(next,value);return commit_assembly_fem(live,edit,std::move(next));
}
bool erase_assembly_fem_condition(Workspace& live,const AssemblyFemEdit& edit,const std::string& id) {
    static_cast<void>(current(live,edit));
    if(!edit.initial)throw std::invalid_argument("The requested FEM study does not exist.");
    auto next=*edit.initial;
    std::erase_if(next.conditions,[&](const auto& condition){return condition.definition.id==id;});
    return commit_assembly_fem(live,edit,std::move(next));
}
}
