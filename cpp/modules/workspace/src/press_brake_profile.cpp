#include <zima/workspace/press_brake_profile.hpp>
#include <zima/document/part_document.hpp>
#include <zima/document/bend.hpp>
#include <zima/document/flat.hpp>
#include <zima/document/metadata.hpp>
#include <zima/document/sheet_profile.hpp>
#include <algorithm>
#include <numbers>
#include <map>
#include <cmath>

namespace zima::workspace {
std::optional<cam::brake::Strip> brake_profile(const document::PartDocument& part,const std::string& body_id){
    using namespace document;
    const auto* body=part.body_history.find(body_id);
    // An active Body's cursor is not the end of the document when tool Bodies follow it.
    if(!body||body->suppressed||body->derived_copy||body->scale||body->link||
       body->kind()!=BodyKind::Material||body->cursor!=body->entries.size())
        return {};
    const HistoryContainer* parent=nullptr;
    std::map<std::string,const HistoryContainer*> children;
    for(const auto& row:part.history){
        const auto* owner=part.body_owner_for_object(row.id);
        if(!owner||owner->scope.id!=body_id)continue;
        if(row.suppressed)return {};
        if(row.feature_kind==FeatureKind::SheetProfile){
            if(parent||row.sheet_profile.sheet_attachment)return {};
            parent=&row;
        }else if(row.feature_kind==FeatureKind::Bend||row.feature_kind==FeatureKind::Flat){
            const auto& binding=row.sheet_profile_binding;
            if(binding.parent_id.empty()||binding.width||
               !children.emplace(binding.curve_id,&row).second)return {};
        }else return {};
    }
    if(!parent)return {};
    const auto& p=parent->sheet_profile;
    const auto sk=std::ranges::find(part.sketches,p.sketch_id,&sketcher::Sketch::id);
    if(sk==part.sketches.end())return {};
    const auto route=sheet_profile_route(*sk,p.start_point_id);
    if(children.size()!=route.spans.size())return {};
    const auto defaults=sheet_metal_defaults(part);
    cam::brake::Strip strip;
    strip.body_id=body_id;
    double lo=0.,hi=0.;
    for(int i:{0,1}){
        const auto side=p.width.effective_side(i);
        if(side.operation==FeatureSideOperation::None)continue;
        if(side.operation!=FeatureSideOperation::Extrusion||side.extrusion_extent!=EndCondition::Length)return {};
        const double end=side.length*p.width.side_direction_sign(i);
        lo=std::min(lo,end);hi=std::max(hi,end);
    }
    strip.width_mm=hi-lo;
    for(const auto& span:route.spans){
        const auto found=children.find(span.curve_id);
        if(found==children.end()||found->second->sheet_profile_binding.parent_id!=parent->id)return {};
        const auto& child=*found->second;
        if(child.sheet_profile_binding.reversed!=span.reversed||child.combine_mode!=CombineMode::Add)return {};
        double thickness;
        if(span.kind==SheetProfileSpanKind::Flat){
            if(child.feature_kind!=FeatureKind::Flat)return {};
            // The profile route alone does not include width corrections
            // authored on a child Flat. Only an untrimmed rectangle may be
            // represented by the constant-width kinematics.
            const auto flat=std::ranges::find(part.sketches,child.flat.sketch_id,&sketcher::Sketch::id);
            if(flat==part.sketches.end()||flat->owner_container_id!=child.id||
               !flat->corner_radii.empty()||!flat->curve_trims.empty())return {};
            std::vector<double> start,end;
            for(const auto& point:flat->points)if(!point.construction){
                if(std::abs(point.y)<1.e-7)start.push_back(point.x);
                else if(std::abs(point.y-span.length)<1.e-7)end.push_back(point.x);
                else return {};
            }
            if(start.size()!=2||end.size()!=2)return {};
            std::ranges::sort(start);std::ranges::sort(end);
            if(std::abs(start[1]-start[0]-strip.width_mm)>1.e-7||
               std::abs(start[0]-end[0])>1.e-7||std::abs(start[1]-end[1])>1.e-7)return {};
            thickness=flat_thickness(child,defaults);
            strip.bands.push_back({child.id,span.length});
        }else{
            if(child.feature_kind!=FeatureKind::Bend)return {};
            const auto bend=resolved_bend_parameters(child,defaults);
            thickness=bend.thickness;
            const double angle=span.turn_degrees*std::numbers::pi/180.;
            const double radius=span.radius-((angle>0?1:-1)==p.material_side?thickness:0.);
            if(std::abs(bend.angle_degrees-std::abs(span.turn_degrees))>1.e-7||
                std::abs(bend.radius-radius)>1.e-7||bend.corner[0]!=0.||bend.corner[1]!=0.)return {};
            const double neutral=bending_development_radius(bend.tooling,thickness,bend.radius,bend.k_factor,bend.angle_degrees);
            strip.bands.push_back({child.id,neutral*std::abs(angle),angle,bend.radius});
        }
        if(strip.bands.size()==1)strip.gauge_mm=thickness;
        if(std::abs(thickness-strip.gauge_mm)>1.e-8)return {};
    }
    strip.validate();
    return strip;
}
}
