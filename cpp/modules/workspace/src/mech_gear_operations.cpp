#include <zima/workspace/mech_gear_operations.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/workspace/operation_input.hpp>
#include <zima/workspace/history_deletion.hpp>
#include <zima/workspace/history_policy.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/sheet_profile_operations.hpp>
#include <zima/document/placement_orientation.hpp>
#include <zima/document/boundary_surface.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <zima/kernel/pattern_geometry.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace zima::workspace {
namespace {
void check(bool value,const char* message){if(!value)throw std::invalid_argument(message);}
kernel::ViewerReferenceGeometry with_datums(const document::PartDocument& doc,const std::string& id,
        kernel::ViewerReferenceGeometry refs,bool local=true){
    auto datums=doc.origin_viewer_mesh().original_references;
    document::history_reference_detail::append(datums,doc.history_origin_reference_geometry_before(id));
    document::history_reference_detail::append(datums,doc.construction_viewer_mesh().original_references);
    if(local)datums=doc.construction_reference_geometry_for(id,std::move(datums));
    document::history_reference_detail::append(refs,datums);
    return local?refs:doc.construction_reference_geometry_for(id,std::move(refs));
}
void validate_sources(const document::PartDocument& doc,const document::HistoryContainer& parent){
    HistoryDependencyCollector construction_owners;
    for(const auto& object:doc.constructions)construction_owners.register_construction(object,object.id);
    auto origins=doc.origin_viewer_mesh().original_references;
    document::history_reference_detail::append(origins,doc.body_origin_reference_geometry());
    document::history_reference_detail::append(origins,doc.history_origin_reference_geometry_before(parent.id));
    for(const auto& ref:parent.placement.references){
        if(ref.owner_id.empty())continue;
        const auto same=[&](const auto& r){return r.owner_id==ref.owner_id&&r.semantic_key==ref.semantic_key&&r.instance_path==ref.instance_path;};
        const bool datum=std::ranges::any_of(origins.triangle_references,same)||
            std::ranges::any_of(origins.axes,[&](const auto& a){return same(a.reference);})||
            std::ranges::any_of(origins.points,[&](const auto& a){return same(a.reference);});
        const auto alias=construction_owners.owners.find(ref.owner_id);
        const auto& owner=alias==construction_owners.owners.end()?ref.owner_id:alias->second;
        check(ref.instance_path.empty()&&(datum||document::boundary_surface_owner_allowed(doc,parent.id,owner)),
            "Gear references must precede the gear in the active Body");
    }
}
}
document::HistoryContainer create_mech_gear(){
    auto parent=document::PartDocument::create_feature_container("pending-gear-blank");
    parent.feature_kind=document::FeatureKind::MechGear;parent.name="Cylindrical gear";
    parent.feature.rotation_axis_visible=false;parent.feature.sides[0].length=10;
    return parent;
}
MechGearDraft resolve_mech_gear_draft(document::HistoryContainer parent,const kernel::ViewerReferenceGeometry& refs,
        document::HistoryContainer blank,document::HistoryContainer cut,document::HistoryContainer pattern){
    check(parent.feature_kind==document::FeatureKind::MechGear,"Invalid involute gear definition");
    check(std::ranges::any_of(parent.feature.sides,[](const auto& side){
        return side.operation==document::FeatureSideOperation::Extrusion&&side.length>0;
    }),"Gear width must be positive on at least one side");
    document::orient_mech_gear_axis_reference(parent);
    auto placement=parent.placement;
    check(document::resolve_placement(placement,refs),"Gear placement references are unavailable");
    parent.placement=placement;
    const auto frame=kernel::annotation_frame({},{placement.rotation_x,placement.rotation_y,placement.rotation_z});
    const kernel::Vec3 origin{placement.x,placement.y,placement.z};
    const auto identify=[&](document::HistoryContainer& child,const char* role){
        if(child.id.empty()){
            child=document::PartDocument::create_feature_container("pending-gear-section");
            child.id=parent.id+":"+role;child.feature_id=child.id+":feature";child.feature_parent_id=child.id;
            child.container_origin=document::create_container_origin(child.id);
        }
        child.mech_gear_binding={parent.id,role};child.suppressed=parent.suppressed;
        child.placement={};child.placement.x=origin.x;child.placement.y=origin.y;child.placement.z=origin.z;
        auto& p=child.placement;
        p.rotation_x=p.absolute_rotation_x=p.rotation_offset_x=placement.rotation_x;
        p.rotation_y=p.absolute_rotation_y=p.rotation_offset_y=placement.rotation_y;
        p.rotation_z=p.absolute_rotation_z=p.rotation_offset_z=placement.rotation_z;
        // Generated members have absolute frames. Use the same canonical frame
        // composition as ordinary regeneration before publishing their drafts;
        // copying the parent's Euler result verbatim can otherwise oscillate by
        // one floating-point bit in the Pattern's independently resolved frame.
        check(document::resolve_placement(p,{}),"Gear placement references are unavailable");
    };
    identify(blank,"blank");identify(cut,"cut");identify(pattern,"pattern");
    auto sections=document::gear_sections(blank.id,cut.id,parent.mech_gear);
    for(auto* section:{&sections.blank,&sections.tool}){
        section->resolved_origin=origin;section->resolved_x_axis=frame.axes[0];
        section->resolved_y_axis=frame.axes[1];section->resolved_normal=frame.axes[2];
    }
    parent.feature.sketch_id=sections.blank.id;
    blank.feature_kind=cut.feature_kind=document::FeatureKind::Feature;
    blank.feature=cut.feature=parent.feature;
    blank.feature.sketch_id=sections.blank.id;cut.feature.sketch_id=sections.tool.id;
    blank.combine_mode=document::CombineMode::Add;cut.combine_mode=document::CombineMode::Subtract;
    pattern.feature_kind=document::FeatureKind::DerivedCopy;pattern.combine_mode=document::CombineMode::Subtract;
    pattern.derived_copy={};pattern.derived_copy.source_ids={cut.id};
    pattern.derived_copy.reference.owner_id=pattern.id+":origin";pattern.derived_copy.reference.semantic_key="origin:axis:z";
    kernel::PatternRequest request;request.circular=true;request.count=parent.mech_gear.teeth;
    for(auto& direction:request.linear)direction.local_axis=-1;
    request.full_circle=true;request.origin=origin;request.axis=frame.axes[2];
    pattern.derived_copy.pattern=kernel::validated_pattern(request);
    // Resolve the generated Pattern's own-Origin axis through its normal path.
    // In particular, keep the same normalized direction used on regeneration.
    document::PartDocument::resolve_copy_reference(pattern.derived_copy,pattern.id,pattern.placement,{});
    return {std::move(parent),std::move(blank),std::move(cut),std::move(pattern),std::move(sections)};
}
std::vector<kernel::ViewerEdge> mech_gear_preview_edges(const MechGearDraft& draft){
    // Display the authored tooth boundary, without the blank circle or the
    // cutter's radial overshoot. Keep the native root/flank B-splines unchanged.
    auto section=draft.sections.tool;
    // The Sketch renderer emits points in its resolved frame. Render this
    // transient sector in local XY before applying the gear frame exactly once.
    section.resolved_origin={};section.resolved_x_axis={1,0,0};
    section.resolved_y_axis={0,1,0};section.resolved_normal={0,0,1};
    section.segments.clear();
    std::erase_if(section.arcs,[&](const auto& arc){return arc.id==section.id+":mouth";});
    const auto* right=section.find_point(section.id+":right-tip");
    const auto* left=section.find_point(section.id+":left-tip");
    if(!right||!left)return {};
    const double pitch=2*std::numbers::pi/draft.parent.mech_gear.teeth;
    const double radius=std::hypot(right->x,right->y);
    const double start=std::atan2(left->y,left->x);
    double end=std::atan2(right->y,right->x)+pitch;
    while(end<=start)end+=2*std::numbers::pi;
    const auto next=section.id+":next-tip";
    section.points.push_back({next,radius*std::cos(end),radius*std::sin(end),true,false});
    section.arcs.push_back({section.id+":tooth-tip",section.id+":center",section.id+":left-tip",next,radius,start,end});
    // Reuse the native Sketch curve renderer used by ordinary feature previews.
    // This open boundary sector is display geometry, not an extrusion operand.
    // Extrude its rim wires directly to the two authored ends; no private closing
    // chord or intermediate XY rim belongs to the resulting gear presentation.
    const auto curves=section.viewer_mesh(false).edges;
    const auto& placement=draft.parent.placement;
    const auto frame=kernel::annotation_frame({placement.x,placement.y,placement.z},
        {placement.rotation_x,placement.rotation_y,placement.rotation_z});
    const double positive=draft.parent.feature.sides[0].operation==document::FeatureSideOperation::None?0:draft.parent.feature.sides[0].length;
    const double negative=draft.parent.feature.sides[1].operation==document::FeatureSideOperation::None?0:draft.parent.feature.sides[1].length;
    const double beta=draft.parent.mech_gear.helix_degrees*std::numbers::pi/180.;
    const double rate=std::tan(beta)/(.5*draft.parent.mech_gear.module*draft.parent.mech_gear.teeth/std::cos(beta));
    const double sample_count=std::max(1.,std::ceil(std::abs(rate)*(positive+negative)/.025));
    // Guard before narrowing or allocating. Keep the requested preview spacing;
    // an excessive draft must report its capacity limit instead of hanging or
    // silently replacing a many-turn helix with an inaccurate straight stroke.
    double ring_points=0;
    for(const auto& edge:curves)ring_points+=2*edge.points.size();
    const double preview_points=draft.parent.mech_gear.teeth*
        (ring_points+2*curves.size()*(sample_count+1));
    if(!std::isfinite(preview_points)||preview_points>2000000)
        throw std::invalid_argument("Gear preview exceeds the display point budget; reduce the width or helix angle.");
    const auto samples=static_cast<unsigned>(sample_count);
    const auto placed=[&](kernel::Vec3 p,double width){
        const double angle=width*rate,c=std::cos(angle),s=std::sin(angle);
        p={c*p.x-s*p.y,s*p.x+c*p.y,p.z};
        return kernel::dimension_add(frame.origin,kernel::dimension_add(
            kernel::dimension_scale(frame.axes[0],p.x),kernel::dimension_add(
            kernel::dimension_scale(frame.axes[1],p.y),kernel::dimension_scale(frame.axes[2],width))));
    };
    std::vector<kernel::ViewerEdge> wire;
    std::set<std::array<double,2>> junctions;
    for(const auto& source:curves){
        if(source.construction||source.points.size()<2||
            !(source.reference.semantic_key.starts_with("arc:")||source.reference.semantic_key.starts_with("bspline:")))continue;
        for(const auto& [width,role]:std::array<std::pair<double,const char*>,2>{{{positive,"positive:"},{-negative,"negative:"}}}){
            auto edge=source;edge.reference.semantic_key=role+source.reference.semantic_key;
            for(auto& p:edge.points)p=placed(p,width);
            if(edge.exact_spline)for(auto& p:edge.exact_spline->poles)p=placed(p,width);
            wire.push_back(std::move(edge));
        }
        for(const auto p:{source.points.front(),source.points.back()})if(junctions.insert({p.x,p.y}).second) {
            kernel::ViewerEdge side;side.reference={draft.parent.id,"side:"+source.reference.semantic_key,{}};
            for(unsigned i=0;i<=samples;++i)side.points.push_back(placed(p,-negative+(positive+negative)*i/samples));
            wire.push_back(std::move(side));
        }
    }
    std::vector<kernel::ViewerEdge> result;
    const auto pattern=kernel::validated_pattern(*draft.pattern.derived_copy.pattern);
    for(unsigned tooth=0;tooth<pattern.count;++tooth)for(auto edge:wire){
        if(tooth){
            for(auto& point:edge.points)point=kernel::pattern_point(point,pattern,tooth);
            if(edge.exact_spline)for(auto& pole:edge.exact_spline->poles)pole=kernel::pattern_point(pole,pattern,tooth);
        }
        edge.reference.semantic_key="tooth:"+std::to_string(tooth)+":"+edge.reference.semantic_key;
        result.push_back(std::move(edge));
    }
    for(auto& edge:result){edge.reference.owner_id=draft.parent.id;edge.display_owner_id=draft.parent.id;}
    return result;
}
document::PartDocument prepare_mech_gear(const document::PartDocument& before,
        document::HistoryContainer parent,const kernel::ViewerReferenceGeometry& refs){
    const auto* existing=before.find_container(parent.id);
    const auto* owner=existing?before.body_owner_for_object(parent.id):before.body_history.find(before.body_history.active_body_id());
    check(owner&&!owner->derived_copy&&!owner->suppressed&&owner->scope.id==before.body_history.active_body_id(),"Gear requires an editable Part Body");
    validate_sources(before,parent);
    document::HistoryContainer blank,cut,pattern;std::set<std::string> ids{parent.id};
    for(const auto& child:before.history)if(child.mech_gear_binding.parent_id==parent.id){
        ids.insert(child.id);
        if(child.mech_gear_binding.role=="blank")blank=child;
        if(child.mech_gear_binding.role=="cut")cut=child;
        if(child.mech_gear_binding.role=="pattern")pattern=child;
    }
    auto draft=resolve_mech_gear_draft(std::move(parent),refs,std::move(blank),std::move(cut),std::move(pattern));
    auto next=before;auto graph=next.body_history;auto body=*owner;auto insertion=body.cursor;
    if(existing){auto row=std::ranges::find(body.entries,draft.parent.id,&document::PartHistoryEntry::id);
        check(row!=body.entries.end(),"Invalid MECH child binding");insertion=static_cast<std::size_t>(row-body.entries.begin());}
    std::size_t removed=0;for(std::size_t i=0;i<body.cursor;++i)if(ids.contains(body.entries[i].id))++removed;
    std::erase_if(body.entries,[&](const auto& entry){return ids.contains(entry.id);});body.cursor-=removed;
    const std::array children{draft.parent,draft.blank,draft.cut,draft.pattern};
    std::vector<document::PartHistoryEntry> entries;
    for(const auto& child:children)entries.push_back({document::PartHistoryKind::Feature,child.id});
    body.entries.insert(body.entries.begin()+static_cast<std::ptrdiff_t>(insertion),entries.begin(),entries.end());
    if(insertion<=body.cursor)body.cursor+=entries.size();graph.update_body(std::move(body));
    for(const auto& child:children){
        if(auto* old=next.find_container(child.id))*old=child;else next.history.push_back(child);
        next.reference_errors.erase(child.id);
    }
    for(auto* section:{&draft.sections.blank,&draft.sections.tool}){
        auto old=std::ranges::find(next.sketches,section->id,&sketcher::Sketch::id);
        if(old==next.sketches.end())next.sketches.push_back(std::move(*section));else *old=std::move(*section);
    }
    next.set_body_history(std::move(graph));
    resolve_sheet_feature_drafts(next,{draft.blank.id,draft.cut.id},refs);
    next.validate_mech_gears();return next;
}
bool refresh_mech_gears(document::PartDocument& doc,const kernel::ViewerReferenceGeometry& refs,
        const document::HistoryReferenceViews& views){
    std::vector<std::string> ids;for(const auto& item:doc.history)
        if(item.feature_kind==document::FeatureKind::MechGear&&!item.suppressed)ids.push_back(item.id);
    bool changed=false;const document::HistoryReferenceResolver resolver(refs,views);
    for(const auto& id:ids){
        const auto* body=doc.body_owner_for_object(id);if(!body||body->suppressed)continue;
        const auto row=std::ranges::find(body->entries,id,&document::PartHistoryEntry::id);
        if(row==body->entries.end()||static_cast<std::size_t>(row-body->entries.begin())>=body->cursor)continue;
        try{
            if(doc.removed_reference_states.contains(id))throw std::invalid_argument(removed_reference_message);
            auto input=doc;auto graph=input.body_history;const auto active=graph.active_body_id();
            graph.activate(body->scope.id);input.set_body_history(std::move(graph));
            auto local=refs;resolver.enter(id,local);local=with_datums(doc,id,std::move(local),false);
            auto next=prepare_mech_gear(input,*input.find_container(id),local);
            graph=next.body_history;graph.activate(active);next.set_body_history(std::move(graph));
            const bool sections=next.sketches.size()!=doc.sketches.size()||std::ranges::any_of(next.sketches,[&](const auto& section){
                const auto old=std::ranges::find(doc.sketches,section.id,&sketcher::Sketch::id);return old==doc.sketches.end()||old->serialized()!=section.serialized();});
            if(next.history!=doc.history||sections||next.reference_errors!=doc.reference_errors||next.body_history.bodies()!=doc.body_history.bodies()){
                doc=std::move(next);changed=true;
            }
        }catch(const std::exception& error){
            for(const auto& item:doc.history)if(item.id==id||item.mech_gear_binding.parent_id==id){
                auto& message=doc.reference_errors[item.id];if(message!=error.what()){message=error.what();changed=true;}
            }
        }
    }
    return changed;
}
bool commit_mech_gear(Workspace& live,const kernel::OcctKernel& engine,const std::string& id,document::HistoryContainer parent,
        const std::array<std::string,3>& child_names){
    auto* state=live.open_part(id);check(state,"Gear requires an editable Part Body");
    const auto& before=state->session.document();const auto* existing=before.find_container(parent.id);
    if(existing&&*existing==parent)return false;
    const auto rollback=existing?state->session.rollback_boundary(parent.id):std::nullopt;
    const auto* input=existing?(rollback&&rollback->input_body?&*rollback->input_body:nullptr):calculated_operation_input(state->session,{});
    auto pending=before;
    if(existing)*pending.find_container(parent.id)=parent;
    else {pending.history.push_back(parent);pending.insert_history_entry(document::PartHistoryKind::Feature,parent.id);}
    document::PartDocument next;
    try {next=prepare_mech_gear(pending,parent,with_datums(pending,parent.id,input?input->mesh.original_references:kernel::ViewerReferenceGeometry{}));}
    catch(const std::invalid_argument& error){
        const auto* attempt=ModelingConfirmationAttempt::current();if(!attempt||!attempt->applies(before))throw;
        const auto* body=pending.body_owner_for_object(parent.id);
        if(!body||body->derived_copy||body->suppressed||body->scope.id!=pending.body_history.active_body_id())throw;
        next=std::move(pending);
        for(auto& item:next.history)if(item.id==parent.id||item.mech_gear_binding.parent_id==parent.id){
            item.suppressed=parent.suppressed;next.reference_errors[item.id]=error.what();
        }
        next.validate_mech_gears();
    }
    unsigned index=0;
    for(const auto* role:{"blank","cut","pattern"}) {
        const auto child_id=parent.id+":"+role;
        if(!before.find_container(child_id))if(auto* child=next.find_container(child_id))child->name=child_names[index];
        ++index;
    }
    PartCalculationPolicy policy;policy.reject_errors=true;
    auto calculated=calculate_part_with_resolved_references(engine,next,&state->session.calculated_boundaries(),policy);
    commit_part_document(live,id,std::move(next),std::move(calculated));return true;
}
}
