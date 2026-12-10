#include <zima/workspace/sheet_transform_operations.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/document/bend.hpp>
#include <zima/document/sheet_from_body.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <map>

namespace zima::workspace {
namespace {
using Map=std::map<std::string,std::string>;
// Conversion changes topology naming once, at the authoring transaction.
// No migration branch or proximity-based reference fallback is retained.
void rewrite_references(nlohmann::json& value,const Map& keys,std::string_view field={}) {
    if(field=="user_parameters"||field=="physical_parameters"||field=="dimension_expressions")return;
    if(value.is_object()) {
        if(value.contains("format")&&value["format"]=="zima.symbol")return;
        for(auto it=value.begin();it!=value.end();++it)rewrite_references(it.value(),keys,it.key());
    } else if(value.is_array()) {
        if(field=="branch_sources") {
            for(auto& source:value)if(source.is_array()&&source.size()==3)rewrite_references(source[2],keys,"semantic_key");
        } else for(auto& item:value)rewrite_references(item,keys,field);
    } else if(value.is_string()) {
        const auto& text=value.get_ref<const std::string&>();
        if(field=="semantic_key"||field=="source_semantic_key"||field=="key") {
            if(const auto found=keys.find(text);found!=keys.end())value=found->second;
        } else if(!text.empty()&&(field.ends_with("sketch_serialized")||field=="sketches"||field=="auxiliary_sketches")) {
            auto sketch=nlohmann::json::parse(text);rewrite_references(sketch,keys);value=sketch.dump();
        }
    }
}
Map role_map(const document::HistoryContainer& bend,const sketcher::Sketch& sketch,bool to_revolution) {
    const auto& line=*std::ranges::find_if(sketch.segments,[](const auto& segment){return !segment.construction;});
    const auto path=sketcher::Sketch::from_serialized(bend.bend.auxiliary_sketches[0]);
    const auto& arc=path.arcs.front();
    const auto child=[&](const std::string& role,const std::string& parent) {
        return "bend:"+bend.feature_id+":"+role+":from:"+std::to_string(parent.size())+":"+parent;
    };
    const auto profile=child("section",line.id);
    const auto region="thin:region:from:"+sketch.id;
    Map result;
    const auto add=[&](std::string a,std::string b) {
        if(to_revolution)result.emplace(std::move(a),std::move(b));else result.emplace(std::move(b),std::move(a));
    };
    for(bool end:{false,true}) {
        const std::string side=end?"end":"start",point=end?arc.end_point_id:arc.start_point_id;
        add("sweep:cap:"+side+":from:"+arc.id,side+":from:"+std::to_string(region.size())+":"+region);
        for(const auto& [source,destination]:std::vector<std::pair<std::string,std::string>>{
                {child("outer",line.id),"thin:first:from:"+line.id},
                {child("inner",line.id),"thin:second:from:"+line.id},
                {child("first",line.first_point_id),"thin:closure:from:"+line.first_point_id},
                {child("last",line.second_point_id),"thin:closure:from:"+line.second_point_id}}) {
            add("sweep:rim:"+side+":at:"+point+":profile:"+profile+":from:"+source,side+":"+destination);
            add("sweep:"+arc.id+":profile:"+profile+":from:"+source,"generated:"+destination);
        }
        for(const auto& source:{line.first_point_id,line.second_point_id})for(bool inner:{false,true}) {
            const auto b=child(inner?"inner":"outer",source);
            const auto r="thin:"+std::string(inner?"second":"first")+":from:"+source;
            add("sweep:vertex:"+side+":at:"+point+":profile:"+profile+":from:"+b,side+":"+r);
            add("sweep:"+arc.id+":profile:"+profile+":from:"+b,"generated:"+r);
        }
    }
    return result;
}
}
bool transform_sheet_feature(Workspace& live,const kernel::OcctKernel& kernel,
        const std::string& document_id,const std::string& id) {
    auto* state=live.open_part(document_id);
    if(!state)throw std::invalid_argument("Select a Bend or Sheet Revolution in the active Body.");
    const auto& before=state->session.document();const auto* original=before.find_container(id);
    const bool to_revolution=original&&original->feature_kind==document::FeatureKind::Bend;
    if(!original||(!to_revolution&&(original->feature_kind!=document::FeatureKind::Revolution||!original->revolution.sheet_metal)))
        throw std::invalid_argument("Select a Bend or Sheet Revolution in the active Body.");
    const auto* body=before.body_owner_for_object(id);
    if(!body||body->derived_copy||body->scope.id!=before.body_history.active_body_id())
        throw std::invalid_argument("Select a Bend or Sheet Revolution in the active Body.");
    if(!original->sheet_profile_binding.parent_id.empty()||before.sheet_from_body_child_bound(id))
        throw std::invalid_argument("Detach or explode this sheet element before transforming it.");
    auto next=before;auto* feature=next.find_container(id);
    const auto sketch_id=to_revolution?feature->bend.sketch_id:feature->revolution.sketch_id;
    auto sketch=std::ranges::find(next.sketches,sketch_id,&sketcher::Sketch::id);
    if(sketch==next.sketches.end()||sketch->owner_container_id!=id)
        throw std::invalid_argument("Select a Bend or Sheet Revolution in the active Body.");
    const auto defaults=document::sheet_metal_defaults(before);
    Map keys;
    if(to_revolution) {
        document::prepare_bend_sketches(*feature,*sketch,defaults);
        keys=role_map(*feature,*sketch,true);
        const auto p=document::resolved_bend_parameters(*feature,defaults);
        const auto line=*std::ranges::find_if(sketch->segments,[](const auto& s){return !s.construction;});
        const auto a=*sketch->find_point(line.first_point_id),b=*sketch->find_point(line.second_point_id);
        const double length=std::hypot(b.x-a.x,b.y-a.y),offset=p.radius+p.thickness;
        const double dx=-(b.y-a.y)/length*offset,dy=(b.x-a.x)/length*offset;
        std::string axis;
        for(const auto& candidate:sketch->segments)if(candidate.construction) {
            const auto* first=sketch->find_point(candidate.first_point_id);
            const auto* last=sketch->find_point(candidate.second_point_id);
            if(first&&last&&std::hypot(first->x-b.x-dx,first->y-b.y-dy)<1e-10&&
                    std::hypot(last->x-a.x-dx,last->y-a.y-dy)<1e-10) {axis=candidate.id;break;}
        }
        if(axis.empty())axis=sketch->add_segment(b.x+dx,b.y+dy,a.x+dx,a.y+dy,1e-7,true);
        sketch->set_segment_centerline(axis,true);
        auto& r=feature->revolution;r={};r.sketch_id=sketch_id;r.axis_segment_id=axis;
        r.sheet_metal=true;r.sheet_attachment=feature->bend.sheet_attachment;
        r.result_type=document::ProfileResultType::Thin;r.profile_source=document::ProfileSource::Internal;
        r.angle_degrees=p.angle_degrees;r.angle_reverse=p.angle_degrees;
        r.thin_thickness=p.thickness;r.thickness_override=feature->bend.thickness_override;
        feature->feature_kind=document::FeatureKind::Revolution;
    } else {
        const auto r=feature->revolution;
        auto& b=feature->bend;b={};b.sketch_id=sketch_id;b.sheet_attachment=r.sheet_attachment;
        b.thickness_override=r.thickness_override;b.thickness=r.thin_thickness;
        b.radius_follows_thickness=true;b.radius=r.thickness_override?r.thin_thickness:defaults.thickness_mm.value_or(1.);
        b.angle_degrees=r.angle_degrees+(r.extent_mode==document::ProfileExtentMode::OneSide?0:
            r.extent_mode==document::ProfileExtentMode::Symmetric?r.angle_degrees:r.angle_reverse);
        b.k_factor=defaults.k_factor;
        feature->feature_kind=document::FeatureKind::Bend;
        document::prepare_bend_sketches(*feature,*sketch,defaults);
        keys=role_map(*feature,*sketch,false);
    }
    auto serialized=next.serialized();rewrite_references(serialized,keys);
    next=document::PartDocument::from_serialized(serialized);
    auto policy=feature_definition_calculation_policy(before,state->session.calculated_boundaries(),id);
    policy.reject_errors=true;
    auto calculated=calculate_part_with_resolved_references(kernel,next,&state->session.calculated_boundaries(),policy);
    for(const auto& feature:next.history)if(!feature.placement.reference_valid)
        throw std::runtime_error("Sheet transformation could not preserve the dependent references.");
    commit_part_document(live,document_id,std::move(next),std::move(calculated));return true;
}
}
