#pragma once
#include <zima/kernel/dimension_layout.hpp>
#include <zima/workspace/sketch_truss.hpp>
#include <algorithm>
#include <cmath>

namespace zima::app::wire_results {
using namespace workspace::truss;
inline Point vector(const Vector& v){return {v[0],v[1],v[2]};}

// Euler-Bernoulli centreline in global millimetres. Axial displacement is
// linear. Transverse displacement is cubic with slopes theta x chord.
// Subtract the secant slope from both ends of a linear interpolant.
struct Shape {
    Point ua,ub,da,db;
    bool curved{};
    Shape(const Mesh& mesh,const Member& m,const FrameResult& result)
        :ua(vector(result.displacement_mm[m.a])),ub(vector(result.displacement_mm[m.b])){
        if(result.rotation_rad.empty())return;
        using namespace kernel;
        const auto chord=dimension_sub(mesh.nodes[m.b],mesh.nodes[m.a]);
        const auto t=dimension_unit(chord);
        const auto du=dimension_sub(ub,ua);
        const auto transverse=dimension_sub(du,dimension_scale(t,dimension_dot(t,du)));
        da=dimension_sub(dimension_cross(vector(result.rotation_rad[m.a]),chord),transverse);
        db=dimension_sub(dimension_cross(vector(result.rotation_rad[m.b]),chord),transverse);
        curved=da!=Point{}||db!=Point{};
    }
    Point displacement(double t)const{
        using namespace kernel;
        const auto linear=dimension_add(dimension_scale(ua,1-t),dimension_scale(ub,t));
        return dimension_add(linear,dimension_scale(
            dimension_sub(dimension_scale(da,1-t),dimension_scale(db,t)),t*(1-t)));
    }
};

// A display scale only. Include bending between stationary end nodes.
inline double fit_scale(const Mesh& mesh,const FrameResult& result){
    Point low=mesh.nodes.front(),high=low;
    double peak=0;
    for(const auto p:mesh.nodes){
        low={std::min(low.x,p.x),std::min(low.y,p.y),std::min(low.z,p.z)};
        high={std::max(high.x,p.x),std::max(high.y,p.y),std::max(high.z,p.z)};
    }
    for(const auto& m:mesh.members){
        const Shape shape(mesh,m,result);
        const int steps=shape.curved?24:1;
        for(int i=0;i<=steps;++i){
            const auto v=shape.displacement(double(i)/steps);
            peak=std::max(peak,std::hypot(v.x,v.y,v.z));
        }
    }
    const double span=std::hypot(high.x-low.x,high.y-low.y,high.z-low.z);
    if(peak==0)return 1.;
    const double desired=.1*span/peak;
    return std::clamp(std::round(desired*1000.)/1000.,.001,1000000.);
}
} // namespace zima::app::wire_results
