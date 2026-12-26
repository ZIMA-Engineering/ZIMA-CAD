#include <zima/workspace/stock_measurements.hpp>
#include <zima/workspace/opening_operations.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/relation_operations.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/document/placement_surface.hpp>
#include <zima/document/sketch_placement.hpp>
#include <cmath>
#include <algorithm>

namespace zima::workspace {
namespace {
bool opening_axis_source(const document::ConstructionReference& ref,
        const kernel::ViewerReferenceGeometry& geometry) {
    if(ref.orientation_only || ref.use_angle || ref.perpendicular_distance || ref.owner_id.empty())return false;
    if(ref.use_axis) {
        const auto* surface=document::placement_surface(ref,geometry);
        return surface && document::placement_surface_has_axis(*surface);
    }
    return std::ranges::any_of(geometry.axes,[&](const auto& item) {
        const auto& key=item.reference;
        return ref.owner_id==key.owner_id && ref.semantic_key==key.semantic_key &&
            ref.instance_path==key.instance_path;
    });
}
void require_opening(const document::HistoryContainer& value) {
    if(value.feature_kind!=document::FeatureKind::Thread)
        throw OpeningOperationError("wrong_feature","This container is not an opening.");
}
void validate(const document::HistoryContainer& value) {
    require_opening(value);
    for(const auto& [name,number]:opening_dimensions(value)) {
        const bool angle=name=="chamfer_angle"||name=="drill_point_angle";
        const bool runout=name=="runout_pitch_factor";
        if(!std::isfinite(number)||number<(angle?1.0:runout?0.0:0.001)||number>(angle?179.0:runout?100.0:1000000.0))
            throw OpeningOperationError("invalid_arguments","Opening dimension is outside the supported range.");
    }
    if(value.combine_mode!=document::CombineMode::Subtract || value.thread.side!=document::ThreadSide::Internal ||
        value.thread.extent_mode!=document::ProfileExtentMode::OneSide)
        throw OpeningOperationError("invalid_arguments","An opening removes material in one direction.");
    if(value.thread.enabled&&value.thread.profile_diameter>=value.thread.nominal_diameter)
        throw OpeningOperationError("invalid_arguments","The bore diameter must be smaller than the nominal thread diameter.");
    if(value.thread.end_condition_forward!=document::EndCondition::Length && value.hole.drill_point_enabled)
        throw OpeningOperationError("invalid_arguments","A drill point requires a blind opening.");
}
}
void orient_opening_axis(document::HistoryContainer& value,const kernel::ViewerReferenceGeometry& geometry) {
    auto& refs=value.placement.references;
    if(value.feature_kind!=document::FeatureKind::Thread || refs.empty())return;
    // A standalone Opening drills along local Z. Once an entry face is
    // supplied it uses the standard FRONT work plane and drills along -Y.
    // Change the pending role only. Existing documents keep their authored frame.
    if(std::ranges::any_of(refs,[](const auto& ref) {
        return !ref.orientation_only && ref.supports_offset && !ref.perpendicular_distance && !ref.owner_id.empty();
    }))return;
    const auto axis=std::ranges::find_if(refs,[&](const auto& ref) {
        return ref.orientation_drives_rotation && ref.orientation_role=="front" && opening_axis_source(ref,geometry);
    });
    if(axis==refs.end())return;
    for(auto& ref:refs)if(ref.orientation_drives_rotation) {
        if(ref.orientation_role=="front")ref.orientation_role="top";
        else if(ref.orientation_role=="top")ref.orientation_role="front";
    }
}
std::optional<document::ExtrusionDirection> opening_entry_direction(
        const document::HistoryContainer& value,const kernel::ViewerReferenceGeometry& geometry) {
    if(value.feature_kind!=document::FeatureKind::Thread||
        document::placement_references_use_whole_origin(value.placement.references))return {};
    // An infinite axis alone has no material-entry side. Wait for its planar
    // station reference, rather than guessing from the axis's arbitrary sign.
    const bool axis=std::ranges::any_of(value.placement.references,[&](const auto& ref){
        return opening_axis_source(ref,geometry);
    });
    if(!axis)return {};
    auto placement=value.placement;
    normalize_owned_profile_front_references(placement.references);
    if(!document::resolve_placement(placement,geometry))return {};
    const auto forward=document::construction_direction_from_local_axis("y",
        {placement.rotation_x,placement.rotation_y,placement.rotation_z});
    for(const auto& ref:placement.references) {
        if(ref.orientation_only||!ref.supports_offset||ref.use_angle||ref.perpendicular_distance)continue;
        const auto* surface=document::placement_surface(ref,geometry);
        if(!surface||surface->kind!=kernel::SurfaceGeometry::Kind::Plane)continue;
        const auto projected=document::project_placement_surface(*surface,{placement.x,placement.y,placement.z});
        if(!projected)continue;
        // Opening's referenced forward ray is local -Y. A negative dot
        // product with the outward normal enters the selected material side.
        const auto normal=projected->normal;
        const double dot=-(forward.x*normal.x+forward.y*normal.y+forward.z*normal.z);
        if(std::abs(dot)<1e-9)continue;
        return dot<0?document::ExtrusionDirection::Forward:document::ExtrusionDirection::Reverse;
    }
    return {};
}
std::vector<std::pair<std::string,double>> opening_dimensions(const document::HistoryContainer& value) {
    require_opening(value);const auto& p=value.thread;
    return {{"nominal_diameter",p.nominal_diameter},{"pitch",p.pitch},{"bore_diameter",p.profile_diameter},
        {"bore_length",p.bore_length},{"thread_length",p.length_forward},{"chamfer_depth",p.chamfer_depth},
        {"chamfer_angle",p.chamfer_angle_degrees},{"drill_point_angle",value.hole.drill_point_angle_degrees},
        {"runout_pitch_factor",p.runout_pitch_factor}};
}
bool commit_opening(Workspace& workspace,const kernel::OcctKernel& kernel,const std::string& document_id,
    document::HistoryContainer committed,OpeningEditMode mode) {
    auto* state=workspace.open_part(document_id);
    if(!state)throw OpeningOperationError("unsupported_document","Opening operations require an open Part.");
    normalize_owned_profile_front_references(committed.placement.references);
    validate(committed);
    const auto container_id=committed.id;
    const auto& before=state->session.document();const auto* existing=before.find_container(committed.id);
    auto policy=feature_definition_calculation_policy(before,state->session.calculated_boundaries(),committed.id);
    if(mode==OpeningEditMode::Replace) {
        if(!existing)throw OpeningOperationError("container_not_found","The requested container does not exist.");
        require_opening(*existing);
        if(existing->feature_id!=committed.feature_id||existing->feature_parent_id!=committed.feature_parent_id||existing->container_origin!=committed.container_origin)
            throw OpeningOperationError("identity_changed","Editing must preserve the container identity.");
        const auto& old=existing->hole;const auto& now=committed.hole;
        if(old.sketch_id!=now.sketch_id||old.circle_id!=now.circle_id||old.chamfer_sketch_id!=now.chamfer_sketch_id||
            old.tip_sketch_id!=now.tip_sketch_id||old.chamfer_point_ids!=now.chamfer_point_ids||old.tip_point_ids!=now.tip_point_ids||
            old.chamfer_axis_segment_id!=now.chamfer_axis_segment_id||old.tip_axis_segment_id!=now.tip_axis_segment_id)
            throw OpeningOperationError("identity_changed","Editing must preserve the opening profile identities.");
        if(*existing==committed)return false;
        policy.edited_document_id=document_id;policy.edited_history_limit=before.history_index(committed.id);
    } else if(existing||committed.id.empty()||committed.feature_id.empty())
        throw OpeningOperationError("identity_changed","A new container must have a new nonempty identity.");
    const auto* body=existing?before.body_owner_for_object(committed.id):before.body_history.find(before.body_history.active_body_id());
    if(body&&body->derived_copy)throw OpeningOperationError("read_only_body","A derived Body cannot be edited directly.");
    auto next=before;
    if(existing)*next.find_container(committed.id)=std::move(committed);
    else {next.insert_history_entry(document::PartHistoryKind::Feature,committed.id);next.history.push_back(std::move(committed));}
    // Same placement resolution and explicit calculation as current Otvor OK.
    const auto& previous=state->session.calculated_boundaries();
    auto& parameters=next.find_container(container_id)->thread;
    const auto prepare=[&](document::EndCondition condition,auto& targets,bool thread_end) {
        if(condition!=document::EndCondition::UpTo)return;
        if(targets.size()!=1)throw OpeningOperationError("missing_reference","Select exactly one opening end reference.");
        targets.front()=prepare_opening_end_target(next,previous,*next.find_container(container_id),targets.front(),thread_end);
    };
    prepare(parameters.end_condition_forward,parameters.end_targets_forward,false);
    if(parameters.enabled)prepare(parameters.length_end_condition,parameters.length_end_targets,true);
    if(existing && *next.find_container(container_id)==*existing)return false;
    if(!next.relations.empty()) {
        // Resolve derived dimensions on the private draft before an opening's
        // kernel definition validates its thread/runout against the bore. A
        // driver edit and its derived bore belong to the same transaction.
        apply_relation_dimensions(next,document::physical_values(before,previous));
        // Physical relation outputs cannot drive dimensions. Keep exact
        // aggregate analysis outside this geometry transaction.
        policy.refresh_physical_properties=false;
    }
    auto references=construction_reference_source_geometry(previous);
    append_reference_geometry(references,next.origin_viewer_mesh().original_references);
    append_reference_geometry(references,next.construction_viewer_mesh().original_references);
    next.resolve_constructions(references);
    auto calculated=calculate_part_with_resolved_references(kernel,next,&previous,policy);
    static_cast<void>(refresh_sketch_external_references(next,calculated));
    apply_relation_parameters(next,part_relation_values(next,calculated));
    state->session.commit(std::move(next),std::move(calculated));return true;
}
} // namespace zima::workspace
