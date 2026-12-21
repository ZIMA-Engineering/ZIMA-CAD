#include "../app/airfoil_fem.hpp"
#include <zima/flow/sketch_airfoil.hpp>
#include <zima/sketcher/equation_curve.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace zima;
using kernel::Vec3;
void check(bool pass,const char* why) {if(!pass)throw std::runtime_error(why);}
void near(double value,double expected,double limit,const char* why) {
    if(!(std::abs(value-expected)<=limit)) {
        std::cerr<<why<<" got "<<value<<" expected "<<expected<<" tolerance "<<limit<<'\n';
        throw std::runtime_error(why);
    }
}
void rejects(auto f) {
    try {f();}catch(const std::exception&){return;}
    throw std::runtime_error("Invalid FEM inputs accepted");
}
Vec3 sub(Vec3 a,Vec3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
Vec3 cross(Vec3 a,Vec3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
double dot(Vec3 a,Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
double norm(Vec3 v){return std::sqrt(dot(v,v));}

app::AirfoilFemResult solve(const flow::PanelFlow& panel,double alpha,double v=20.,double span=500.,
                            double young=70000.,unsigned steps=8,unsigned layers=2) {
    const auto t=std::chrono::steady_clock::now();
    const auto flow=panel.solve(alpha);
    auto r=app::solve_airfoil_fem(flow,1.225,v,span,{young,.33},steps,layers);
    const auto& s=r.solution;
    const auto& x=r.nodes_mm;
    const auto stride=r.nodes_per_section;
    check(x.size()==(steps+1)*stride&&s.displacement.size()==x.size()&&s.reaction.size()==x.size()&&
        r.loads_N.size()==x.size()&&s.element_von_mises_MPa.size()==r.tetrahedra.size(),"FEM cardinality");
    double volume=0.,work=0.;
    for(const auto& tet:r.tetrahedra) {
        const auto a=x.at(tet[0]);
        const auto six=dot(cross(sub(x.at(tet[1]),a),sub(x.at(tet[2]),a)),sub(x.at(tet[3]),a));
        check(six>0.,"Folded tetrahedron");
        volume+=six/6.;
    }
    const auto& foil=panel.profile();
    double area=0.;
    for(std::size_t i=1;i<foil.stations.size();++i) {
        const auto a=foil.stations[i-1],b=foil.stations[i];
        area+=.5*(b.x-a.x)*(a.upper-a.lower+b.upper-b.lower);
    }
    near(volume,area*foil.chord_m*foil.chord_m*1.e6*span,volume*1.e-10,"Extruded volume");
    Vec3 force{},moment{};
    for(std::size_t i=0;i<x.size();++i) {
        const auto f=r.loads_N[i],m=cross(x[i],f);
        force.x+=f.x;force.y+=f.y;force.z+=f.z;
        moment.x+=m.x*.001;moment.y+=m.y*.001;moment.z+=m.z*.001;
        if(i<stride)check(norm(s.displacement[i])==0.,"Root moved");
        else check(norm(s.reaction[i])==0.,"Reaction outside root");
        work+=dot(s.displacement[i],f);
    }
    check(work>0.&&s.maximum_von_mises_MPa>0.&&std::isfinite(s.maximum_von_mises_MPa),"Invalid energy or stress");
    near(norm(sub(force,r.force_N)),0.,1.e-9,"Nodal resultant");
    near(norm(sub(moment,r.moment_Nm)),0.,1.e-9,"Nodal moment");
    near(force.y*flow.wind.x-force.x*flow.wind.y,flow.lift_per_m(1.225,v,foil.chord_m)*span*.001,1.e-9,"Lift projection");
    near(moment.x,-.0005*span*force.y,1.e-9,"Bending");
    near(moment.y,.0005*span*force.x,1.e-9,"In-plane bending");
    near(force.x+r.reaction_N.x,0.,1.e-5,"Root Fx");
    near(force.y+r.reaction_N.y,0.,1.e-5,"Root Fy");
    near(r.reaction_N.z,0.,1.e-5,"Root Fz");
    near(moment.x+r.reaction_moment_Nm.x,0.,1.e-5,"Root Mx");
    near(moment.y+r.reaction_moment_Nm.y,0.,1.e-5,"Root My");
    near(moment.z+r.reaction_moment_Nm.z,0.,1.e-5,"Root Mz");
    std::cout<<alpha<<" deg, "<<steps<<" x "<<layers*2<<", tets "<<r.tetrahedra.size()
        <<", displacement "<<s.maximum_displacement_mm<<" mm, stress "<<s.maximum_von_mises_MPa<<" MPa, "
        <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count()<<" ms\n";
    return r;
}
}

int main() try {
    auto sk=sketcher::Sketch::create_default();
    sketcher::set_equation(sk,{},flow::naca0012());
    const flow::PanelFlow panel(flow::sketch_airfoil(sk,1.,32));
    const auto a=solve(panel,5.),b=solve(panel,-5.),zero=solve(panel,0.);
    near(a.force_N.y,-b.force_N.y,1.e-9,"Reversed pressure");
    near(a.moment_Nm.z,-b.moment_Nm.z,1.e-9,"Reversed torsion");
    near(zero.force_N.y,0.,1.e-9,"Zero incidence force");
    near(zero.solution.displacement.back().y,0.,1.e-11,"Symmetric trailing edge bent");
    near(a.solution.displacement.back().y,-b.solution.displacement.back().y,1.e-10,"Mirrored tip motion");
    const auto slower=solve(panel,5.,10.),stiffer=solve(panel,5.,20.,500.,140000.);
    near(slower.solution.maximum_displacement_mm,a.solution.maximum_displacement_mm*.25,1.e-11,"Speed squared");
    near(stiffer.solution.maximum_displacement_mm,a.solution.maximum_displacement_mm*.5,1.e-11,"Stiffness scaling");
    near(stiffer.solution.maximum_von_mises_MPa,a.solution.maximum_von_mises_MPa,1.e-8,"Stress scaling");
    auto camber=panel.profile();
    for(auto& station:camber.stations) {
        const auto y=.06*station.x*(1.-station.x);
        station.upper+=y;station.lower+=y;
    }
    const auto curved=solve(flow::PanelFlow(camber),0.,20.,350.);
    check(curved.force_N.y>0.,"Camber lost");
    const auto flow=panel.solve(5.);
    for(const double span:{0.,-50.})rejects([&]{(void)app::solve_airfoil_fem(flow,1.225,20.,span,{70000.,.33},8,2);});
    rejects([&]{(void)app::solve_airfoil_fem(flow,1.225,20.,500.,{70000.,.5},8,2);});
    rejects([&]{(void)app::solve_airfoil_fem(flow,1.225,20.,500.,{70000.,.3},0,2);});
    rejects([&]{(void)app::solve_airfoil_fem(flow,1.225,20.,500.,{70000.,.3},8,0);});
    const flow::PanelFlow full(flow::sketch_airfoil(sk,1.));
    const auto wing=solve(full,5.,20.,500.,70000.,16,2);
    near(wing.force_N.x,-6.1282,.0001,"Full wing Fx");
    near(wing.force_N.y,73.2425,.0005,"Full wing Fy");
    near(wing.moment_Nm.z,19.2009,.0001,"Full wing Mz");
    const auto fine=solve(full,5.,20.,500.,70000.,24,3);
    near(fine.reaction_N.y,wing.reaction_N.y,1.e-5,"Mesh-dependent load");
    return 0;
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
