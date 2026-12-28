#include <zima/workspace/sheet_form_operations.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/operation_input.hpp>
#include <zima/document/sheet_form_definition.hpp>
#include <zima/document/solid_state_reference_views.hpp>
#include <zima/document/metadata.hpp>
#include <zima/document/sheet_form_dimensions.hpp>
#include <nlohmann/json.hpp>
#include <cmath>
#include <format>
#include <numbers>
#include <zima/workspace/relation_operations.hpp>
namespace zima::workspace {
namespace {
void fit_corner(const kernel::OcctKernel& kernel,document::HistoryContainer& feature,
                const kernel::ViewerReferenceGeometry& geometry) {
    auto& value=feature.sheet_form;
    if(!value.definition||value.definition->find("FORM_ANGLE")==std::string::npos)return;
    auto source=document::stored_sheet_form_definition(value);
    if(!source.bend_angle)return;
    const auto angle=document::sheet_form_bend_angle(feature.placement,geometry);
    if(!angle||std::abs(*angle-*source.bend_angle)<=1e-10)return;
    auto& part=source.part;
    const double input=part.document_units.at("Angle")=="rad"?*angle:*angle*180./std::numbers::pi;
    part.user_parameters.at("FORM_ANGLE")=part.user_parameter_values["FORM_ANGLE"][""]=std::format("{}",input);
    apply_relation_dimensions(part,{});
    part.resolve_constructions();
    // Native solid snapshots require the cutter's measured volume even
    // when the destination runs an interactive geometry-only calculation.
    PartCalculationPolicy policy;policy.reject_errors=true;policy.refresh_physical_properties=true;
    const auto calculated=calculate_part_with_resolved_references(kernel,part,source.calculated.get(),policy);
    const auto updated=document::sheet_form_definition(part,calculated);
    if(updated.bodies!=value.bodies||!updated.bend_angle||std::abs(*updated.bend_angle-*angle)>1e-10)
        throw std::invalid_argument("Invalid FORM definition.");
    auto packet=std::make_shared<const std::string>(part.serialized(calculated).dump());
    value.surface=updated.surface;
    value.definition=std::move(packet);
}
bool resolve_draft(const document::DocumentSession& session,
        document::HistoryContainer& feature,const kernel::OcctKernel* engine) {
    if(feature.feature_kind!=document::FeatureKind::SheetForm)return false;
    auto candidate=session.document();
    const bool editing=candidate.find_container(feature.id)!=nullptr;
    if(editing)*candidate.find_container(feature.id)=feature;
    else {
        candidate.insert_history_entry(document::PartHistoryKind::Feature,feature.id);
        candidate.history.push_back(feature);
    }
    const auto& calculated=session.calculated_boundaries();
    const auto* input=calculated_operation_input(session,editing?feature.id:std::string{});
    if(!input){feature.placement.reference_valid=false;return false;}
    auto references=construction_reference_source_geometry(calculated);
    {
        // Final Boolean faces can have different boundary orientation from
        // the supports on which this FORM was placed. Read the actual input,
        // retaining exact native identities and their authored side.
        kernel::ViewerMesh mesh;mesh.original_references=input->mesh.original_references;
        if(const auto* body=candidate.body_owner_for_object(feature.id)) {
            std::set<document::HistoryReferenceView::Owner> owners;
            const auto collect=[&](const auto& reference) {
                const auto* owner=candidate.body_owner_for_object(reference.owner_id);
                if(reference.instance_path.empty()&&owner&&owner->scope.id==body->scope.id)
                    owners.emplace(reference.owner_id,reference.instance_path);
            };
            for(const auto& face:references.triangle_references)collect(face);
            for(const auto& edge:references.edges)collect(edge.reference);
            for(const auto& point:references.points)collect(point.reference);
            for(const auto& axis:references.axes)collect(axis.reference);
            document::history_reference_detail::retain(references,owners,false);
            mesh=candidate.place_body_mesh(std::move(mesh),body->scope.id);
        } else references={};
        append_reference_geometry(references,std::move(mesh.original_references));
    }
    if(!calculated.empty())references=document::solid_state_editor_reference_geometry(
        candidate,calculated.back(),feature.id,std::move(references));
    append_reference_geometry(references,candidate.sketch_placement_reference_geometry(feature.id));
    append_reference_geometry(references,candidate.origin_viewer_mesh().original_references);
    append_reference_geometry(references,candidate.construction_viewer_mesh().original_references);
    append_reference_geometry(references,candidate.history_origin_reference_geometry_before(feature.id));
    references=candidate.construction_reference_geometry_for(feature.id,std::move(references));
    if(!document::resolve_sheet_form_feature_placement(feature.sheet_form,feature.placement,references))return false;
    if(engine)fit_corner(*engine,feature,references);
    return true;
}
}
bool resolve_sheet_form_draft(const document::DocumentSession& session,document::HistoryContainer& feature) {
    return resolve_draft(session,feature,nullptr);
}
void refresh_sheet_form_angles(const kernel::OcctKernel& kernel,document::PartDocument& part,
        const kernel::ViewerReferenceGeometry& references,const document::HistoryReferenceViews& views) {
    const document::HistoryReferenceResolver resolver(references,views);
    for(auto& feature:part.history) {
        if(feature.feature_kind!=document::FeatureKind::SheetForm||feature.suppressed||
           !feature.placement.reference_valid||part.removed_reference_states.contains(feature.id))continue;
        const auto* body=part.body_owner_for_object(feature.id);
        if(!body||body->suppressed)continue;
        const auto row=std::ranges::find(body->entries,feature.id,&document::PartHistoryEntry::id);
        if(row==body->entries.end()||static_cast<std::size_t>(row-body->entries.begin())>=body->cursor)continue;
        // The angle is invariant under the owning Body's rigid transform.
        if(views.empty())fit_corner(kernel,feature,references);
        else {
            auto input=references;
            resolver.enter(feature.id,input);
            fit_corner(kernel,feature,input);
        }
    }
}
namespace {
bool commit_form(Workspace& live,const kernel::OcctKernel& kernel,
        const std::string& id,document::HistoryContainer feature,bool strict=false) {
    auto* state=live.open_part(id);
    if(!state||feature.feature_kind!=document::FeatureKind::SheetForm)
        throw std::invalid_argument("FORM requires an open Part.");
    const auto& before=state->session.document();const auto* existing=before.find_container(feature.id);
    if(existing&&(existing->feature_kind!=feature.feature_kind||existing->feature_id!=feature.feature_id||
        existing->feature_parent_id!=feature.feature_parent_id||existing->container_origin!=feature.container_origin))
        throw std::invalid_argument("FORM editing must preserve feature identity.");
    const auto* body=existing?before.body_owner_for_object(feature.id):before.body_history.find(before.body_history.active_body_id());
    if(!body||body->derived_copy||body->scope.id!=before.body_history.active_body_id())
        throw std::invalid_argument("Activate an editable Body before inserting FORM.");
    document::validate_native_metadata_text(feature.name);
    if(feature.name.empty())throw std::invalid_argument("Specify a FORM feature name.");
    document::validate_sheet_form_parameters(feature.sheet_form);
    if(existing&&*existing==feature)return false;
    if(!feature.sheet_form.support.valid()||!feature.sheet_form.support.instance_path.empty())
        throw std::invalid_argument("Select a planar outer sheet face for FORM.");
    const auto* support=before.body_owner_for_object(feature.sheet_form.support.owner_id);
    const auto boundary=existing?before.history_index(feature.id):before.effective_history_cursor();
    if(!support||support->scope.id!=body->scope.id||
        before.history_index(feature.sheet_form.support.owner_id)>=boundary)
        throw std::invalid_argument("Select a preceding sheet face in the active Body.");
    // Definition replacement is pending until the whole candidate commits.
    // Complete native role validation consumes the persisted packet, not OCCT.
    static_cast<void>(document::stored_sheet_form_definition(feature.sheet_form));
    auto next=before;const auto owner=feature.id;
    if(existing)*next.find_container(owner)=std::move(feature);
    else {next.insert_history_entry(document::PartHistoryKind::Feature,owner);next.history.push_back(std::move(feature));}
    // Resolve the pending FORM in its actual Body-local native input frame
    // before calculating. Viewer/display Euler angles may describe the same
    // frame with +180 rather than -180; settling them after calculation would
    // unnecessarily rebuild the same offset, boolean and result packets.
    // Rebuild a private cutter only when its input angle actually changes.
    static_cast<void>(resolve_draft(state->session,*next.find_container(owner),&kernel));
    auto policy=feature_definition_calculation_policy(before,state->session.calculated_boundaries(),owner);
    if(existing){policy.edited_document_id=id;policy.edited_history_limit=before.history_index(owner);}
    if(strict){policy.reject_errors=true;policy.edited_history_limit.reset();}
    auto calculated=calculate_part_with_resolved_references(kernel,next,&state->session.calculated_boundaries(),policy);
    if(next.serialized()==before.serialized()){state->session.update_calculated_boundaries(std::move(calculated));return false;}
    commit_part_document(live,id,std::move(next),std::move(calculated));return true;
}
}
bool commit_sheet_form(Workspace& live,const kernel::OcctKernel& kernel,
        const std::string& id,document::HistoryContainer feature) {
    return commit_form(live,kernel,id,std::move(feature));
}
bool set_sheet_form_dimension(Workspace& live,const kernel::OcctKernel& kernel,
        const std::string& id,const std::string& owner,const std::string& key,double value) {
    const auto* state=live.open_part(id);const auto* existing=state?state->session.document().find_container(owner):nullptr;
    if(!existing||existing->feature_kind!=document::FeatureKind::SheetForm)throw std::invalid_argument("FORM requires an open Part.");
    auto source=document::stored_sheet_form_definition(existing->sheet_form);
    if(!document::edit_sheet_form_internal_dimension(source.part,key,value))return false;
    const auto expected=document::sheet_form_internal_dimension_value(source.part,key);
    PartCalculationPolicy policy;policy.reject_errors=true;
    // A linked Shell needs a newly measured solid cutter after a section edit.
    policy.refresh_physical_properties=!source.solid_cut_supports.empty();
    auto calculated=calculate_part_with_resolved_references(kernel,source.part,source.calculated.get(),policy);
    const auto actual=document::sheet_form_internal_dimension_value(source.part,key);
    if(!expected||!actual||std::abs(*actual-*expected)>1e-10*(1.+std::abs(*expected))||
        (*expected==0.&&std::signbit(*expected)!=std::signbit(*actual)))
        throw std::invalid_argument("Zadanou hodnotu nelze použít: je mimo meze nebo odporuje vazbám skici.");
    const auto definition=document::sheet_form_definition(source.part,calculated);
    if(definition.bodies!=source.bodies)throw std::invalid_argument("FORM editing must preserve feature identity.");
    auto feature=*existing;feature.sheet_form.surface=definition.surface;
    feature.sheet_form.definition=std::make_shared<const std::string>(source.part.serialized(calculated).dump());
    return commit_form(live,kernel,id,std::move(feature),true);
}
}
