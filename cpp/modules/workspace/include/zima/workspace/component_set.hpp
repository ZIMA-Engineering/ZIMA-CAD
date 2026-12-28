#pragma once
#include <zima/workspace/routing_ports.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <numbers>
#include <span>

namespace zima::workspace::component_set {
// Draft calculation only. Use port planes and axes in the component's own
// frame. Neither the source document nor its evaluated Family row is edited.
using kernel::Vec3;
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
