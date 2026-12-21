#include <zima/flow/sketch_airfoil.hpp>
#include <zima/sketcher/equation_curve.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace {
using namespace zima;
using namespace zima::flow;
constexpr double pi=std::numbers::pi;
void check(bool valid,const char* why) { if(!valid)throw std::runtime_error(why); }
void near(double actual,double expected,double tolerance) {
    if(!(std::abs(actual-expected)<=tolerance)) {
        std::cerr<<actual<<" vs "<<expected<<" tolerance "<<tolerance<<'\n';
        throw std::runtime_error("Airfoil mismatch");
    }
}
void rejects(auto f) {
    try { f(); } catch(const std::exception&) { return; }
    throw std::runtime_error("Invalid airfoil accepted");
}

void reference() {
    // Conformal map w=z+1/z of an offset circle through z=1.
    // The exact Kutta circulation is -4 pi U R sin(alpha).
    constexpr double offset=.1,r=1+offset,d=1+2*offset,c=2+d+1/d;
    const auto exact=8*pi*r/c*std::sin(5*pi/180.);
    double previous=1.;
    for(int n:{48,96,192}) {
        Airfoil foil{1.,{{0,0,0}}};
        for(int i=1;i<n;++i) {
            double t=pi*(1.-double(i)/n),x=r*std::cos(t)-offset,y=r*std::sin(t);
            const auto v=1./(x*x+y*y),h=y*(1-v)/c;
            foil.stations.push_back({1+(x*(1+v)-2)/c,h,-h});
        }
        foil.stations.push_back({1,0,0});
        auto result=PanelFlow(std::move(foil)).solve(5);
        std::cout<<"Joukowski "<<n<<" CL "<<result.cl<<" exact "<<exact<<" circulation "<<result.circulation_cl<<'\n';
        const auto error=std::abs(result.cl-exact);
        check(error<previous,"Pressure integral did not converge");
        previous=error;
    }
    check(previous<.002,"Pressure integral error");
}

void exercise() {
    auto sk=sketcher::Sketch::create_default();
    const auto id=sketcher::set_equation(sk,{},naca0012());
    const auto source=sk.serialized();
    const auto start=std::chrono::steady_clock::now();
    PanelFlow flow(sketch_airfoil(sk,1));
    std::cout<<"Sketch and panel setup ms "<<std::chrono::duration<double,std::milli>(
        std::chrono::steady_clock::now()-start).count()<<'\n';
    check(sk.serialized()==source,"Source sketch changed");
    const auto& section=flow.profile();
    near(section.chord_m,1.,1.e-10);
    for(const auto& p:section.stations) {
        const double x=p.x;
        const double h=.6*(.2969*std::sqrt(x)-.126*x-.3516*x*x+.2843*x*x*x-.1036*x*x*x*x);
        near(p.upper,h,2.e-8);near(p.lower,-h,2.e-8);
    }
    auto base=flow.solve(0),plus=flow.solve(5),minus=flow.solve(-5);
    for(const auto* r:{&base,&plus,&minus}) {
        std::cout<<"NACA 0012 CL "<<r->cl<<", circulation "<<r->circulation_cl<<", residual "
            <<r->normal_residual<<", lift "<<r->lift_per_m(1.225,20.,1.)<<'\n';
        const auto loads=r->skin_loads(1.225,20.);
        check(loads.size()==192,"Missing pressure panels");
        double fx=0.,fy=0.,mz=0.,nodal_moment=0.;
        for(std::size_t i=0;i<loads.size();++i) {
            const auto& l=loads[i];
            const auto& before=loads[(i+loads.size()-1)%loads.size()];
            near(l.x0,before.x1,1.e-14);near(l.y0,before.y1,1.e-14);
            near(l.fx_n_m*(l.x1-l.x0)+l.fy_n_m*(l.y1-l.y0),0.,1.e-12);
            near(l.pressure_pa,245.*(1-r->tangential[i]*r->tangential[i]),1.e-9);
            fx+=l.fx_n_m;fy+=l.fy_n_m;mz+=l.mz_nm_m;
            nodal_moment+=.5*(l.x0*(l.fy_n_m+before.fy_n_m)-l.y0*(l.fx_n_m+before.fx_n_m));
        }
        near(nodal_moment,mz,1.e-10);
        near(fy*r->wind.x-fx*r->wind.y,r->lift_per_m(1.225,20.,1.),1.e-9);
        if(r==&base)near(mz,0.,1.e-8);
        if(r==&plus)check(mz>30.&&mz<42.,"Unexpected nose moment");
        std::cout<<"Skin Fx, Fy, Mz per span "<<fx<<" "<<fy<<" "<<mz<<'\n';
        near(r->normal_residual,0.,1.e-10);
        near(r->cl,r->circulation_cl,.01);
        near(r->tangential.front(),-r->tangential.back(),.02);
    }
    near(base.cl,0.,1.e-7);near(plus.cl,-minus.cl,1.e-7);
    near(plus.cl,.6,.025);
    near(plus.lift_per_m(1.225,40.,.5),2*plus.lift_per_m(1.225,20.,1.),1.e-8);
    for(int i=0;i<20;++i) {
        auto a=flow.exterior(i/15.,.11).at(plus.wind);
        auto b=flow.exterior(i/15.,-.11).at(minus.wind);
        near(a.x,b.x,1.e-7);near(a.y,-b.y,1.e-7);
        near(a.cp()+a.speed()*a.speed(),1.,1.e-12);
    }
    near(flow.exterior(1.e5,1.e5).at(plus.wind).speed(),1.,1.e-5);
    for(int n:{48,192}) {
        auto result=PanelFlow(sketch_airfoil(sk,1,n)).solve(5);
        std::cout<<"NACA "<<n<<" CL "<<result.cl<<'\n';
        near(result.cl,plus.cl,.01);
    }
    auto modified=naca0012();
    modified.parameters="chord = 50\nthickness = 0.12";
    modified.x="2+chord*t*t";
    modified.y="3+"+modified.y;
    modified.start="1";modified.end="-1";
    sketcher::set_equation(sk,id,modified);
    sk.plane=sketcher::SketchPlane::YZ;
    sk.plane_offset=26;
    PanelFlow translated(sketch_airfoil(sk,10));
    near(translated.profile().chord_m,.5,1.e-8);
    near(translated.solve(5).cl,plus.cl,1.e-6);
    rejects([&]{flow.solve(16);});
    rejects([&]{base.skin_loads(-1.,20.);});
    sk.suppressed=true;
    rejects([&]{sketch_airfoil(sk,1);});
    auto open=sketcher::Sketch::create_default();
    (void)open.add_segment(0,0,100,0);
    rejects([&]{sketch_airfoil(open,1);});
    (void)open.add_segment(100,0,100,20);
    (void)open.add_segment(100,20,0,20);
    (void)open.add_segment(0,20,0,0);
    rejects([&]{PanelFlow invalid(sketch_airfoil(open,1));});
}
}
int main() try {
    exercise();
    reference();
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';return 1;
}
