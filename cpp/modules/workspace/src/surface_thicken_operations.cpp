#include <zima/workspace/surface_thicken_operations.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/document/metadata.hpp>
namespace zima::workspace {
bool commit_surface_thicken(Workspace& live,const kernel::OcctKernel& kernel,const std::string& id,document::HistoryContainer feature) {
    auto* state=live.open_part(id);
    if(!state||feature.feature_kind!=document::FeatureKind::SurfaceThicken)
        throw std::invalid_argument("Surface thickening requires an open Part.");
    const auto& before=state->session.document();const auto* existing=before.find_container(feature.id);
    if(existing&&(existing->feature_kind!=feature.feature_kind||existing->feature_id!=feature.feature_id||existing->feature_parent_id!=feature.feature_parent_id||existing->container_origin!=feature.container_origin))
        throw std::invalid_argument("Surface thickening editing must preserve feature identity.");
    const auto* body=existing?before.body_owner_for_object(feature.id):before.body_history.find(before.body_history.active_body_id());
    if(!body||body->derived_copy||body->scope.id!=before.body_history.active_body_id())
        throw std::invalid_argument("Activate an editable Body before thickening a surface.");
    document::validate_native_metadata_text(feature.name);
    if(feature.name.empty())throw std::invalid_argument("Specify a surface thickening feature name.");
    if(existing&&existing->value_locks.contains("thickness")&&feature.value_locks.contains("thickness")&&existing->surface_thicken.thickness!=feature.surface_thicken.thickness)
        throw std::invalid_argument("The requested value is locked.");
    if(existing&&*existing==feature&&!state->session.calculated_boundaries().empty())return false;
    auto next=before;const auto owner=feature.id;
    if(existing)*next.find_container(owner)=std::move(feature);
    else {next.insert_history_entry(document::PartHistoryKind::Feature,owner);next.history.push_back(std::move(feature));}
    auto policy=feature_definition_calculation_policy(before,state->session.calculated_boundaries(),owner);
    if(existing){policy.edited_document_id=id;policy.edited_history_limit=before.history_index(owner);}
    const auto& previous=state->session.calculated_boundaries();
    // A thickening consumes the native shell. Preserve the actual earlier
    // history boundaries for upstream face references and their chosen sides.
    if(!existing&&!previous.empty()&&next.history.back().id==owner) {
        policy.edited_document_id=id;
        policy.edited_history_limit=next.history.size()-1;
        policy.reuse_unchanged_local_sketch_references=true;
        policy.reuse_unchanged_reference_resolution=true;
        policy.unchanged_last_operation_owner=owner;
    }
    policy.publish_complete_history=true;
    policy.history_reference_baseline=previous.empty()?nullptr:&previous;
    auto calculated=calculate_part_with_resolved_references(kernel,next,&previous,policy);
    if(next.serialized()==before.serialized()){state->session.update_calculated_boundaries(std::move(calculated));return false;}
    commit_part_document(live,id,std::move(next),std::move(calculated));return true;
}
}
