#include "../app/airfoil_mesh.hpp"
#include <zima/flow/airfoil.hpp>
#include <algorithm>
#include <cmath>
#include <zima/document/fem_presentation.hpp>
#include <limits>
#include <iostream>
#include <stdexcept>

namespace {
using namespace zima;
using V=kernel::Vec3;
using Id=std::uint32_t;
using Order=document::FemElementOrder;
void check(bool pass,const char* why){if(!pass)throw std::runtime_error(why);}
void reject(auto f) {
    try{f();}catch(const std::invalid_argument&){return;}
    throw std::runtime_error("Invalid transfer accepted");
}
V add(V a,V b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
V sub(V a,V b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
double norm(V a){return std::hypot(a.x,a.y,a.z);}
const document::SectionFrame frame{{83.,42.,-50.},{0.,1.,0.},{0.,0.,1.},{1.,0.,0.}};

// Straight diamond section. Each coarse face spans eight CFD panels.
// Rotate and translate the whole mesh, place the slice off midspan.
app::FemVolumeMesh wing(Order order) {
    app::FemVolumeMesh m;
    m.order=order;
    auto& p=m.surface.vertices;
    for(double z:{-100.,125.,300.}) {
        for(auto [x,y]:std::array<std::array<double,2>,4>{{{0.,0.},{500.,-80.},{500.,80.},{1000.,0.}}})
            p.push_back(add(frame.origin,{z,x,y}));
    }
    for(Id i:{0u,4u})for(auto t:std::array<std::array<Id,3>,2>{{{0,1,2},{1,3,2}}}) {
        const Id a=i+t[0],b=i+t[1],c=i+t[2];
        m.tetrahedra.push_back({a,b,c,c+4});
        m.tetrahedra.push_back({a,b,c+4,b+4});
        m.tetrahedra.push_back({a,a+4,b+4,c+4});
    }
    if(order==Order::Quadratic) {
        std::map<std::pair<Id,Id>,Id> mid;
        for(auto& t:m.tetrahedra) {
            unsigned k=4;
            for(auto [i,j]:std::array<std::pair<Id,Id>,6>{{{0,1},{1,2},{2,0},{0,3},{2,3},{1,3}}}) {
                const auto a=t[i],b=t[j];
                auto [it,new_node]=mid.emplace(std::minmax(a,b),Id(p.size()));
                if(new_node) {
                    const auto q=add(p[a],p[b]);
                    p.push_back({q.x/2,q.y/2,q.z/2});
                }
                t[k++]=it->second;
            }
        }
    }
    auto& root=m.condition_regions["root"];
    root.kind=document::FemRegionKind::Surface;
    for(Id i=0;i<p.size();++i)if(p[i].x==frame.origin.x-100.)root.nodes.push_back(i);
    auto& tip=m.condition_regions["tip"];
    tip.kind=document::FemRegionKind::Point;tip.nodes={11};tip.elements={{11}};
    return m;
}

void transfer(Order order,const flow::PanelFlow& panel,double angle) {
    auto m=wing(order);
    const auto copy=m;
    const auto cfd=panel.solve(angle);
    const auto load=app::map_airfoil_pressure(m,frame,cfd,1.225,20.);
    const auto slow=app::map_airfoil_pressure(m,frame,cfd,1.225,10.);
    V total{},moment{},reference{};
    double twist=0.;
    for(auto l:cfd.skin_loads(1.225,20.)) {
        reference.y+=.4*l.fx_n_m;
        reference.z+=.4*l.fy_n_m;
        twist+=.4*l.mz_nm_m;
    }
    const auto& nodes=m.surface.vertices;
    bool mid=false;
    for(std::size_t i=0;i<nodes.size();++i) {
        const auto f=load.forces_N.at(i),s=slow.forces_N.at(i);
        check(f.x==0.&&norm(sub(f,add(add(s,s),add(s,s))))<1.e-10,"Span force or scaling");
        if(i>=12&&norm(f)>1.e-7)mid=true;
        const auto p=sub(nodes[i],frame.origin);
        if(p.y==500.&&p.z==0.)check(norm(f)==0.,"Internal or end-cap load");
        total=add(total,f);
        moment=add(moment,cross(p,f));
    }
    check(mid==(order==Order::Quadratic),"Missing quadratic edge loads");
    check(norm(sub(total,reference))<1.e-9&&load.span_mm==400.,"Resultant");
    check(norm(sub(moment,{1000.*twist,-100.*reference.z,100.*reference.y}))<1.e-6,"Moment");
    check(m.tetrahedra==copy.tetrahedra&&nodes==copy.surface.vertices,"Changed input mesh");

    document::FemDefinition def;
    def.mesh.order=order;
    document::FemCondition root;
    root.id="root";root.region=document::FemRegionKind::Surface;root.placement.reference_valid=true;
    document::FemCondition tip;
    tip.id="tip";tip.kind=document::FemConditionKind::Force;tip.region=document::FemRegionKind::Point;
    tip.force_N=17.;tip.placement.reference_valid=true;
    def.conditions={root,tip};
    auto solve=[&](const auto& forces){return app::solve_fem_linear_statics(m,def,{72500.,.32},{},nullptr,forces);};
    const auto r=solve(load.forces_N);
    const auto dir=document::fem_force_direction(tip);
    const V extra{17.*dir.x,17.*dir.y,17.*dir.z};
    total=add(total,extra);moment=add(moment,cross(sub(nodes[11],frame.origin),extra));
    for(std::size_t i=0;i<nodes.size();++i) {
        total=add(total,r.reaction[i]);
        moment=add(moment,cross(sub(nodes[i],frame.origin),r.reaction[i]));
    }
    check(norm(total)<1.e-5&&norm(moment)<.01&&r.maximum_displacement_mm>0.,"Combined reactions");
    auto bad=load.forces_N;
    bad.front().y=std::numeric_limits<double>::quiet_NaN();
    reject([&]{solve(bad);});
    bad.pop_back();
    reject([&]{solve(bad);});
    auto invalid=frame;invalid.origin.x+=500.;
    reject([&]{(void)app::map_airfoil_pressure(m,invalid,cfd,1.225,20.);});
    m.surface.vertices[8].z+=2.;
    reject([&]{(void)app::map_airfoil_pressure(m,frame,cfd,1.225,20.);});
    m=copy;
    m.tetrahedra.pop_back();
    reject([&]{(void)app::map_airfoil_pressure(m,frame,cfd,1.225,20.);});
    std::cout<<nodes.size()<<" nodes, angle "<<angle<<", force residual "<<norm(total)<<" N, moment residual "<<norm(moment)*.001<<" Nm\n";
}
} // namespace

int main() try {
    flow::Airfoil foil;foil.chord_m=1.;
    for(int i=0;i<=16;++i) {
        const double y=.01*std::min(i,16-i);
        foil.stations.push_back({i/16.,y,-y});
    }
    const flow::PanelFlow panel(foil);
    for(auto order:{Order::Linear,Order::Quadratic})
        for(double angle:{-5.,0.,5.})transfer(order,panel,angle);
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
