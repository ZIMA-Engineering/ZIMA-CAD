#include <zima/workspace/mech_spline_operations.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/workspace/operation_input.hpp>
#include <zima/workspace/history_deletion.hpp>
#include <zima/workspace/history_policy.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/origin_display_operations.hpp>
#include <zima/workspace/sheet_profile_operations.hpp>
#include <zima/document/spline_catalog.hpp>
#include <zima/document/boundary_surface.hpp>
#include <zima/document/placement_orientation.hpp>
#include <zima/document/profile_targets.hpp>
#include <zima/kernel/pattern_geometry.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace zima::workspace {
namespace {
using V=kernel::Vec3;
double dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
V sub(V a,V b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
V mul(V a,double k){return {a.x*k,a.y*k,a.z*k};}
V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
V unit(V a){const double n=std::sqrt(dot(a,a));if(!std::isfinite(n)||n<1.e-10)throw std::invalid_argument("Invalid spline axis frame");return mul(a,1/n);}
void numeric_frame(document::HistoryContainer& cut,const sketcher::Sketch& s) {
    const auto x=s.resolved_x_axis,y=s.resolved_y_axis,z=s.resolved_normal;
    const double ry=std::asin(std::clamp(-x.z,-1.,1.)),scale=180/std::numbers::pi;
    const double rx=std::abs(std::cos(ry))>1.e-9?std::atan2(y.z,z.z):0.;
    const double rz=std::abs(std::cos(ry))>1.e-9?std::atan2(x.y,x.x):std::atan2(-y.x,y.y);
    auto& p=cut.placement;p={};p.x=s.resolved_origin.x;p.y=s.resolved_origin.y;p.z=s.resolved_origin.z;
    p.rotation_x=p.absolute_rotation_x=p.rotation_offset_x=rx*scale;
    p.rotation_y=p.absolute_rotation_y=p.rotation_offset_y=ry*scale;
    p.rotation_z=p.absolute_rotation_z=p.rotation_offset_z=rz*scale;
}
kernel::ViewerReferenceGeometry with_datums(const document::PartDocument& doc,const std::string& id,
        kernel::ViewerReferenceGeometry input,bool local=true) {
    auto datums=doc.origin_viewer_mesh().original_references;
    document::history_reference_detail::append(datums,doc.history_origin_reference_geometry_before(id));
    document::history_reference_detail::append(datums,doc.construction_viewer_mesh().original_references);
    if(local)datums=doc.construction_reference_geometry_for(id,std::move(datums));
    document::history_reference_detail::append(input,datums);
    return local?input:doc.construction_reference_geometry_for(id,std::move(input));
}
void validate_sources(const document::PartDocument& doc,const document::HistoryContainer& value) {
    HistoryDependencyCollector construction_owners;
    for(const auto& object:doc.constructions)
        construction_owners.register_construction(object,object.id);
    auto origins=doc.origin_viewer_mesh().original_references;
    document::history_reference_detail::append(origins,doc.body_origin_reference_geometry());
    document::history_reference_detail::append(origins,doc.history_origin_reference_geometry_before(value.id));
    const auto validate=[&](const auto& ref) {
        if(ref.owner_id.empty())return;
        const auto same=[&](const auto& r){return r.owner_id==ref.owner_id&&r.semantic_key==ref.semantic_key&&r.instance_path==ref.instance_path;};
        const bool datum=std::ranges::any_of(origins.triangle_references,same)||
            std::ranges::any_of(origins.axes,[&](const auto& a){return same(a.reference);})||
            std::ranges::any_of(origins.points,[&](const auto& p){return same(p.reference);});
        const auto alias=construction_owners.owners.find(ref.owner_id);
        const auto& owner=alias==construction_owners.owners.end()?ref.owner_id:alias->second;
        if(!ref.instance_path.empty()||(!datum&&!document::boundary_surface_owner_allowed(doc,value.id,owner)))
            throw std::invalid_argument("Spline references must precede the spline in the active Body");
    };
    for(const auto& ref:value.placement.references)validate(ref);
    for(const auto& side:value.feature.sides)for(const auto& target:side.targets)validate(target.reference);
}
}

document::HistoryContainer create_mech_spline() {
    auto parent=document::PartDocument::create_feature_container("pending-spline-tool");
    parent.feature_kind=document::FeatureKind::MechSpline;
    parent.combine_mode=document::CombineMode::Subtract;parent.name="Straight-sided spline";
    parent.feature.rotation_axis_visible=false;
    for(auto& side:parent.feature.sides)side.angle_degrees=45.;
    return parent;
}

MechSplineDraft resolve_mech_spline_draft(document::HistoryContainer parent,const kernel::ViewerReferenceGeometry& refs,
        document::HistoryContainer cut,document::HistoryContainer pattern) {
    if(parent.feature_kind!=document::FeatureKind::MechSpline)throw std::invalid_argument("Invalid straight-sided spline section");
    auto placement=parent.placement;
    if(!document::resolve_placement(placement,refs))throw std::invalid_argument("Spline placement references are unavailable");
    std::optional<std::pair<V,V>> axis;
    parent.mech_spline.support_diameter.reset();
    for(const auto& reference:placement.references) {
        if(reference.orientation_only)continue;
        const auto same=[&](const auto& r){return r.owner_id==reference.owner_id&&r.semantic_key==reference.semantic_key&&r.instance_path==reference.instance_path;};
        const auto face=std::ranges::find_if(refs.triangle_references,same);
        if(reference.use_axis&&face!=refs.triangle_references.end()&&face->surface&&face->surface->kind==kernel::SurfaceGeometry::Kind::Cylinder&&!face->surface_result) {
            if(axis)throw std::invalid_argument("Select one shaft axis for the spline");
            axis={{face->surface->origin,mul(face->surface->axis,reference.flip?-1.:1.)}};
            parent.mech_spline.internal=face->surface->reversed;
            parent.mech_spline.support_diameter=2.*face->surface->radius;
        } else if(const auto native=std::ranges::find_if(refs.axes,[&](const auto& a){return same(a.reference);});native!=refs.axes.end()) {
            if(axis)throw std::invalid_argument("Select one shaft axis for the spline");
            axis={{native->point,mul(native->direction,reference.flip?-1.:1.)}};
        }
    }
    // Whole-Origin entry supplies its exact origin and Z axis through the
    // established placement solver; the authored shaft/hub choice stays explicit.
    const auto frame=kernel::annotation_frame({},
        {placement.rotation_x,placement.rotation_y,placement.rotation_z});
    const V origin{placement.x,placement.y,placement.z};
    if(!axis&&document::placement_references_use_whole_origin(placement.references))
        axis={{origin,frame.axes[2]}};
    if(!axis)throw std::invalid_argument("Select one shaft axis for the spline");
    const auto z=unit(axis->second),delta=sub(origin,axis->first);
    if(std::sqrt(dot(sub(delta,mul(z,dot(delta,z))),sub(delta,mul(z,dot(delta,z)))))>1.e-7)
        throw std::invalid_argument("Spline origin must lie on the shaft axis");
    auto x=frame.axes[0];x=sub(x,mul(z,dot(x,z)));
    if(dot(x,x)<1.e-12){x=frame.axes[1];x=sub(x,mul(z,dot(x,z)));}
    x=unit(x);const auto y=cross(z,x);
    document::select_spline_size(parent.mech_spline);parent.placement=placement;
    for(auto& side:parent.feature.sides) {
        if(!((side.operation==document::FeatureSideOperation::Extrusion&&side.extrusion_extent==document::EndCondition::UpTo)||
             (side.operation==document::FeatureSideOperation::Revolution&&side.rotation_extent==document::FeatureRotationExtent::UpTo)))continue;
        if(side.targets.empty())throw std::invalid_argument("Select at least one Feature end reference.");
        for(auto& target:side.targets) {
            const auto resolved=document::resolve_profile_target(target,refs);
            if(!resolved)throw std::invalid_argument("Select a target point, plane or planar face.");
            target=*resolved;
        }
    }
    const auto identify=[](document::HistoryContainer& child,const std::string& id) {
        child.id=id;child.feature_id=id+":feature";child.feature_parent_id=id;
        child.container_origin=document::create_container_origin(id);
    };
    if(cut.id.empty()){cut=document::PartDocument::create_feature_container("pending-spline-tool");identify(cut,parent.id+":cut");}
    if(pattern.id.empty()){pattern=document::PartDocument::create_sketch_container();identify(pattern,parent.id+":pattern");pattern.name="Pole";}
    auto section=document::spline_tool_section(cut.id,parent.mech_spline);
    section.resolved_origin=origin;section.resolved_x_axis=x;section.resolved_y_axis=y;section.resolved_normal=z;
    parent.feature.sketch_id=section.id;parent.feature.axis_segment_id=section.id+":runout-axis";
    parent.feature.type=document::FeatureType::Modeling;parent.feature.result_type=document::ProfileResultType::Solid;
    cut.feature_kind=document::FeatureKind::Feature;cut.feature=parent.feature;
    cut.combine_mode=document::CombineMode::Subtract;cut.mech_spline_binding={parent.id,"cut"};
    cut.suppressed=parent.suppressed;numeric_frame(cut,section);
    pattern.feature_kind=document::FeatureKind::DerivedCopy;pattern.combine_mode=document::CombineMode::Subtract;
    pattern.mech_spline_binding={parent.id,"pattern"};pattern.suppressed=parent.suppressed;
    pattern.placement=cut.placement;pattern.derived_copy={};pattern.derived_copy.source_ids={cut.id};
    pattern.derived_copy.reference.owner_id=pattern.id+":origin";
    pattern.derived_copy.reference.semantic_key="origin:axis:z";
    kernel::PatternRequest request;request.circular=true;request.count=parent.mech_spline.teeth;
    request.full_circle=true;request.origin=origin;request.axis=z;
    pattern.derived_copy.pattern=kernel::validated_pattern(request);
    return {std::move(parent),std::move(cut),std::move(pattern),std::move(section)};
}

#include "mech_spline_preview.inc"

std::vector<kernel::ViewerEdge> mech_spline_preview_edges(const MechSplineDraft& draft,
        const document::PartDocument* reference_document,const kernel::ViewerMesh& input_mesh) {
    document::PartDocument carrier;carrier.sketches.push_back(draft.section);
    if(draft.parent.mech_spline.trim_runout)for(std::size_t side=0;side<2;++side)
        if(draft.cut.feature.effective_side(side).operation==document::FeatureSideOperation::Revolution) {
            auto straight=draft.cut,rotary=draft.cut;
            straight.feature.sides[side].operation=document::FeatureSideOperation::None;
            rotary.feature.sides[1-side].operation=document::FeatureSideOperation::None;
            auto wire=carrier.feature_preview_edges(straight,input_mesh,reference_document);
            auto rounded=bounded_runout_wire(draft,carrier.feature_preview_edges(rotary,input_mesh,reference_document));
            wire.insert(wire.end(),rounded.begin(),rounded.end());
            return pattern_mech_spline_preview_edges(draft,wire);
        }
    return pattern_mech_spline_preview_edges(draft,
        carrier.feature_preview_edges(draft.cut,input_mesh,reference_document));
}
std::vector<kernel::ViewerEdge> pattern_mech_spline_preview_edges(
        const MechSplineDraft& draft,const std::vector<kernel::ViewerEdge>& edges) {
    auto result=edges;
    const auto pattern=kernel::validated_pattern(*draft.pattern.derived_copy.pattern);
    for(unsigned tooth=1;tooth<pattern.count;++tooth)for(auto edge:edges) {
        for(auto& point:edge.points)point=kernel::pattern_point(point,pattern,tooth);
        if(edge.exact_spline)for(auto& pole:edge.exact_spline->poles)pole=kernel::pattern_point(pole,pattern,tooth);
        edge.reference.semantic_key="tooth:"+std::to_string(tooth)+":"+edge.reference.semantic_key;
        result.push_back(std::move(edge));
    }
    for(auto& edge:result){edge.reference.owner_id=draft.parent.id;edge.display_owner_id=draft.parent.id;}
    return result;
}

document::PartDocument prepare_mech_spline(const document::PartDocument& before,
        document::HistoryContainer parent,const kernel::ViewerReferenceGeometry& refs) {
    const auto* existing=before.find_container(parent.id);
    const auto* owner=existing?before.body_owner_for_object(parent.id):before.body_history.find(before.body_history.active_body_id());
    if(!owner||owner->derived_copy||owner->suppressed||owner->scope.id!=before.body_history.active_body_id())
        throw std::invalid_argument("Spline requires an editable Part Body");
    validate_sources(before,parent);
    document::HistoryContainer cut,pattern;
    std::set<std::string> old_ids{parent.id};
    for(const auto& child:before.history)if(child.mech_spline_binding.parent_id==parent.id) {
        old_ids.insert(child.id);
        if(child.mech_spline_binding.role=="cut")cut=child;
        if(child.mech_spline_binding.role=="pattern")pattern=child;
    }
    auto draft=resolve_mech_spline_draft(std::move(parent),refs,std::move(cut),std::move(pattern));
    parent=draft.parent;
    auto next=before;
    auto graph=next.body_history;auto body=*owner;auto insertion=body.cursor;
    if(existing){const auto row=std::ranges::find(body.entries,parent.id,&document::PartHistoryEntry::id);
        if(row==body.entries.end())throw std::invalid_argument("Invalid MECH child binding");insertion=static_cast<std::size_t>(row-body.entries.begin());}
    std::size_t removed{};for(std::size_t i=0;i<body.cursor;++i)if(old_ids.contains(body.entries[i].id))++removed;
    std::erase_if(body.entries,[&](const auto& entry){return old_ids.contains(entry.id);});body.cursor-=removed;
    std::vector<document::PartHistoryEntry> entries;
    std::vector<document::HistoryContainer> children{parent,draft.cut,draft.pattern};
    for(const auto& child:children)entries.push_back({document::PartHistoryKind::Feature,child.id});
    body.entries.insert(body.entries.begin()+static_cast<std::ptrdiff_t>(insertion),entries.begin(),entries.end());
    if(insertion<=body.cursor)body.cursor+=entries.size();graph.update_body(std::move(body));
    for(auto& child:children) {
        if(auto* old=next.find_container(child.id))*old=std::move(child);else next.history.push_back(std::move(child));
    }
    const auto old=std::ranges::find(next.sketches,draft.section.id,&sketcher::Sketch::id);
    if(old==next.sketches.end())next.sketches.push_back(std::move(draft.section));else *old=std::move(draft.section);
    next.set_body_history(std::move(graph));
    std::vector<std::string> ids;for(const auto& entry:entries){ids.push_back(entry.id);next.reference_errors.erase(entry.id);}
    resolve_sheet_feature_drafts(next,ids,refs);
    next.validate_mech_splines();return next;
}

bool refresh_mech_splines(document::PartDocument& doc,const kernel::ViewerReferenceGeometry& refs,
        const document::HistoryReferenceViews& views) {
    std::vector<std::string> ids;for(const auto& feature:doc.history)
        if(feature.feature_kind==document::FeatureKind::MechSpline&&!feature.suppressed)ids.push_back(feature.id);
    bool changed=false;const document::HistoryReferenceResolver resolver(refs,views);
    for(const auto& id:ids) {
        const auto* owner=doc.body_owner_for_object(id);if(!owner||owner->suppressed)continue;
        const auto row=std::ranges::find(owner->entries,id,&document::PartHistoryEntry::id);
        if(row==owner->entries.end()||static_cast<std::size_t>(row-owner->entries.begin())>=owner->cursor)continue;
        try {
            // A pruned dependency is not permission to solve a different,
            // less constrained placement. Keep the entire compound's frame
            // until the ordinary reference-replacement lifecycle repairs it.
            if(doc.removed_reference_states.contains(id))
                throw std::invalid_argument(removed_reference_message);
            auto input=doc;auto graph=input.body_history;const auto active=graph.active_body_id();
            graph.activate(owner->scope.id);input.set_body_history(std::move(graph));
            auto local=refs;resolver.enter(id,local);local=with_datums(doc,id,std::move(local),false);
            auto next=prepare_mech_spline(input,*input.find_container(id),local);
            graph=next.body_history;graph.activate(active);next.set_body_history(std::move(graph));
            const bool sketches=next.sketches.size()!=doc.sketches.size()||std::ranges::any_of(next.sketches,[&](const auto& s){
                const auto old=std::ranges::find(doc.sketches,s.id,&sketcher::Sketch::id);return old==doc.sketches.end()||old->serialized()!=s.serialized();});
            if(next.history!=doc.history||sketches||next.reference_errors!=doc.reference_errors||next.body_history.bodies()!=doc.body_history.bodies()) {
                doc=std::move(next);changed=true;
            }
        }catch(const std::exception& error) {
            for(const auto& child:doc.history)if(child.id==id||child.mech_spline_binding.parent_id==id) {
                auto& message=doc.reference_errors[child.id];if(message!=error.what()){message=error.what();changed=true;}
            }
        }
    }
    return changed;
}

bool commit_mech_spline(Workspace& live,const kernel::OcctKernel& engine,const std::string& id,document::HistoryContainer parent) {
    auto* state=live.open_part(id);if(!state)throw std::invalid_argument("Spline requires an editable Part Body");
    const auto& before=state->session.document();const auto* existing=before.find_container(parent.id);
    if(existing&&*existing==parent)return false;
    if(const auto changed=commit_rotation_axis_display_only(live,id,parent))return *changed;
    const auto rollback=existing?state->session.rollback_boundary(parent.id):std::nullopt;
    const auto* input=existing?(rollback&&rollback->input_body?&*rollback->input_body:nullptr):calculated_operation_input(state->session,{});
    if(!input)throw std::invalid_argument("Spline requires calculated input material");
    auto pending=before;
    if(existing)*pending.find_container(parent.id)=parent;
    else {pending.history.push_back(parent);pending.insert_history_entry(document::PartHistoryKind::Feature,parent.id);}
    document::PartDocument next;
    try {next=prepare_mech_spline(pending,parent,with_datums(pending,parent.id,input->mesh.original_references));}
    catch(const std::invalid_argument& error) {
        const auto* attempt=ModelingConfirmationAttempt::current();if(!attempt||!attempt->applies(before))throw;
        const auto* body=pending.body_owner_for_object(parent.id);
        if(!body||body->derived_copy||body->suppressed||body->scope.id!=pending.body_history.active_body_id())throw;
        next=std::move(pending);
        for(auto& child:next.history)if(child.id==parent.id||child.mech_spline_binding.parent_id==parent.id) {
            child.suppressed=parent.suppressed;next.reference_errors[child.id]=error.what();
        }
        next.validate_mech_splines();
    }
    PartCalculationPolicy policy;policy.reject_errors=true;
    auto calculated=calculate_part_with_resolved_references(engine,next,&state->session.calculated_boundaries(),policy);
    commit_part_document(live,id,std::move(next),std::move(calculated));return true;
}
} // namespace zima::workspace
