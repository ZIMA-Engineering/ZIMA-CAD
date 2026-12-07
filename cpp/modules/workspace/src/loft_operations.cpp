#include <zima/workspace/loft_operations.hpp>
#include <zima/workspace/linked_sketch_profiles.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/origin_display_operations.hpp>
#include <zima/document/loft.hpp>
#include <zima/document/metadata.hpp>
namespace zima::workspace {
bool commit_loft(Workspace& live,const kernel::OcctKernel& kernel,const std::string& id,document::HistoryContainer feature,LoftFailurePolicy failure_policy) {
    auto* state=live.open_part(id);
    if(!state||feature.feature_kind!=document::FeatureKind::Loft)
        throw std::invalid_argument("Loft requires an open Part.");
    const auto& before=state->session.document();const auto* existing=before.find_container(feature.id);
    if(existing&&(existing->feature_kind!=feature.feature_kind||existing->feature_id!=feature.feature_id||existing->feature_parent_id!=feature.feature_parent_id||existing->container_origin!=feature.container_origin))
        throw std::invalid_argument("Loft editing must preserve feature identity.");
    const auto* body=existing?before.body_owner_for_object(feature.id):before.body_history.find(before.body_history.active_body_id());
    if(!body||body->derived_copy||body->scope.id!=before.body_history.active_body_id())
        throw std::invalid_argument("Activate an editable Body before creating a Loft.");
    document::validate_native_metadata_text(feature.name);
    if(feature.name.empty())throw std::invalid_argument("Specify a Loft name.");
    const bool keep_definition=failure_policy==LoftFailurePolicy::KeepDefinition;
    document::validate_loft(feature,!keep_definition);
    if(existing)if(const auto changed=commit_origin_display_only(live,id,feature))return *changed;
    if(existing&&*existing==feature&&!state->session.calculated_boundaries().empty())return false;
    auto next=before;const auto owner=feature.id;
    if(existing)*next.find_container(owner)=std::move(feature);
    else {next.insert_history_entry(document::PartHistoryKind::Feature,owner);next.history.push_back(std::move(feature));}
    refresh_linked_sketch_profiles(live,next,owner);
    auto policy=feature_definition_calculation_policy(before,state->session.calculated_boundaries(),owner);
    if(existing){policy.edited_document_id=id;policy.edited_history_limit=before.history_index(owner);}
    if(keep_definition)policy.reject_errors=false;
    auto calculated=calculate_part_with_resolved_references(kernel,next,&state->session.calculated_boundaries(),policy);
    if(!keep_definition&&!confirmed_unresolved_modeling_definition(owner))for(const auto& boundary:calculated)if(const auto failed=boundary.calculation_errors.find(owner);failed!=boundary.calculation_errors.end())
        throw std::runtime_error(failed->second);

    if(next.serialized()==before.serialized()){state->session.update_calculated_boundaries(std::move(calculated));return false;}
    commit_part_document(live,id,std::move(next),std::move(calculated));return true;
}
}
