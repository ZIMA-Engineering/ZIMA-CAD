#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <charconv>
#include <cmath>
#include <optional>
#include <map>
#include <tuple>
#include <string_view>

namespace zima::kernel {
inline constexpr std::string_view edge_midpoint_prefix="midpoint:edge:";

// Derived identity of one exact finite segment, independent of coordinates,
// tessellation and orientation. The occurrence remains part of its identity.
[[nodiscard]] inline VertexReference edge_midpoint_reference(const EdgeReference& edge) {
    return {edge.owner_id,std::string(edge_midpoint_prefix)+
        std::to_string(edge.semantic_key.size())+":"+edge.semantic_key,edge.instance_path};
}
template<class Ref>
[[nodiscard]] std::optional<EdgeReference> edge_midpoint_source(const Ref& reference) {
    std::string_view key=reference.semantic_key;
    if(!key.starts_with(edge_midpoint_prefix))return {};
    key.remove_prefix(edge_midpoint_prefix.size());
    const auto separator=key.find(':');
    if(separator==std::string_view::npos)return {};
    std::size_t length{};
    const auto parsed=std::from_chars(key.data(),key.data()+separator,length);
    if(parsed.ec!=std::errc{}||parsed.ptr!=key.data()+separator||length==0||
            key.size()-separator-1!=length)return {};
    return EdgeReference{reference.owner_id,std::string(key.substr(separator+1)),reference.instance_path};
}

[[nodiscard]] inline std::optional<ViewerPoint> edge_midpoint(const ViewerEdge& edge) {
    if(!edge.reference.valid()||edge.infinite||edge.parameter_seam||edge.annotation||!edge.exact_spline)return {};
    const auto& curve=*edge.exact_spline;
    // Both native Sketch segments and exact trimmed OCCT lines use this
    // rational degree-one representation. Display samples are never inputs.
    if(curve.degree!=1||curve.poles.size()!=2||curve.knots.size()!=4||curve.weights.size()!=2||
       curve.knots[0]!=curve.knots[1]||curve.knots[2]!=curve.knots[3]||
       !(curve.knots[1]<curve.knots[2])||!std::isfinite(curve.knots[1])||!std::isfinite(curve.knots[2])||
       !(curve.weights[0]>0)||!(curve.weights[1]>0)||
       !std::isfinite(curve.weights[0])||!std::isfinite(curve.weights[1]))return {};
    const auto a=curve.poles.front(),b=curve.poles.back();
    if(!std::isfinite(a.x)||!std::isfinite(a.y)||!std::isfinite(a.z)||
       !std::isfinite(b.x)||!std::isfinite(b.y)||!std::isfinite(b.z)||
       std::hypot(b.x-a.x,b.y-a.y,b.z-a.z)<=1e-9)return {};
    ViewerPoint result{{a.x+(b.x-a.x)*.5,a.y+(b.y-a.y)*.5,a.z+(b.z-a.z)*.5},
        edge_midpoint_reference(edge.reference)};
    result.always_visible=false;
    result.surface_result=edge.surface_result;
    return result;
}

[[nodiscard]] inline bool same_midpoint_segment(const ViewerEdge& a,const ViewerEdge& b) {
    if(!a.exact_spline||!b.exact_spline)return false;
    const auto near=[](Vec3 x,Vec3 y){return std::hypot(x.x-y.x,x.y-y.y,x.z-y.z)<=1e-9;};
    const auto& x=a.exact_spline->poles;const auto& y=b.exact_spline->poles;
    return x.size()==2&&y.size()==2&&((near(x[0],y[0])&&near(x[1],y[1]))||
        (near(x[0],y[1])&&near(x[1],y[0])));
}

template<class Geometry,class Ref>
[[nodiscard]] std::optional<ViewerPoint> find_edge_midpoint(const Geometry& geometry,const Ref& reference) {
    const auto source=edge_midpoint_source(reference);
    if(!source)return {};
    std::optional<ViewerPoint> result;
    const ViewerEdge* first{};
    for(const auto& edge:geometry.edges) {
        const auto& key=edge.reference;
        if(key.owner_id!=source->owner_id||key.semantic_key!=source->semantic_key||key.instance_path!=source->instance_path)continue;
        const auto point=edge_midpoint(edge);
        if(!point)return {};
        // An identity must resolve to one segment. Do not silently choose a
        // surviving fragment when different trimmed descendants share a key.
        if(first&&!same_midpoint_segment(*first,edge))return {};
        first=&edge;
        result=point;
    }
    return result;
}

template<class Geometry>
void append_edge_midpoints(Geometry& geometry) {
    using Key=std::tuple<std::string,std::string,std::string>;
    struct Entry { const ViewerEdge* edge;std::optional<ViewerPoint> point; };
    std::map<Key,Entry> points;
    for(const auto& edge:geometry.edges) {
        const auto point=edge_midpoint(edge);
        const auto ref=edge_midpoint_reference(edge.reference);
        const Key key{ref.owner_id,ref.semantic_key,ref.instance_path};
        const auto [it,inserted]=points.emplace(key,Entry{&edge,point});
        if(!inserted&&(!point||!same_midpoint_segment(*it->second.edge,edge)))it->second.point.reset();
    }
    for(const auto& point:geometry.points)points.erase({point.reference.owner_id,point.reference.semantic_key,point.reference.instance_path});
    for(const auto& [key,entry]:points)if(entry.point)geometry.points.push_back(*entry.point);
}
}
