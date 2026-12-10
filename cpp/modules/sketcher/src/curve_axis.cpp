#include <zima/sketcher/curve_axis.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include "exact_external_circle.hpp"

namespace zima::sketcher {
std::optional<CurveAxis> certified_curve_axis(const kernel::BSplineGeometry& curve,double tolerance) {
    using namespace kernel;
    if(!std::isfinite(tolerance)||tolerance<=0)return {};
    curve.validate();
    const auto origin=curve.poles.front();
    Vec3 x{},normal{};double size{},height{};
    for(const auto& pole:curve.poles) {
        const auto delta=dimension_sub(pole,origin);
        const auto length=std::hypot(delta.x,delta.y,delta.z);size=std::max(size,length);
        if(dimension_dot(x,x)<.5&&length>tolerance)x=dimension_scale(delta,1./length);
        if(dimension_dot(x,x)<.5)continue;
        const auto perpendicular=dimension_cross(x,delta);
        const auto distance=std::hypot(perpendicular.x,perpendicular.y,perpendicular.z);
        if(distance>height){height=distance;normal=perpendicular;}
    }
    if(size<=tolerance)return {};
    const auto exact_tolerance=std::min(tolerance,
        32*std::numeric_limits<double>::epsilon()*std::max(1.,size));
    // Positive rational weights place the complete curve in the convex hull
    // of its poles, so this bounds the entire support, not only sample points.
    if(height<=exact_tolerance)return CurveAxis{origin,x,false,0.};
    normal=dimension_scale(normal,1./height);
    const auto y=dimension_cross(normal,x);
    auto planar=curve;
    for(auto& pole:planar.poles) {
        const auto delta=dimension_sub(pole,origin);
        if(std::abs(dimension_dot(delta,normal))>tolerance)return {};
        pole={dimension_dot(delta,x),dimension_dot(delta,y),0.};
    }
    const auto circle=detail::exact_external_circle(planar);
    if(!circle)return {};
    const auto point=dimension_add(origin,dimension_add(
        dimension_scale(x,circle->center[0]),dimension_scale(y,circle->center[1])));
    return CurveAxis{point,normal,true,circle->radius};
}
}
