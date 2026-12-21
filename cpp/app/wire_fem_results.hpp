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
    SpanWeight weight;
    bool curved{};
    Shape(const Mesh& mesh,const Member& m,const FrameResult& result,bool axial_only=false)
        :ua(vector(result.displacement_mm[m.a])),ub(vector(result.displacement_mm[m.b])){
        if(axial_only||result.rotation_rad.empty())return;
        bend(mesh.nodes[m.a],mesh.nodes[m.b],vector(result.rotation_rad[m.a]),vector(result.rotation_rad[m.b]),
             !result.hinged.empty()&&result.hinged[m.a],!result.hinged.empty()&&result.hinged[m.b]);
    }
    Shape(Point a,Point b):ua(a),ub(b){}
    void bend(Point start,Point end,Point ra,Point rb,bool a,bool b){
        using namespace kernel;
        const auto chord=dimension_sub(end,start);
        const auto t=dimension_unit(chord);
        const auto du=dimension_sub(ub,ua);
        const auto transverse=dimension_sub(du,dimension_scale(t,dimension_dot(t,du)));
        da=dimension_sub(dimension_cross(ra,chord),transverse);
        db=dimension_sub(dimension_cross(rb,chord),transverse);
        // Reconstruct free slopes from the zero end-moment equations.
        if(a&&b)da=db=Point{};
        else if(a)da=dimension_scale(db,-.5);
        else if(b)db=dimension_scale(da,-.5);
        curved=da!=Point{}||db!=Point{};
    }
    void distributed(const FrameResult& result,std::size_t member,std::size_t span,bool a,bool b){
        if(result.weight.empty()||result.weight.at(member).empty())return;
        using namespace kernel;
        weight=result.weight.at(member).at(span);
        // Add the slope from the condensed load to the homogeneous field.
        if(a)da=dimension_add(da,dimension_scale(weight.bending,b?1.:.5));
        if(b)db=dimension_sub(db,dimension_scale(weight.bending,a?1.:.5));
        curved=true;
    }
    Shape(const Mesh& mesh,std::size_t i,const FrameResult& result)
        :Shape(mesh,mesh.members.at(i),result,result.cables.contains(i)){
        if(!result.weight.empty()&&!result.weight.at(i).empty()){
            const auto& m=mesh.members[i];
            distributed(result,i,0,result.hinged.at(m.a),result.hinged.at(m.b));
        }
    }
    Point displacement(double t)const{
        using namespace kernel;
        const auto linear=dimension_add(dimension_scale(ua,1-t),dimension_scale(ub,t));
        const auto f=t*(1-t);
        auto correction=dimension_sub(dimension_scale(da,1-t),dimension_scale(db,t));
        correction=dimension_add(correction,dimension_add(weight.axial,dimension_scale(weight.bending,f)));
        return dimension_add(linear,dimension_scale(correction,f));
    }
};

// Sample the actual element field, independent of display tessellation,
// playback phase and displacement magnification.
inline Point sample(const Mesh& mesh,const FrameResult& result,const document::MemberMeasurement& p){
    if(!p.member)return vector(result.displacement_mm.at(p.index));
    const auto& m=mesh.members.at(p.index);
    if(!m.arc.sweep)return Shape(mesh,p.index,result).displacement(p.fraction);
    const auto& u=result.arc_displacements.at(p.index);
    const auto& r=result.arc_rotations.at(p.index);
    const auto n=u.size()-1;
    const auto i=std::min(n-1,std::size_t(p.fraction*n));
    const auto at=[&](std::size_t k){return on_path(mesh.nodes[m.a],mesh.nodes[m.b],m.arc,double(k)/n);};
    Shape shape(vector(u.at(i)),vector(u.at(i+1)));
    shape.bend(at(i),at(i+1),vector(r.at(i)),vector(r.at(i+1)),i==0&&result.hinged.at(m.a),
               i+1==n&&result.hinged.at(m.b));
    shape.distributed(result,p.index,i,i==0&&result.hinged.at(m.a),i+1==n&&result.hinged.at(m.b));
    return shape.displacement(p.fraction*n-i);
}

// Project the pick ray onto the authored centreline. Search all angular
// intervals of an arc, then refine on the exact curve, never on a display edge.
inline double station(const Mesh& mesh,std::size_t index,Point origin,Point ray){
    using namespace kernel;
    const auto& m=mesh.members.at(index);
    const auto a=mesh.nodes.at(m.a),b=mesh.nodes.at(m.b);
    ray=dimension_unit(ray);
    const auto perpendicular=[&](Point v){return dimension_sub(v,dimension_scale(ray,dimension_dot(ray,v)));};
    if(!m.arc.sweep){
        const auto span=perpendicular(dimension_sub(b,a));
        const auto l2=dimension_dot(span,span);
        if(l2<1.e-20)return .5;
        return std::clamp(dimension_dot(dimension_sub(origin,a),span)/l2,0.,1.);
    }
    const auto distance=[&](double t){
        const auto v=perpendicular(dimension_sub(on_path(a,b,m.arc,t),origin));
        return dimension_dot(v,v);
    };
    double best=0.,cost=distance(0);
    const auto visit=[&](double t){const auto f=distance(t);if(f<cost){best=t;cost=f;}};
    visit(1.);
    constexpr int bins=24;
    for(int k=0;k<bins;++k){
        double lo=double(k)/bins,hi=double(k+1)/bins;
        for(int j=0;j<68;++j){
            const auto left=(lo*2+hi)/3.,right=(lo+hi*2)/3.;
            if(distance(left)<distance(right))hi=right;else lo=left;
        }
        visit((lo+hi)*.5);
    }
    return best;
}

// A display scale only. Include bending between stationary end nodes.
inline double fit_scale(const Mesh& mesh,const FrameResult& result,double stationary=1.){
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
        const Shape shape(mesh,k,result);
        const int steps=shape.curved?24:1;
        for(int i=0;i<=steps;++i){
            const auto v=shape.displacement(double(i)/steps);
            peak=std::max(peak,std::hypot(v.x,v.y,v.z));
        }
    }
    const double span=std::hypot(high.x-low.x,high.y-low.y,high.z-low.z);
    if(peak==0)return stationary;
    const double desired=.1*span/peak;
    return std::clamp(std::round(desired*1000.)/1000.,.001,1000000.);
}
} // namespace zima::app::wire_results
