#include <zima/document/bevel_gear_geometry.hpp>
#include <chrono>
#include <iostream>
using namespace zima::document::gear_geometry;
namespace {
struct V { double x,y,z; };
V cross3(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
double dot3(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
V rotate3(V p,double a){return {p.x*std::cos(a)-p.y*std::sin(a),p.x*std::sin(a)+p.y*std::cos(a),p.z};}
void membership(const BevelProfile& g,unsigned branch,double u) {
    // Independent spatial cutter normals and relative angular velocity. Do not
    // use the implementation's Taylor jets or its projected curve equations.
    V q{1,0,0},t{0,0,0};
    if(branch==0){q.y=u;q.z=g.h;t.y=1;}
    else if(branch==1){q.y=g.cy+g.rho*std::cos(u);q.z=g.cz+g.rho*std::sin(u);t.y=-std::sin(u);t.z=std::cos(u);}
    else {q.y=g.H-g.K*u;q.z=u;t.y=-g.K;t.z=1;}
    const V n=cross3(q,t);
    const double roll=std::atan2(n.z*q.y-n.y*q.z,n.x*q.z-n.z);
    // atan2 may return the same envelope line with its opposite orientation.
    const double phi=roll>pi/2?roll-pi:roll< -pi/2?roll+pi:roll;
    const V relative{-std::cos(g.delta)*std::cos(phi),std::cos(g.delta)*std::sin(phi),0};
    require(std::abs(dot3(n,cross3(relative,q)))<1e-12,"Bevel cutter has nonzero normal velocity");
    const V crown=rotate3(q,phi);
    const V gear{std::sin(g.delta)*crown.x-std::cos(g.delta)*crown.z,crown.y,
        std::cos(g.delta)*crown.x+std::sin(g.delta)*crown.z};
    const V turned=rotate3(gear,-phi/std::sin(g.delta));
    const auto actual=g.point(branch,u);
    require(std::hypot(actual.x-turned.y*g.z/turned.z,actual.y-turned.x*g.z/turned.z)<1e-10*g.p.module,
        "Bevel point left its cutter-envelope ruling");
}
}
int main(){try{
    unsigned count=0;
    for(auto counts:{std::pair{12u,48u},std::pair{20u,40u},std::pair{30u,30u},std::pair{40u,20u}})
    for(double module:{.1,2.,10.})for(double radius:{0.,.25/(1-std::sin(20*pi/180))}) {
        Parameters p;p.kind=Kind::Bevel;p.teeth=counts.first;p.mating_teeth=counts.second;p.module=module;p.cutter_radius=radius;
        const auto begin=std::chrono::steady_clock::now();BevelProfile g(p,bevel_pitch_angle(p),1.5);
        double error=0;
        for(unsigned branch=0;branch<3;++branch)for(const auto& c:g.curves[branch])for(unsigned i=0;i<=100;++i){
            const double t=i/100.,u=c.first+(c.last-c.first)*t;
            const double e=norm(evaluate(c,t)-g.point(branch,u));error=std::max(error,e);
            require(e<c.error_bound+module*1e-12,"Bevel measured error exceeds derivative bound");membership(g,branch,u);
        }
        require(norm(g.point(0,g.cy)-g.point(1,pi/2))<module*1e-10,"Bevel tip/corner join split");
        require(norm(g.point(1,g.root_end)-g.point(2,g.flank_start))<module*1e-8,"Bevel root/flank join split");
        const auto pitch=g.point(2,0);
        require(std::abs(norm(pitch)-module*p.teeth/2)<module*1e-10,"Bevel pitch radius mismatch");
        require(std::abs(std::atan2(pitch.x,pitch.y)-pi/(2*p.teeth))<1e-12,"Bevel pitch thickness mismatch");
        require(g.max_bound*1.5<=std::min(.001,.0005*module)*.25,"Bevel outer end exceeds curve tolerance");
        std::cout<<p.teeth<<'/'<<counts.second<<" m="<<module<<" corner="<<radius<<" undercut="<<g.undercut
            <<" error="<<error<<" ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count()<<'\n';++count;
    }
    for(double shaft:{60.,90.,120.})for(double shift:{-.1,.1}) {
        Parameters p;p.kind=Kind::Bevel;p.teeth=30;p.mating_teeth=30;p.shaft_angle_degrees=shaft;p.shift=shift;p.thickness_reduction=.04;
        BevelProfile g(p,bevel_pitch_angle(p));const auto pitch=g.point(2,0);
        const double half=pi/(2*p.teeth)-2*shift*std::tan(p.pressure_degrees*pi/180)/p.teeth+p.thickness_reduction/(p.module*p.teeth);
        require(std::abs(std::atan2(pitch.x,pitch.y)-half)<1e-12,"Bevel shifted pitch thickness mismatch");++count;
    }
    for(unsigned n=0;n<3;++n){Parameters p;if(n==0)p.shaft_angle_degrees=180;if(n==1)p.cutter_radius=100;if(n==2)p.thickness_reduction=100;
        bool rejected=false;try{BevelProfile g(p,bevel_pitch_angle(p));}catch(const std::invalid_argument&){rejected=true;}
        require(rejected,"Invalid bevel geometry was accepted");}
    std::cout<<"Bevel profile matrix PASS: "<<count<<" cases\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
