#include <zima/flow/finite_wing.hpp>
#include <zima/flow/air_properties.hpp>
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

void atmosphere() {
    const auto sea=Air::standard(0.),tropopause=Air::standard(11000.),high=Air::standard(20000.);
    near(sea.density(),1.225,1.e-12);
    near(sea.sound_speed(),340.294,.001);
    near(sea.viscosity(),1.7894e-5,1.e-9);
    near(sea.dynamic_pressure(20.),245.,1.e-10);
    near(sea.reynolds(20.,1.),1369200.,100.);
    near(sea.stagnation_C(20.),15.1991,.0001);
    near(sea.static_C(20.,20.),15.,1.e-10);
    near(sea.static_C(20.,30.),14.7512,.0001);
    near(tropopause.temperature_K,216.65,1.e-10);
    near(high.temperature_K,tropopause.temperature_K,1.e-10);
    near(tropopause.pressure_Pa,22632.06,.02);
    near(high.pressure_Pa,5474.89,.02);
    near(Air::standard(11000.+1.e-6).pressure_Pa,tropopause.pressure_Pa,1.e-5);
    near(Air::measured(15.,50662.5).density(),.6125,1.e-12);
    check(Air::measured(-15.,101325.).density()>sea.density(),"Cold air density");
    check(!sea.low_speed(101.)&&sea.low_speed(-95.)&&!high.low_speed(95.),"Local Mach check");
    rejects([]{Air::standard(-1.);});
    rejects([]{Air::standard(20001.);});
    rejects([]{Air::measured(-273.15,101325.);});
    rejects([]{Air::measured(20.,0.);});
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

void finite_wing(const PanelFlow& section) {
    constexpr double b=8.,rho=1.225,speed=20.,q=.5*rho*speed*speed;
    const FiniteWing flat(section,b,Planform::Rectangular,5.);
    const FiniteWing opposite(section,b,Planform::Rectangular,-5.);
    const FiniteWing neutral(section,b,Planform::Rectangular,0.);
    const FiniteWing refined(section,b,Planform::Rectangular,5.,48);
    const FiniteWing oval(section,b,Planform::Elliptic,5.);
    const double a0=section.solve(5.).circulation_cl/std::sin(5.*pi/180.);
    const double ar=b*b/oval.area_m2();
    const double exact=a0*(5.*pi/180.)/(1.+a0/(pi*ar));
    near(oval.lift_coefficient(),exact,1.e-9);
    const auto slices=oval.slices(section,128);
    const auto local=section.solve(5.-exact/(pi*ar)*180./pi);
    for(const auto& slice:slices) {
        near(slice.induced_deg,exact/(pi*ar)*180./pi,1.e-8);
        for(std::size_t j=0;j<local.tangential.size();++j)
            near(slice.tangential.at(j),local.tangential[j],1.e-8);
    }
    const auto rect=flat.slices(section,128);
    near(rect.front().eta,-1.,1.e-12);near(rect.back().eta,1.,1.e-12);
    near(rect[64].eta,0.,1.e-12);
    check(rect[64].induced_deg<rect.front().induced_deg,"Increasing downwash");
    near(rect[33].induced_deg,rect[95].induced_deg,1.e-10);
    rejects([&]{(void)flat.slices(section,0);});
    near(oval.induced_drag_coefficient(),exact*exact/(pi*ar),1.e-10);
    near(oval.at(2.,rho,speed).lift_per_m_N,oval.at(0.,rho,speed).lift_per_m_N*std::sqrt(.75),1.e-9);
    near(oval.at(4.,rho,speed).induced_angle_rad,exact/(pi*ar),1.e-9);
    near(flat.lift_coefficient(),-opposite.lift_coefficient(),1.e-9);
    near(flat.induced_drag_coefficient(),opposite.induced_drag_coefficient(),1.e-10);
    near(neutral.lift_coefficient(),0.,1.e-9);
    near(flat.lift_coefficient(),refined.lift_coefficient(),1.e-5);
    near(flat.induced_drag_coefficient(),refined.induced_drag_coefficient(),1.e-6);
    near(flat.at(-4.,rho,speed).lift_per_m_N,0.,1.e-12);
    near(flat.at(4.,rho,speed).lift_per_m_N,0.,1.e-12);
    near(flat.at(2.,rho,speed).lift_per_m_N,flat.at(-2.,rho,speed).lift_per_m_N,1.e-12);
    near(flat.at(1.,rho,speed/2).lift_per_m_N,.25*flat.at(1.,rho,speed).lift_per_m_N,1.e-12);
    check(flat.lift_coefficient()>0.&&flat.lift_coefficient()<section.solve(5.).cl&&
          flat.induced_drag_coefficient()>0.,"Finite span correction");
    double lift=0.,drag=0.;
    for(unsigned i=0;i<512;++i) {
        const double theta=pi*(i+.5)/512.;
        const auto station=flat.at(.5*b*std::cos(theta),rho,speed);
        const double dl=station.lift_per_m_N*.5*b*std::sin(theta)*pi/512.;
        lift+=dl;
        drag+=dl*station.induced_angle_rad;
    }
    near(lift,q*flat.area_m2()*flat.lift_coefficient(),1.e-9);
    near(drag,q*flat.area_m2()*flat.induced_drag_coefficient(),1.e-9);
    std::cout<<"NACA 0012, 8 m wing: lift "<<lift<<" N, induced drag "<<drag<<" N, CL "<<flat.lift_coefficient()<<'\n';
    for(double z:{0.,1.,2.,3.,3.5,3.9,4.})
        std::cout<<"Span station "<<z<<" m: "<<flat.at(z,rho,speed).lift_per_m_N<<" N/m\n";
    rejects([&]{(void)flat.at(4.01,rho,speed);});
    rejects([&]{(void)flat.at(0.,rho,0.);});
    rejects([&]{FiniteWing invalid(section,0.,Planform::Rectangular,0.);});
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
    finite_wing(flow);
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
    atmosphere();
    exercise();
    reference();
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';return 1;
}
