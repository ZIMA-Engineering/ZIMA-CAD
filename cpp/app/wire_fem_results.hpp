#pragma once
#include <zima/kernel/dimension_layout.hpp>
#include <zima/workspace/sketch_truss.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace zima::app::wire_results {
using namespace workspace::truss;
inline Point vector(const Vector& v){return {v[0],v[1],v[2]};}

inline int display_steps(const CircularPath& arc){
    return arc.sweep?2*std::max(1,int(std::ceil(std::abs(arc.sweep)*90/std::numbers::pi))):1;
}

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
        // Reconstruct free slopes from the zero end-moment equations.
        if(!result.hinged.empty()){
            const bool a=result.hinged[m.a],b=result.hinged[m.b];
            if(a&&b)da=db=Point{};
            else if(a)da=dimension_scale(db,-.5);
            else if(b)db=dimension_scale(da,-.5);
        }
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
    const auto include=[&](Point p){
        low={std::min(low.x,p.x),std::min(low.y,p.y),std::min(low.z,p.z)};
        high={std::max(high.x,p.x),std::max(high.y,p.y),std::max(high.z,p.z)};
    };
    for(const auto p:mesh.nodes)include(p);
    for(std::size_t k=0;k<mesh.members.size();++k){
        const auto& m=mesh.members[k];
        if(m.arc.sweep){
            const auto& samples=result.arc_displacements.at(k);
            for(std::size_t i=0;i<samples.size();++i){
                include(on_path(mesh.nodes[m.a],mesh.nodes[m.b],m.arc,double(i)/(samples.size()-1)));
                const auto& v=samples[i];
                peak=std::max(peak,std::hypot(v[0],v[1],v[2]));
            }
            continue;
        }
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
