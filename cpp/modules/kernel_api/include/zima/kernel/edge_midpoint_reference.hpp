#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <charconv>
#include <cmath>
#include <optional>
#include <map>
#include <tuple>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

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
[[nodiscard]] std::vector<ViewerPoint> prepared_edge_midpoints(const Geometry& geometry) {
    // Inventory exact source identities without allocating three strings and
    // an ordered-map node for every edge. The length-prefixed midpoint key is
    // injective; grouping by its source preserves ambiguity rejection.
    using Key=std::tuple<std::string_view,std::string_view,std::string_view>;
    struct Hash {
        std::size_t operator()(const Key& key) const {
            auto result=std::hash<std::string_view>{}(std::get<0>(key));
            for(const auto value:{std::get<1>(key),std::get<2>(key)})
                result^=std::hash<std::string_view>{}(value)+0x9e3779b9+(result<<6)+(result>>2);
            return result;
        }
    };
    struct Entry { const ViewerEdge* edge;std::optional<ViewerPoint> point; };
    std::unordered_map<Key,Entry,Hash> points;
    points.reserve(geometry.edges.size());
    for(const auto& edge:geometry.edges) {
        auto point=edge_midpoint(edge);
        const bool eligible=point.has_value();
        const auto& ref=edge.reference;
        const Key key{ref.owner_id,ref.semantic_key,ref.instance_path};
        const auto [it,inserted]=points.emplace(key,Entry{&edge,std::move(point)});
        if(!inserted&&(!eligible||!same_midpoint_segment(*it->second.edge,edge)))it->second.point.reset();
    }
    std::unordered_set<Key,Hash> existing;
    existing.reserve(geometry.points.size());
    for(const auto& point:geometry.points)
        existing.emplace(point.reference.owner_id,point.reference.semantic_key,point.reference.instance_path);
    std::vector<ViewerPoint*> ordered;
    ordered.reserve(points.size());
    for(auto& [key,entry]:points)if(entry.point) {
        const auto& ref=entry.point->reference;
        if(!existing.contains({ref.owner_id,ref.semantic_key,ref.instance_path}))ordered.push_back(&*entry.point);
    }
    // Preserve the previous generated-key order, including decimal key lengths.
    // The returned tail owns its records; preparing it never mutates the source.
    std::sort(ordered.begin(),ordered.end(),[](const auto* a,const auto* b) {
        const auto& x=a->reference;const auto& y=b->reference;
        return std::tie(x.owner_id,x.semantic_key,x.instance_path)<std::tie(y.owner_id,y.semantic_key,y.instance_path);
    });
    std::vector<ViewerPoint> result;result.reserve(ordered.size());
    for(auto* point:ordered)result.push_back(std::move(*point));
    return result;
}
template<class Geometry>
void append_edge_midpoints(Geometry& geometry) {
    auto points=prepared_edge_midpoints(geometry);
    geometry.points.insert(geometry.points.end(),std::make_move_iterator(points.begin()),
        std::make_move_iterator(points.end()));
}
}
