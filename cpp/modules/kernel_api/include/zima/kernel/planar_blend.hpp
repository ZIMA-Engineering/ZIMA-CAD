#pragma once

#include <zima/kernel/geometry_kernel.hpp>

namespace zima::kernel {

// Polynomial strip on the common straight edge of two planes. The section poles
// are offsets from the edge, so a large model translation cannot distort them.
// S(u,v) = origin + Bezier(section,u) + v * span, 0 <= u,v <= 1.
struct PlanarBlend {
    Vec3 origin, span;
    std::vector<Vec3> section;
};

// Each setback vector points FROM the crease TO a rail in the selected half-plane.
// Orders describe contact across the edge, independently of any radius law along it.
[[nodiscard]] inline PlanarBlend planar_blend(
        Vec3 origin, Vec3 span, Vec3 first, Vec3 last, unsigned first_order, unsigned last_order,
        double length_tolerance, double angular_tolerance_rad) {
    const auto length=[](Vec3 a){return std::hypot(a.x,a.y,a.z);};
    const auto scale=[](Vec3 a,double f){return Vec3{a.x*f,a.y*f,a.z*f};};
    const auto dot=[](Vec3 a,Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
    const auto cross=[](Vec3 a,Vec3 b){return Vec3{
        a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
    if(first_order<1||first_order>4||last_order<1||last_order>4||
       !std::isfinite(length(origin))||!std::isfinite(length_tolerance)||length_tolerance<=0||
       !(angular_tolerance_rad>0&&angular_tolerance_rad<1.5707963267948966))
        throw std::invalid_argument("Invalid planar blend parameters");
    const auto direction=[&](Vec3 v){
        const auto n=length(v);
        if(!std::isfinite(n)||n<=length_tolerance)
            throw std::invalid_argument("Degenerate planar blend vector");
        return Vec3{v.x/n,v.y/n,v.z/n};
    };
    const auto axis=direction(span),a=direction(first),b=direction(last);
    const auto sine=std::sin(angular_tolerance_rad);
    if(std::abs(dot(axis,a))>sine||std::abs(dot(axis,b))>sine||
       std::abs(dot(axis,cross(a,b)))<=sine)
        throw std::invalid_argument("Planar blend requires two distinct transverse supports");

    // The first p+1 and last q+1 poles are equally spaced along their supports.
    // They share exactly one pole, the crease. Thus differences 2..p and 2..q
    // vanish at the corresponding ends. The derivative is a convex combination
    // of two non-collinear steps, so the cross section has no stationary point.
    PlanarBlend strip{origin,span,{}};
    strip.section.reserve(first_order+last_order+1);
    for(unsigned i=first_order;i>0;--i)
        strip.section.push_back(scale(first,double(i)/first_order));
    strip.section.push_back({});
    for(unsigned i=1;i<=last_order;++i)
        strip.section.push_back(scale(last,double(i)/last_order));
    return strip;
}

// For symmetric contact order p, the profile has degree 2p. At the
// midpoint the first derivative is B-A. Only the central second difference
// is nonzero, giving 2(2p-1) binom(2p-2,p-1) (A+B) / 4^(p-1).
// Scale the offsets so the osculating circle there has the requested radius.
[[nodiscard]] inline double planar_blend_setback(double half_angle,double radius,unsigned order) {
    constexpr double factors[]{0.,0.,1.5,1.875,2.1875};
    if(order<2||order>4||!(half_angle>0.&&half_angle<1.5707963267948966)||
            !std::isfinite(radius)||!(radius>0.))
        throw std::invalid_argument("Invalid planar blend parameters");
    const double sine=std::sin(half_angle);
    const auto distance=radius*factors[order]*std::cos(half_angle)/(sine*sine);
    if(!std::isfinite(distance))throw std::invalid_argument("Invalid planar blend parameters");
    return distance;
}

} // namespace zima::kernel
