#include <zima/workspace/fem_condition_operations.hpp>
#include "fem_condition_validation.hpp"
#include <zima/workspace/calculated_body_source.hpp>
#include <zima/document/fem_presentation.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <zima/kernel/fem_region_validation.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <algorithm>

namespace zima::workspace {
std::string fem_source_frame_owner(const document::BodyHistoryGraph& graph,const std::string& id) {
    const auto* body=graph.find(id);if(!body||!body->fem)return {};
    return material_source_frame_owner(graph,body->fem->source_id);
}
const document::FemCondition* find_fem_condition(const document::PartDocument& doc,const std::string& body,const std::string& id){
    const auto* b=doc.body_history.find(body);if(!b||!b->fem)return nullptr;
    const auto it=std::ranges::find(b->fem->conditions,id,&document::FemCondition::id);return it==b->fem->conditions.end()?nullptr:&*it;
}
kernel::ViewerReferenceGeometry fem_placement_geometry(const document::DocumentSession& session,const std::string& body){
    const auto source=read_fem_source(session,body);
    auto geometry=material_source_placement_geometry(session.document(),source,
        session.document().body_history.find(body)->fem->source_id);
    document::append_cached_external_placement_geometry(session.document(),geometry);
    return geometry;
}
bool commit_fem_condition(Workspace& live,const BodyGraphEdit& edit,document::FemCondition value){
    auto* state=live.open_part(edit.document_id);if(!state)throw std::invalid_argument("The requested FEM Body does not exist.");
    const auto* body=state->session.document().body_history.find(edit.object_id);
    if(!body||!body->fem)throw std::invalid_argument("The requested FEM Body does not exist.");
    const auto* old=find_fem_condition(state->session.document(),edit.object_id,value.id);
    if(old&&*old==value&&value.calculation_error.empty()){return commit_fem(live,edit,*body);}
    document::validate_fem_condition(value);
    if(value.distance) {
        for(const auto& id:value.distance->point_ids) {
            const auto* point=find_fem_condition(state->session.document(),edit.object_id,id);
            const bool retained=old&&old->distance&&std::ranges::find(old->distance->point_ids,id)!=old->distance->point_ids.end();
            if((point&&point->kind!=document::FemConditionKind::MeasurementPoint)||(!point&&!retained))
                throw std::invalid_argument("Select measurement points from the same FEM Body.");
        }
        // A derived measurement edits metadata only; no placement or solid work.
        auto updated=*body;auto& conditions=updated.fem->conditions;
        const auto item=std::ranges::find(conditions,value.id,&document::FemCondition::id);
        if(item==conditions.end())conditions.push_back(std::move(value));else *item=std::move(value);
        return commit_fem(live,edit,std::move(updated));
    }
    value.calculation_error.clear();
    const auto validate=[&](document::FemCondition& value) {
    const auto source=read_fem_source(state->session,edit.object_id);
    fem_condition_detail::validate_on_source(value,old,source,
        fem_placement_geometry(state->session,edit.object_id),edit.document_id);
    };
    if(auto* attempt=ModelingConfirmationAttempt::current();attempt&&attempt->applies(state->session.document()))
        attempt->validate(value,edit.object_id,validate);
    else validate(value);
    auto updated=*body;auto& conditions=updated.fem->conditions;
    const auto item=std::ranges::find(conditions,value.id,&document::FemCondition::id);
    if(item==conditions.end())conditions.push_back(std::move(value));else *item=std::move(value);
    return commit_fem(live,edit,std::move(updated));
}
bool erase_fem_condition(Workspace& live,const BodyGraphEdit& edit,const std::string& id){
    const auto* state=live.open_part(edit.document_id);const auto* body=state?state->session.document().body_history.find(edit.object_id):nullptr;
    if(!body||!body->fem)throw std::invalid_argument("The requested FEM Body does not exist.");
    auto value=*body;std::erase_if(value.fem->conditions,[&](const auto& c){return c.id==id;});return commit_fem(live,edit,std::move(value));
}
} // namespace zima::workspace
