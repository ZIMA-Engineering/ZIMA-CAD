#pragma once
#include <zima/kernel/exact_surface.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/kernel/curve_evaluation.hpp>
#include <numeric>
#include <zima/kernel/sheet_material.hpp>
#include <zima/sketcher/sketch.hpp>
#include <algorithm>
#include <cmath>
#include <map>

namespace zima::workspace::blank {
using kernel::Vec3;
using kernel::ExactSurfaceGeometry;
struct Estimate {
    std::vector<std::vector<Vec3>> contours;
    double max_edge_error{}; // largest relative length change on any complete source edge
};

namespace detail {
using namespace kernel::sheet_material;
[[noreturn]] inline void unsupported(){
    throw std::invalid_argument("Cannot estimate this blank. Check the trim loops and the reference surface.");
}
inline double norm(Vec3 v){return std::hypot(v.x,v.y,v.z);}

// Frame coordinates are (X,Y,heading). For each surface coordinate curve
// integrate speed and signed geodesic curvature times speed. A straight
// planar coordinate line and a great circle both have zero turning.
class Map {
    const ExactSurfaceGeometry& face;
    double offset,spine,start;
    bool swap;
    std::map<double,Vec3> frames;
    unsigned budget=500000;
public:
    Map(const ExactSurfaceGeometry& s,bool across,double fraction,double d)
        :face(s),offset(d),spine(across?std::lerp(s.u_min,s.u_max,fraction):std::lerp(s.v_min,s.v_max,fraction)),
         start(across?std::midpoint(s.v_min,s.v_max):std::midpoint(s.u_min,s.u_max)),swap(across){}
    kernel::SurfaceEvaluation at(double a,double b){
        if(!budget--)unsupported();
        auto e=kernel::evaluate_exact_surface(face,swap?b:a,swap?a:b,offset);
        if(!e.regular)unsupported();
        if(swap){std::swap(e.du,e.dv);std::swap(e.duu,e.dvv);}
        return e;
    }
    Vec3 advance(Vec3 frame,double a,double b,double fixed,bool transverse,unsigned depth=0){
        if(a==b)return frame;
        const auto rate=[&](double t,double angle){
            const auto e=transverse?at(fixed,t):at(t,fixed);
            const auto v=transverse?e.dv:e.du,acc=transverse?e.dvv:e.duu;
            const auto n=cross(e.du,e.dv);
            const double speed=norm(v),area=norm(n);
            if(!(speed>1.e-12&&area>1.e-12))unsupported();
            return Vec3{speed*std::cos(angle),speed*std::sin(angle),dot(n,cross(v,acc))/(area*speed*speed)};
        };
        const auto step=[&](Vec3 p,double from,double to){
            const double d=to-from,m=std::midpoint(from,to);
            const auto k1=rate(from,p.z),k2=rate(m,p.z+d*k1.z/2);
            const auto k3=rate(m,p.z+d*k2.z/2),k4=rate(to,p.z+d*k3.z);
            return add(p,mul(add(add(k1,k4),mul(add(k2,k3),2)),d/6));
        };
        const double mid=std::midpoint(a,b);
        const auto coarse=step(frame,a,b),fine=step(step(frame,a,mid),mid,b);
        const auto delta=sub(fine,coarse);
        if(std::hypot(delta.x,delta.y)<1.e-5&&std::abs(delta.z)<1.e-9&&std::abs(fine.z-frame.z)<.5)return fine;
        if(depth>=18)unsupported();
        return advance(advance(frame,a,mid,fixed,transverse,depth+1),mid,b,fixed,transverse,depth+1);
    }
    Vec3 operator()(Vec3 uv) {
        const double a=swap?uv.y:uv.x,b=swap?uv.x:uv.y;
        auto [it,created]=frames.try_emplace(a);
        if(created){
            auto f=advance({},start,a,spine,false);
            const auto e=at(a,spine);
            f.z+=std::atan2(norm(cross(e.du,e.dv)),dot(e.du,e.dv));
            it->second=f;
        }
        auto p=advance(it->second,spine,b,a,true);
        if(!std::isfinite(p.x)||!std::isfinite(p.y))unsupported();
        p.z=0;
        return p;
    }
    double speed(const kernel::BSplineGeometry& edge,double t) {
        const auto uv=kernel::bspline_value(edge,t),v=kernel::bspline_derivative(edge,t);
        const auto e=swap?at(uv.y,uv.x):at(uv.x,uv.y);
        return norm(add(mul(e.du,swap?v.y:v.x),mul(e.dv,swap?v.x:v.y)));
    }
};

inline bool intersects(Vec3 a,Vec3 b,Vec3 c,Vec3 d){
    if(std::max(a.x,b.x)<std::min(c.x,d.x)||std::max(c.x,d.x)<std::min(a.x,b.x)||
       std::max(a.y,b.y)<std::min(c.y,d.y)||std::max(c.y,d.y)<std::min(a.y,b.y))return false;
    const auto side=[](Vec3 x,Vec3 y,Vec3 p){return cross(sub(y,x),sub(p,x)).z;};
    return side(a,b,c)*side(a,b,d)<=0&&side(c,d,a)*side(c,d,b)<=0;
}
} // namespace detail

inline Estimate estimate(const ExactSurfaceGeometry& s,bool across=false,double fraction=.5,double offset=0.) {
    using namespace detail;
    if(s.trim_loops.empty()||!(fraction>0&&fraction<1)||!std::isfinite(offset))unsupported();
    s.validate();
    Map map(s,across,fraction,offset);
    Estimate result;
    std::size_t count=0;
    for(const auto& loop:s.trim_loops) {
        auto& points=result.contours.emplace_back();
        for(const auto& edge:loop) {
            double length=0.,flat=0.;
            const auto value=[&](double t){return map(kernel::bspline_value(edge,t));};
            const auto first=value(0.);
            if(points.empty())points.push_back(first);
            if(norm(sub(first,points.back()))>1.e-4)unsupported();
            const auto trace=[&](auto&& self,double a,double b,Vec3 p,Vec3 q,unsigned depth)->void {
                const double m=std::midpoint(a,b),h=b-a;
                const auto centre=value(m),u=value(a+h*.25),v=value(b-h*.25);
                const auto deviation=[&](Vec3 pt,double t){return norm(sub(pt,add(p,mul(sub(q,p),t))));};
                const double high=h*(map.speed(edge,a+h*.1127016653792583)*5+
                    map.speed(edge,m)*8+map.speed(edge,a+h*.8872983346207417)*5)/18;
                const double low=h*(map.speed(edge,a+h*.2113248654051871)+map.speed(edge,a+h*.7886751345948129))/2;
                if(std::max({deviation(u,.25),deviation(centre,.5),deviation(v,.75)})>.02||
                   std::abs(high-low)>1.e-6*std::max(1.,high)) {
                    if(depth==18)unsupported();
                    self(self,a,m,p,centre,depth+1);self(self,m,b,centre,q,depth+1);
                    return;
                }
                length+=high;
                flat+=norm(sub(q,p));
                if(++count>4096||norm(sub(q,points.back()))<1.e-7)unsupported();
                points.push_back(q);
            };
            const double lo=edge.knots[edge.degree],range=edge.knots[edge.poles.size()]-lo;
            for(std::size_t i=edge.degree;i<edge.poles.size();++i) {
                if(edge.knots[i]==edge.knots[i+1])continue;
                const double a=(edge.knots[i]-lo)/range,b=(edge.knots[i+1]-lo)/range;
                trace(trace,a,b,points.back(),value(b),0);
            }
            if(!(length>1.e-7&&std::isfinite(length)))unsupported();
            result.max_edge_error=std::max(result.max_edge_error,std::abs(flat/length-1.));
        }
        if(points.size()<4||norm(sub(points.front(),points.back()))>1.e-4)unsupported();
        points.pop_back();
    }
    // A folded outline is unsafe even as an editable starting contour.
    for(const auto& loop:result.contours)for(std::size_t i=0;i<loop.size();++i){
        for(const auto& other:result.contours) {
            const bool same=&loop==&other;
            for(std::size_t j=same?i+2:0;j<other.size();++j) {
                if(same&&i==0&&j+1==loop.size())continue;
                if(intersects(loop[i],loop[(i+1)%loop.size()],other[j],other[(j+1)%other.size()]))unsupported();
            }
            if(same)break;
        }
    }
    return result;
}

inline sketcher::Sketch editable_sketch(const Estimate& result){
    auto s=sketcher::Sketch::create_default();
    s.plane=sketcher::SketchPlane::XY;s.plane_auto=false;s.refresh_default_frame();
    for(const auto& points:result.contours){
        const auto base=s.points.size();
        for(const auto& p:points)s.points.push_back({kernel::make_stable_id(),p.x,p.y});
        for(std::size_t i=0;i<points.size();++i)
            s.segments.push_back({kernel::make_stable_id(),s.points[base+i].id,s.points[base+(i+1)%points.size()].id});
    }
    return s;
}
} // namespace zima::workspace::blank
