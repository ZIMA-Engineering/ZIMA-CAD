#include <zima/document/mech_groove.hpp>
#include <zima/document/groove_catalog.hpp>
#include <zima/document/placement_orientation.hpp>
#include <zima/document/part_document.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace zima::document {
namespace {
using V=kernel::Vec3;
double dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
V add(V a,V b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
V mul(V a,double k){return {a.x*k,a.y*k,a.z*k};}
V sub(V a,V b){return add(a,mul(b,-1));}
V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
V unit(V a){const auto length=std::sqrt(dot(a,a));
    if(!std::isfinite(length)||length<1e-12)throw std::invalid_argument("Groove support frame is invalid");
    return mul(a,1/length);}
}


// Selected ordinary-load profiles. Each size stores actual machining dimensions,
// independent of the order of the presets and of the external symbol library.
const std::vector<ReliefSize>& relief_sizes(GrooveProfile type) {
    static const std::vector<ReliefSize> d{{.8,.1,1},{1.4,.2,1.6},{2.2,.3,2.5},{3.4,.4,4}};
    static const std::vector<ReliefSize> f{{.5,.1,.1,.1},{1,.1,.2,.1},{2,.2,.4,.1},{2.5,.3,.8,.2},{4,.4,1.2,.3}};
    static const std::vector<ReliefSize> e{{1.6,1,.8},{2.5,1.6,1.25},{4,2.5,2},{6,3.8,3}};
    switch(type) {
    case GrooveProfile::ReliefD:return d;
    case GrooveProfile::ReliefE:return e;
    case GrooveProfile::ReliefF:case GrooveProfile::ReliefG:return f;
    default:throw std::invalid_argument("Invalid groove profile");
    }
}

std::string relief_designation(GrooveProfile type,const ReliefSize& size) {
    const auto number=[](double n){
        std::array<char,48> out{};
        const auto end=std::to_chars(out.data(),out.data()+out.size(),n);
        return std::string(out.data(),end.ptr);
    };
    const char letter=type==GrooveProfile::ReliefD?'D':type==GrooveProfile::ReliefE?'E':
                      type==GrooveProfile::ReliefF?'F':'G';
    return std::string(1,letter)+" "+number(size.width)+" × "+number(size.depth);
}

void MechGrooveParameters::set_relief(GrooveProfile type,const ReliefSize& size) {
    profile=type;width=size.width;depth=size.depth;radius=size.radius;
    shoulder=type==GrooveProfile::ReliefF?size.shoulder:0.;
    catalogue.clear();row.clear();width_position=0;
}

sketcher::Sketch relief_profile(const std::string& id,const MechGrooveParameters& p) {
    validate_mech_groove(p);
    auto s=sketcher::Sketch::create_default();s.id=id;
    const auto point=[&](const char* role,double x,double y,bool aux=false){
        const auto key=id+":"+role;s.points.push_back({key,x,y,false,aux});return key;
    };
    const auto line=[&](const char* role,const auto& a,const auto& b){
        s.segments.push_back({id+":"+role,a,b});
    };
    constexpr double pi=std::numbers::pi;
    const double b=p.width,h=p.depth,r=p.radius;
    const auto reject=[] {throw std::invalid_argument("Relief dimensions do not fit the selected profile");};
    if(p.profile==GrooveProfile::ReliefD) {
        // Preserve b, h and R independently. A chord shorter than the full
        // circle opening leaves equal short straight lands at the two ends.
        const double half=b/2;
        if(half>r)reject();
        const double rise=half*half/(r+std::sqrt((r-half)*(r+half)));
        if(rise>h+1e-9)reject();
        const auto a=point("first-mouth",-half,0),z=point("last-mouth",half,0);
        const auto center=point("cutter-centre",0,r-h,true);
        auto left=a,right=z;
        if(h-rise>1e-9) {
            left=point("first-floor",-half,rise-h);right=point("last-floor",half,rise-h);
            line("first-wall",a,left);line("last-wall",right,z);
        }
        const double angle=std::asin(half/r);
        s.arcs.push_back({id+":floor",center,left,right,r,1.5*pi-angle,1.5*pi+angle});
        line("mouth",z,a);
    } else if(p.profile==GrooveProfile::ReliefE) {
        // X bisects the free wedge. At full feed the semicircle is tangent
        // to both straight sides of the tool and reaches behind the corner.
        const double mouth=r/std::tan(27.5*pi/180),cx=mouth-h;
        if(std::abs(2*r-b)>1e-8||cx>=r-1e-8)reject();
        const auto first=point("first-mouth",mouth,r),last=point("last-mouth",mouth,-r);
        const auto left=point("first-floor",cx,r),right=point("last-floor",cx,-r);
        const auto center=point("cutter-centre",cx,0,true);
        line("first-wall",first,left);
        s.arcs.push_back({id+":floor",center,left,right,r,.5*pi,1.5*pi});
        line("last-wall",right,last);line("mouth",last,first);
    } else if(p.profile==GrooveProfile::ReliefF||p.profile==GrooveProfile::ReliefG) {
        // Origin at the theoretical shoulder. The runout is tangent to the
        // floor at both ends. Use a 20 degree exit within the 15–30 degree range.
        const bool f=p.profile==GrooveProfile::ReliefF;
        const double entry=f?8*pi/180:0,exit=20*pi/180;
        const double x0=r-(f?p.shoulder:0.),y=r-h;
        const double x1=b-h/std::tan(exit)-r*std::tan(exit/2);
        const double u=x0-r*std::cos(entry),v=y+r*std::sin(entry);
        const double start=f?v-u/std::tan(entry):y;
        if(x1<=x0+1e-8||start<0||y>=r*std::cos(exit)||(f&&u>=0))reject();
        const auto a=point("first-mouth",0,start),z=point("last-mouth",b,0);
        auto first=a;
        if(f) {first=point("entry-contact",u,v);line("entry",a,first);}
        const auto left=point("first-floor",x0,-h),right=point("last-floor",x1,-h);
        const auto last=point("exit-contact",x1+r*std::sin(exit),y-r*std::cos(exit));
        const auto c1=point("entry-centre",x0,y,true),c2=point("exit-centre",x1,y,true);
        s.arcs.push_back({id+":entry-round",c1,first,left,r,pi-entry,1.5*pi});
        line("floor",left,right);
        s.arcs.push_back({id+":exit-round",c2,right,last,r,1.5*pi,1.5*pi+exit});
        line("exit",last,z);line("mouth",z,a);
    } else throw std::invalid_argument("Invalid groove profile");
    s.validate();return s;
}

void validate_mech_groove(const MechGrooveParameters& p) {
    if(p.profile!=GrooveProfile::Rectangular&&p.profile!=GrooveProfile::Circular&&!is_relief(p.profile))
        throw std::invalid_argument("Invalid groove profile");
    for(const double value:{p.width,p.depth,p.radius})
        if(!std::isfinite(value)||value<=1e-9||value>1e6)
            throw std::invalid_argument("Groove dimensions must be positive and finite");
    if(!std::isfinite(p.support_diameter)||p.support_diameter<0||
            !std::isfinite(p.width_position)||p.width_position<0||p.width_position>1)
        throw std::invalid_argument("Invalid groove catalogue selection");
    if(p.profile==GrooveProfile::Circular&&p.depth>=2*p.radius)
        throw std::invalid_argument("Circular groove depth must be smaller than its cutter diameter");
    if(is_relief(p.profile)&&(!p.catalogue.empty()||!std::isfinite(p.shoulder)||p.shoulder<0||p.shoulder>1e6||
            !std::isfinite(p.length)||p.length<=1e-9||p.length>1e6))
        throw std::invalid_argument("Invalid groove catalogue selection");
    if(!p.section.empty())static_cast<void>(sketcher::Sketch::from_serialized(p.section));
}

nlohmann::json serialize_mech_groove(const MechGrooveParameters& p) {
    validate_mech_groove(p);
    nlohmann::json result={{"version",1},{"profile",static_cast<int>(p.profile)},
        {"width",p.width},{"depth",p.depth},{"radius",p.radius},
        {"catalogue",p.catalogue},{"row",p.row},{"width_position",p.width_position},
        {"support",{{"owner",p.support.owner_id},{"key",p.support.semantic_key},{"occurrence",p.support.instance_path}}},
        {"support_diameter",p.support_diameter},{"internal",p.internal},{"section",p.section}};
    if(is_relief(p.profile)) {
        result["version"]=2;
        result["reverse"]=p.reverse;
        result["shoulder"]=p.shoulder;
        result["length"]=p.length;
    }
    return result;
}

MechGrooveParameters load_mech_groove(const nlohmann::json& j) {
    const int version=j.at("version"),profile=j.at("profile");
    if(version!=1&&version!=2)throw std::invalid_argument("Unsupported groove definition version");
    if(version==1?(profile<0||profile>1):(profile<2||profile>5))throw std::invalid_argument("Invalid groove profile");
    MechGrooveParameters p;p.profile=static_cast<GrooveProfile>(profile);
    p.support={j.at("support").at("owner"),j.at("support").at("key"),j.at("support").at("occurrence")};
#define LOAD(field) j.at(#field).get_to(p.field)
    LOAD(width);LOAD(depth);LOAD(radius);LOAD(catalogue);LOAD(row);LOAD(width_position);
    LOAD(support_diameter);LOAD(internal);LOAD(section);
    if(version==2){LOAD(reverse);LOAD(shoulder);LOAD(length);}
#undef LOAD
    validate_mech_groove(p);return p;
}

HistoryContainer create_mech_groove() {
    auto result=PartDocument::create_sketch_container();
    result.feature_kind=FeatureKind::MechGroove;
    result.combine_mode=CombineMode::Subtract;result.name="Groove";
    return result;
}

sketcher::Sketch groove_section(const std::string& owner,const MechGrooveParameters& p,
        const kernel::SurfaceGeometry& support,V origin) {
    validate_mech_groove(p);
    if(owner.empty()||support.kind!=kernel::SurfaceGeometry::Kind::Cylinder||
            !std::isfinite(support.radius)||support.radius<=1e-9||p.internal!=support.reversed)
        throw std::invalid_argument("Groove requires a cylindrical material face");
    if(!p.internal&&p.depth>=support.radius)
        throw std::invalid_argument("Groove depth reaches the shaft axis");
    const auto axis=unit(support.axis);
    const auto radial=unit(sub(support.radial,mul(axis,dot(support.radial,axis))));
    auto sketch=sketcher::Sketch::create_default();
    sketch.id=owner+":groove-section";sketch.owner_container_id=owner;
    sketch.resolved_origin=origin;sketch.resolved_x_axis=radial;
    sketch.resolved_y_axis=axis;sketch.resolved_normal=cross(radial,axis);sketch.plane_auto=false;
    const auto point=[&](const char* role,double x,double y,bool construction=false){
        const auto id=sketch.id+":"+role;sketch.points.push_back({id,x,y,false,construction});return id;};
    const auto line=[&](const char* role,const std::string& a,const std::string& b){
        sketch.segments.push_back({sketch.id+":"+role,a,b});};
    const double r=support.radius, sign=p.internal?1.:-1.;
    if(is_relief(p.profile)) {
        if(p.profile==GrooveProfile::ReliefE)throw std::invalid_argument("Invalid groove profile");
        auto relief=relief_profile(sketch.id,p);
        const double direction=p.reverse?-1.:1.;
        for(auto& q:relief.points) {
            const double x=r-sign*q.y;
            q.y=direction*q.x;q.x=x;
        }
        for(auto& arc:relief.arcs) {
            arc.start_angle=direction*(std::numbers::pi/2+sign*arc.start_angle);
            arc.end_angle=direction*(std::numbers::pi/2+sign*arc.end_angle);
            if(sign*direction<0) {
                std::swap(arc.start_angle,arc.end_angle);
                std::swap(arc.start_point_id,arc.end_point_id);
            }
        }
        sketch.points=std::move(relief.points);sketch.segments=std::move(relief.segments);
        sketch.arcs=std::move(relief.arcs);
    } else if(p.profile==GrooveProfile::Rectangular) {
        const auto a=point("first-mouth",r,-p.width/2);
        const auto b=point("first-floor",r+sign*p.depth,-p.width/2);
        const auto c=point("last-floor",r+sign*p.depth,p.width/2);
        const auto d=point("last-mouth",r,p.width/2);
        line("first-wall",a,b);line("floor",b,c);line("last-wall",c,d);line("mouth",d,a);
    } else {
        const double half=std::sqrt(p.depth*(2*p.radius-p.depth));
        const double alpha=std::acos(std::clamp(1-p.depth/p.radius,-1.,1.));
        const double first_angle=p.internal?-alpha:std::numbers::pi-alpha;
        const double last_angle=p.internal?alpha:std::numbers::pi+alpha;
        const auto center=point("cutter-centre",r+sign*(p.depth-p.radius),0,true);
        const auto first=point("first-mouth",r,p.internal?-half:half);
        const auto last=point("last-mouth",r,p.internal?half:-half);
        sketch.arcs.push_back({sketch.id+":floor",center,first,last,p.radius,first_angle,last_angle});
        line("mouth",last,first);
    }
    const auto a=point("axis-first",0,-1,true),b=point("axis-last",0,1,true);
    sketch.segments.push_back({sketch.id+":axis",a,b,true,true});
    sketch.validate();return sketch;
}

kernel::FaceReference mech_groove_support(const HistoryContainer& value,
        const kernel::ViewerReferenceGeometry& refs) {
    if(value.feature_kind!=FeatureKind::MechGroove)
        throw std::invalid_argument("This container is not a groove");
    std::optional<kernel::FaceReference> support;
    for(const auto& ref:value.placement.references) {
        if(ref.orientation_only||!ref.use_axis)continue;
        const auto found=std::ranges::find_if(refs.triangle_references,[&](const auto& face){
            return face.owner_id==ref.owner_id&&face.semantic_key==ref.semantic_key&&face.instance_path==ref.instance_path;});
        if(found==refs.triangle_references.end()||!found->surface||found->surface_result||
                found->surface->kind!=kernel::SurfaceGeometry::Kind::Cylinder)continue;
        if(support&&*support!=*found)throw std::invalid_argument("Groove requires one cylindrical axis reference");
        support=*found;
    }
    if(!support&&placement_references_use_whole_origin(value.placement.references)&&value.mech_groove.support.valid()) {
        const auto found=std::ranges::find(refs.triangle_references,value.mech_groove.support);
        if(found!=refs.triangle_references.end()&&found->surface&&!found->surface_result&&
                found->surface->kind==kernel::SurfaceGeometry::Kind::Cylinder)support=*found;
    }
    if(!support)throw std::invalid_argument("Select a cylindrical material face in Axis mode for the groove");
    return *support;
}

namespace {
HistoryContainer straight_relief(HistoryContainer value,const kernel::ViewerReferenceGeometry& refs) {
    auto& p=value.mech_groove;
    std::array<kernel::FaceReference,2> pair{};
    int count=0;
    for(const auto& ref:value.placement.references) {
        if(ref.orientation_only||ref.use_axis||ref.owner_id.empty())continue;
        const auto face=std::ranges::find_if(refs.triangle_references,[&](const auto& a){
            return a.owner_id==ref.owner_id&&a.semantic_key==ref.semantic_key&&a.instance_path==ref.instance_path;
        });
        if(face==refs.triangle_references.end()||!face->surface||face->surface_result||
                face->surface->kind!=kernel::SurfaceGeometry::Kind::Plane)continue;
        pair[count++]=*face;
        if(count==2)break;
    }
    const auto normal=[](const auto& f){return mul(unit(f.surface->axis),f.surface->reversed?-1.:1.);};
    if(count!=2||std::abs(dot(normal(pair[0]),normal(pair[1]))+std::cos(55*std::numbers::pi/180))>1.e-7)
        throw std::invalid_argument("Select the two planar flanks of a 55° dovetail first");
    auto& placement=value.placement;
    if(!resolve_placement(placement,refs))throw std::invalid_argument("Groove placement references are unavailable");
    const V origin{placement.x,placement.y,placement.z};
    for(const auto& f:pair)
        if(std::abs(dot(sub(origin,f.surface->origin),normal(f)))>1.e-7)
            throw std::invalid_argument("The relief origin must lie on the intersection of the flanks");
    auto s=relief_profile(value.id+":groove-section",p);
    s.owner_container_id=value.id;s.plane_auto=false;s.resolved_origin=origin;
    s.resolved_x_axis=unit(add(normal(pair[0]),normal(pair[1])));
    s.resolved_y_axis=unit(sub(normal(pair[0]),normal(pair[1])));
    s.resolved_normal=cross(s.resolved_x_axis,s.resolved_y_axis);
    s.validate();p.section=s.serialized();p.support=pair[0];p.support_diameter=0;p.internal=false;
    value.combine_mode=CombineMode::Subtract;
    return value;
}
}

HistoryContainer resolve_mech_groove_draft(HistoryContainer value,
        const kernel::ViewerReferenceGeometry& refs) {
    if(value.mech_groove.profile==GrooveProfile::ReliefE)return straight_relief(std::move(value),refs);
    const auto support=mech_groove_support(value,refs);
    const auto& surface=*support.surface;
    auto placement=value.placement;
    if(!resolve_placement(placement,refs))throw std::invalid_argument("Groove placement references are unavailable");
    const V origin{placement.x,placement.y,placement.z};
    const auto axis=unit(surface.axis),delta=sub(origin,surface.origin);
    const auto off_axis=sub(delta,mul(axis,dot(delta,axis)));
    if(std::sqrt(dot(off_axis,off_axis))>1e-7)
        throw std::invalid_argument("Groove origin must lie on the selected cylinder axis");
    auto& p=value.mech_groove;p.support=support;p.support_diameter=2*surface.radius;p.internal=surface.reversed;
    select_groove_size(p);
    if(p.profile==GrooveProfile::Circular)p.width=2*std::sqrt(p.depth*(2*p.radius-p.depth));
    p.section=groove_section(value.id,p,surface,origin).serialized();
    value.placement=placement;value.combine_mode=CombineMode::Subtract;
    return value;
}

std::vector<kernel::ViewerEdge> mech_groove_preview_edges(const HistoryContainer& feature) {
    const auto& p=feature.mech_groove;
    if(p.section.empty())return {};
    const auto section=sketcher::Sketch::from_serialized(p.section);
    std::vector<kernel::ViewerEdge> result;
    if(p.profile==GrooveProfile::ReliefE) {
        const auto delta=mul(section.resolved_normal,p.reverse?-p.length:p.length);
        for(auto edge:section.viewer_mesh().edges) {
            edge.reference={feature.id,"preview:groove:first:"+edge.reference.semantic_key,{}};
            result.push_back(edge);
            for(auto& q:edge.points)q=add(q,delta);
            edge.reference.semantic_key+=":last";result.push_back(std::move(edge));
        }
        for(const auto& q:section.points)if(!q.construction) {
            const auto v=add(section.resolved_origin,add(mul(section.resolved_x_axis,q.x),mul(section.resolved_y_axis,q.y)));
            kernel::ViewerEdge edge;edge.reference={feature.id,"preview:groove:side:"+q.id,{}};
            edge.points={v,add(v,delta)};result.push_back(std::move(edge));
        }
        return result;
    }
    const auto radial=section.resolved_x_axis,axis=section.resolved_y_axis,tangent=cross(axis,radial);
    const auto world=[&](double r,double z,double angle){return add(section.resolved_origin,
        add(mul(axis,z),add(mul(radial,r*std::cos(angle)),mul(tangent,r*std::sin(angle)))));};
    const auto circle=[&](double r,double z,const std::string& role){
        kernel::ViewerEdge edge;edge.reference={feature.id,"preview:groove:"+role,{}};
        for(int i=0;i<=96;++i)edge.points.push_back(world(r,z,2*std::numbers::pi*i/96));
        result.push_back(std::move(edge));};
    for(const auto& point:section.points)if(!point.construction)circle(point.x,point.y,point.id);
    const auto shape=section.viewer_mesh();
    for(int meridian=0;meridian<4;++meridian)for(const auto& edge:shape.edges) {
        if(edge.reference.semantic_key.find(":axis")!=std::string::npos)continue;
        kernel::ViewerEdge preview;preview.reference={feature.id,"preview:groove:section:"+
            std::to_string(meridian)+":"+edge.reference.semantic_key,{}};
        for(const auto& point:edge.points) {
            const auto delta=sub(point,section.resolved_origin);
            preview.points.push_back(world(dot(delta,radial),dot(delta,axis),meridian*std::numbers::pi/2));
        }
        result.push_back(std::move(preview));
    }
    if(p.profile==GrooveProfile::Circular)
        circle(p.support_diameter/2+(p.internal?p.depth:-p.depth),0,"floor");
    return result;
}
}
