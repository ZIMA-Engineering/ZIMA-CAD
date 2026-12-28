#pragma once
#include <zima/workspace/frame_layout.hpp>
#include <zima/document/part_document.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <zima/kernel/sheet_material.hpp>
#include <cmath>

namespace zima::workspace::frame {
namespace spline_detail {
using Cubic=std::array<Point,4>;
inline double distance(Point a,Point b){
    const auto d=kernel::dimension_sub(a,b);
    return std::hypot(d.x,d.y,d.z);
}
// Chord and control polygon bound the exact cubic arc length. Their gap
// is an absolute error budget shared by the two children on subdivision.
inline double length(const Cubic& p,double error,int depth=0){
    using namespace kernel::sheet_material;
    const auto low=distance(p[0],p[3]);
    const auto high=distance(p[0],p[1])+distance(p[1],p[2])+distance(p[2],p[3]);
    if(high-low<=2.*error)return .5*(high+low);
    if(depth==22||!std::isfinite(high))throw std::invalid_argument("Invalid route geometry");
    const auto a=mul(add(p[0],p[1]),.5),b=mul(add(p[1],p[2]),.5),c=mul(add(p[2],p[3]),.5);
    const auto d=mul(add(a,b),.5),e=mul(add(b,c),.5),f=mul(add(d,e),.5);
    return length({p[0],a,d,f},.5*error,depth+1)+length({f,e,c,p[3]},.5*error,depth+1);
}
inline void display(truss::RouteSpline& spline,const Cubic& p){
    using namespace kernel::sheet_material;
    const auto mix=[](Point a,Point b,double t){return add(a,mul(sub(b,a),t));};
    for(int j=spline.display.empty()?0:1;j<=48;++j){
        const auto t=j/48.;
        const auto a=mix(p[0],p[1],t),b=mix(p[1],p[2],t),c=mix(p[2],p[3],t);
        const auto d=mix(a,b,t),e=mix(b,c,t);
        if(distance(e,d)<1.e-10)throw std::invalid_argument("Invalid route geometry");
        const auto tangent=unit(sub(e,d));
        const auto up=std::abs(tangent.z)<.95?Point{0,0,1}:Point{0,1,0};
        const auto previous=spline.display.empty()?cross(up,tangent):spline.display.back().normal;
        const auto normal=unit(sub(previous,mul(tangent,dot(tangent,previous))));
        spline.display.push_back({mix(d,e,t),tangent,normal});
    }
}
} // namespace spline_detail

// Capture resolved local positions and tangent frames only. References to
// Assembly geometry stay in the Assembly. The project Part gets ordinary
// editable native Points with the same stable station identities.
inline std::shared_ptr<const truss::RouteSpline> route_spline(const document::ConstructionObject& authored,double mm){
    using namespace kernel;
    using namespace document;
    if(authored.curve_points.size()<2)throw std::invalid_argument("Invalid route geometry");
    auto path=std::make_shared<ConstructionObject>(PartDocument::create_construction(ConstructionKind::Curve3D));
    path->curve_type=Curve3DType::InterpolatingSpline;
    path->rotation=authored.rotation;
    path->origin=dimension_scale(authored.origin,mm);
    for(const auto& source:authored.curve_points){
        auto point=PartDocument::create_construction(ConstructionKind::Point);
        point.id=source.id;
        point.container_origin=source.container_origin;
        point.entity_id=source.entity_id;
        point.entity_parent_id=source.entity_parent_id;
        point.parent_construction_id=path->id;
        point.origin=dimension_scale(source.origin,mm);
        point.rotation=source.rotation;
        point.curve_tangent=source.curve_tangent;
        point.curve_tangent_enabled=source.curve_tangent_enabled;
        path->curve_points.push_back(std::move(point));
    }
    const auto frame=annotation_frame(path->origin,path->rotation);
    const auto route=curve3d_route(*path);
    auto result=std::make_shared<truss::RouteSpline>();
    result->path=path;
    for(const auto& span:route.segments){
        if(span.bezier_control_points.size()!=4)throw std::invalid_argument("Invalid route geometry");
        spline_detail::Cubic cubic;
        for(int i=0;i<4;++i)cubic[i]=frame.world(span.bezier_control_points[i]);
        result->segment_keys.push_back(span.source_id);
        result->length+=spline_detail::length(cubic,1.e-5/route.segments.size());
        spline_detail::display(*result,cubic);
    }
    return result;
}
inline bool same_spline(const document::ConstructionObject& a,const document::ConstructionObject& b){
    if(a.curve_type!=b.curve_type||
        a.curve_points.size()!=b.curve_points.size())return false;
    for(std::size_t i=0;i<a.curve_points.size();++i){
        const auto& x=a.curve_points[i];const auto& y=b.curve_points[i];
        if(x.id!=y.id||x.origin!=y.origin||x.rotation!=y.rotation||
           x.curve_tangent!=y.curve_tangent||x.curve_tangent_enabled!=y.curve_tangent_enabled)return false;
    }
    return true;
}
} // namespace zima::workspace::frame
