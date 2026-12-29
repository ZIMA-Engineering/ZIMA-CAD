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
namespace {
using namespace document;
using V=kernel::Vec3;
V add(V a,V b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
V mul(V a,double k){return {a.x*k,a.y*k,a.z*k};}
V sub(V a,V b){return add(a,mul(b,-1.));}
double dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
double length(V a){return std::hypot(a.x,a.y,a.z);}
bool same(V a,V b){return length(sub(a,b))<1.e-7;}

// Read authored profiles in their resolved frames. Never infer a missing
// flange or a contact from display edges or naming conventions.
std::optional<cam::brake::Strip> box_profile(const PartDocument& part,const std::string& id,
                                           const std::vector<const HistoryContainer*>& rows){
    if(rows.size()!=9)return {};
    const HistoryContainer* base=nullptr;
    std::vector<const HistoryContainer*> bends;
    std::map<std::string,const HistoryContainer*> walls;
    for(const auto* row:rows){
        if(!row->placement.reference_valid||row->combine_mode!=CombineMode::Add)return {};
        if(row->feature_kind==FeatureKind::Flat&&!row->flat.sheet_attachment){
            if(base)return {};
            base=row;
        }else if(row->placement.references.empty())return {};
        else if(row->feature_kind==FeatureKind::Bend&&row->bend.sheet_attachment)bends.push_back(row);
        else if(row->feature_kind!=FeatureKind::Flat||
                !walls.emplace(row->placement.references.front().owner_id,row).second)return {};
    }
    if(!base||bends.size()!=4||walls.size()!=4)return {};
    const auto defaults=sheet_metal_defaults(part);
    const auto sketch=[&](const std::string& key)->const sketcher::Sketch&{
        const auto it=std::ranges::find(part.sketches,key,&sketcher::Sketch::id);
        if(it==part.sketches.end())throw std::invalid_argument("Missing box profile.");
        return *it;
    };
    const auto rectangle=[&](const HistoryContainer& f,V& direction){
        using Request=kernel::ExtrusionRequest;
        auto r=flat_request(f,sketch(f.flat.sketch_id),defaults);
        auto* polygon=std::get_if<Request::PolygonProfile>(&r.outer_profile);
        if(!polygon||polygon->vertices.size()!=4||!r.inner_profiles.empty()||
           !r.additional_profile_regions.empty()||r.wall||r.start_offset!=0.)
            throw std::invalid_argument("Expected a single rectangle.");
        direction=r.direction;
        return polygon->vertices;
    };
    V normal;
    const auto corners=rectangle(*base,normal);
    const auto t=length(normal),side=length(sub(corners[1],corners[0]));
    if(t<1.e-6||side<1.e-6)return {};
    normal=mul(normal,1./t);
    const auto centre=mul(add(corners[0],corners[2]),.5);
    std::array<V,4> outward;
    for(int k=0;k<4;++k){
        const auto a=corners[k],b=corners[(k+1)%4];
        outward[k]=mul(sub(mul(add(a,b),.5),centre),2./side);
        if(std::abs(length(sub(a,b))-side)>1.e-7||std::abs(length(outward[k])-1.)>1.e-9||
           std::abs(dot(outward[k],normal))>1.e-9)return {};
    }
    // Establish a right-handed perimeter order even on a reversed base.
    const auto u=outward[0],v=outward[1];
    if(dot(normal,{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x})<0.)
        std::swap(outward[1],outward[3]);
    cam::brake::Strip result{id,t,0.,{},true};
    result.bands.resize(9);result.bands[0]={base->id,side};
    int first=-1;
    for(const auto* f:bends){
        if(f->placement.references.front().owner_id!=base->id||!walls.contains(f->id)||
           f->bend.corner[0]!=0.||f->bend.corner[1]!=0.||f->bend.auxiliary_sketches.size()<2)return {};
        const auto& sk=sketch(f->bend.sketch_id);
        const auto d=bend_material_definition(*f,sk,defaults);
        const auto ext=bend_profile_extensions(*f);
        if(std::abs(d.thickness-t)>1.e-8||!same(d.radial,mul(normal,-1.))||
           std::abs(d.angle-std::numbers::pi*.5)>1.e-12||std::abs(ext[0])>1.e-8||std::abs(ext[1])>1.e-8)return {};
        int k=0;
        while(k<4&&!same(outward[k],d.tangent))++k;
        if(k==4)return {};
        if(first<0)first=k;
        const int n=1+2*((k-first+4)%4);
        if(!result.bands[n].id.empty())return {};
        const auto seg=std::ranges::find_if(sk.segments,[](const auto& s){return !s.construction;});
        if(seg==sk.segments.end())return {};
        const auto* first=sk.find_point(seg->first_point_id);
        const auto* last=sk.find_point(seg->second_point_id);
        if(!first||!last)return {};
        const auto a=sk.world_point(first->x,first->y),b=sk.world_point(last->x,last->y);
        const auto width=length(sub(b,a));
        if(!same(mul(add(a,b),.5),add(centre,mul(outward[k],.5*side)))||
           std::abs(dot(sub(b,a),normal))>1.e-7||std::abs(dot(sub(b,a),outward[k]))>1.e-7)return {};
        if(!result.width_mm)result.width_mm=width;
        if(std::abs(width-result.width_mm)>1.e-7||width>=side-1.e-6)return {};

        const auto& wall=*walls.at(f->id);
        V dir;
        const auto ends=rectangle(wall,dir);
        if(!same(dir,mul(outward[k],-t)))return {};
        const auto shift=mul(add(outward[k],normal),d.radius);
        const auto left=add(a,shift),right=add(b,shift);
        double height=0.;
        for(auto p:ends)height=std::max(height,dot(sub(p,left),normal));
        if(height<1.e-6)return {};
        const auto rise=mul(normal,height);
        for(auto expected:{left,right,add(left,rise),add(right,rise)})
            if(std::ranges::count_if(ends,[&](V p){return same(expected,p);})!=1)return {};
        result.bands[n]={f->id,d.neutral_radius*d.angle,d.angle,d.radius-t};
        result.bands[n+1]={wall.id,height};
    }
    result.validate();
    return result;
}
}

std::optional<cam::brake::Strip> brake_profile(const document::PartDocument& part,const std::string& body_id){
    using namespace document;
    const auto* body=part.body_history.find(body_id);
    // An active Body's cursor is not the end of the document when tool Bodies follow it.
    if(!body||body->suppressed||body->derived_copy||body->scale||body->link||
       body->kind()!=BodyKind::Material||body->cursor!=body->entries.size())
        return {};
    const HistoryContainer* parent=nullptr;
    std::map<std::string,const HistoryContainer*> children;
    std::vector<const HistoryContainer*> branches;
    for(const auto& row:part.history){
        const auto* owner=part.body_owner_for_object(row.id);
        if(!owner||owner->scope.id!=body_id)continue;
        if(row.suppressed)return {};
        if(row.feature_kind==FeatureKind::SheetProfile){
            if(parent||row.sheet_profile.sheet_attachment)return {};
            parent=&row;
        }else if(row.feature_kind==FeatureKind::Bend||row.feature_kind==FeatureKind::Flat){
            const auto& binding=row.sheet_profile_binding;
            if(binding.parent_id.empty()){branches.push_back(&row);continue;}
            if(binding.width||
               !children.emplace(binding.curve_id,&row).second)return {};
        }else return {};
    }
    if(!parent&&children.empty()){
        try{return box_profile(part,body_id,branches);}
        catch(const std::exception&){return {};}
    }
    if(!parent||!branches.empty())return {};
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
