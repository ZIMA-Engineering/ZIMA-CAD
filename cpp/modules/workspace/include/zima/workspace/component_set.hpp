#pragma once
#include <zima/workspace/routing_ports.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <algorithm>
#include <numbers>
#include <span>

namespace zima::workspace::component_set {
// Draft calculation only. Use port planes and axes in the component's own
// frame. Neither the source document nor its evaluated Family row is edited.
using kernel::Vec3;
inline std::optional<double> bore_diameter(const document::PortReference& axis,
        const kernel::ViewerReferenceGeometry& geometry){
    if(axis.kind=="face")for(const auto& f:geometry.triangle_references)
        if(f.owner_id==axis.owner_id&&f.semantic_key==axis.semantic_key&&
           f.instance_path==axis.instance_path&&f.surface){
            if(f.surface->kind!=kernel::SurfaceGeometry::Kind::Cylinder||!f.surface->reversed||
               !(f.surface->radius>0.))return {};
            return 2.*f.surface->radius;
        }
    return {};
}
// Resolve the two outward-facing bearings in the assembly frame. A selected
// second plane supplies the grip. A numeric grip is measured into the material
// from the first bearing and is never substituted for a lost reference.
struct Grip {
    PortFrame first,second;
    double length{};
    std::optional<double> bore;
};
inline std::optional<Grip> grip(const document::RoutingPort& first,
        const std::optional<document::PortReference>& opposite,std::optional<double> length,
        const kernel::ViewerReferenceGeometry& geometry) {
    using namespace kernel::sheet_material;
    if(bool(opposite)==bool(length))return {};
    auto a=resolve_routing_port(first,geometry);
    if(!a)return {};
    const auto normal=a->outward;
    if(!a->clocking){
        const Vec3 datum=std::abs(normal.x)<.9?Vec3{1,0,0}:Vec3{0,1,0};
        a->clocking=unit(sub(datum,mul(normal,dot(normal,datum))));
    }
    if(opposite){
        const auto plane=port_support(*opposite,geometry);
        if(!plane||plane->kind!=PortSupport::Kind::Plane||
           dot(add(normal,plane->direction),add(normal,plane->direction))>1.e-16)return {};
        length=dot(sub(a->point,plane->origin),normal);
    }
    if(!std::isfinite(*length)||!(*length>1.e-8))return {};
    Grip result{*a,{sub(a->point,mul(normal,*length)),mul(normal,-1.),a->clocking},*length};
    const auto& axis=first.references[1];
    if(axis.kind=="face"){
        result.bore=bore_diameter(axis,geometry);
        if(!result.bore)return {};
    }
    return result;
}

struct Size {
    double diameter{},pitch{};
    bool operator==(const Size&) const = default;
};
struct Option {
    std::string source,row;
    Size nominal;
    double length{};
    std::vector<double> clearance;
};
// Ambiguous sizes and equally suitable rows must be resolved by the designer.
// Never round down to a shorter screw or change the pitch to reach the length.
inline std::optional<std::size_t> select_screw(std::span<const Option> rows,
        std::optional<Size> thread,std::optional<double> clearance,double required,double tolerance){
    if(!(required>0.)||!std::isfinite(required)||!(tolerance>=0.)||!std::isfinite(tolerance)||
       (!thread&&!clearance))return {};
    std::optional<Size> size;
    std::optional<std::size_t> selected;
    bool tied=false;
    for(std::size_t i=0;i<rows.size();++i){
        const auto& row=rows[i];
        if(!(row.nominal.diameter>0.)||!(row.nominal.pitch>0.)||row.source.empty()||row.row.empty()||
            !std::isfinite(row.length)||!(row.length>0.))continue;
        if(thread&&*thread!=row.nominal)continue;
        if(clearance&&!std::ranges::any_of(row.clearance,[&](double d){
            return d>row.nominal.diameter&&std::abs(d-*clearance)<=tolerance;
        }))continue;
        if(size&&*size!=row.nominal)return {};
        size=row.nominal;
        if(row.length<required)continue;
        if(!selected||rows[*selected].length>row.length){selected=i;tied=false;}
        else if(rows[*selected].length==row.length)tied=true;
    }
    return tied?std::nullopt:selected;
}

struct Layer {
    PortFrame contact;
    PortFrame outside;
};
struct Stack {
    std::vector<assembly::ComponentPlacement> placements;
    PortFrame end;
};

inline assembly::ComponentPlacement placement(Vec3 origin,Vec3 x,Vec3 y,Vec3 z){
    const auto c=std::hypot(x.x,x.y);
    constexpr double rad=180./std::numbers::pi;
    return {origin.x,origin.y,origin.z,c>1.e-10?std::atan2(y.z,z.z)*rad:0.,
        std::atan2(-x.z,c)*rad,(c>1.e-10?std::atan2(x.y,x.x):std::atan2(-y.x,y.y))*rad};
}

// Advance away from the joint on either side. An unclocked circular port
// can use a local datum. Target clocking is explicit even on a vertical run.
inline std::optional<Stack> stack(PortFrame anchor,std::span<const Layer> layers){
    using namespace kernel::sheet_material;
    const auto normal=[](Vec3 v){return std::abs(dot(v,v)-1.)<1.e-9;};
    if(!anchor.clocking||!normal(anchor.outward)||!normal(*anchor.clocking)||
       !(std::abs(dot(anchor.outward,*anchor.clocking))<1.e-9)||!std::isfinite(dot(anchor.point,anchor.point)))return {};
    Stack result;
    result.placements.reserve(layers.size());
    const auto z=anchor.outward;
    for(const auto& [contact,outside]:layers){
        const auto axis=outside.outward;
        const auto span=sub(outside.point,contact.point);
        const auto length=dot(span,axis);
        const auto error=sub(span,mul(axis,length));
        const auto skew=add(axis,contact.outward);
        if(!normal(axis)||!(length>1.e-8)||!(dot(error,error)<1.e-14)||!(dot(skew,skew)<1.e-16))return {};
        const auto datum=contact.clocking.value_or(std::abs(axis.x)<.9?Vec3{1,0,0}:Vec3{0,1,0});
        const auto transverse=cross(axis,datum);
        if(!(dot(transverse,transverse)>1.e-16))return {};
        const auto v=unit(transverse),u=cross(v,axis);
        const auto x=*anchor.clocking,y=cross(z,x);
        const auto rotate=[&](Vec3 p){
            return add(mul(x,dot(p,u)),add(mul(y,dot(p,v)),mul(z,dot(p,axis))));
        };
        result.placements.push_back(placement(sub(anchor.point,rotate(contact.point)),
            rotate({1,0,0}),rotate({0,1,0}),rotate({0,0,1})));
        anchor.point=add(anchor.point,mul(z,length));
        if(outside.clocking){
            const auto next=rotate(*outside.clocking);
            if(!normal(next)||!(std::abs(dot(next,z))<1.e-9))return {};
            anchor.clocking=next;
        }
    }
    result.end=anchor;
    return result;
}

struct Joint {
    Stack first,second;
    std::array<PortFrame,2> pipe_ends;
};

// The route station is the middle of the grip (e.g. compressed gasket).
// Engagement is measured from the outside seat back toward the joint.
inline std::optional<Joint> joint(const PortFrame& station,double grip,
        std::span<const Layer> first,std::span<const Layer> second,
        const std::array<double,2>& engagement={}){
    using namespace kernel::sheet_material;
    if(!(grip>=0.)||first.empty()||second.empty())return {};
    const auto side=[&](double sign){
        const auto direction=mul(station.outward,sign);
        return PortFrame{add(station.point,mul(direction,grip*.5)),direction,station.clocking};
    };
    auto a=stack(side(-1.),first),b=stack(side(1.),second);
    if(!a||!b)return {};
    std::array<PortFrame,2> ends{a->end,b->end};
    for(int i:{0,1}){
        const auto& layer=i?second.back():first.back();
        const auto depth=dot(sub(layer.outside.point,layer.contact.point),layer.outside.outward);
        if(!(engagement[i]>=0.&&engagement[i]<=depth))return {};
        ends[i].point=sub(ends[i].point,mul(ends[i].outward,engagement[i]));
    }
    return Joint{std::move(*a),std::move(*b),ends};
}
} // namespace zima::workspace::component_set
