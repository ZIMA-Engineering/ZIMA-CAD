#include <zima/sketcher/equation_curve.hpp>
#include <zima/sketcher/curve_geometry.hpp>
#include <zima/document/part_document.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/document/relation_function.hpp>
#include <algorithm>
#include <chrono>
#include <iostream>
#include <numbers>
#include <cmath>

namespace zima::sketcher {
// Unchanged pre-Hermite evaluator retained by the version 37 reader.
kernel::BSplineGeometry legacy_equation_geometry(const CurveEquation&);
}

namespace equation_checks {
using namespace zima;
using Curve=kernel::BSplineGeometry;
using P=kernel::Vec3;
constexpr double pi=std::numbers::pi;
void check(bool value,const char* message) {
    if(!value)throw std::runtime_error(message);
}
double error(P a,P b){return std::hypot(a.x-b.x,a.y-b.y);}
Curve differentiate(const Curve& c) {
    Curve d;
    d.degree=c.degree-1;
    d.knots.assign(c.knots.begin()+1,c.knots.end()-1);
    for(std::size_t i=1;i<c.poles.size();++i) {
        const auto h=c.knots[i+c.degree]-c.knots[i];
        const auto f=h?c.degree/h:0;
        d.poles.push_back({f*(c.poles[i].x-c.poles[i-1].x),f*(c.poles[i].y-c.poles[i-1].y),0});
    }
    d.weights.assign(d.poles.size(),1.);
    return d;
}
double curvature(P d,P dd) {
    const auto speed=std::hypot(d.x,d.y);
    return speed<1.e-7?0:(d.x*dd.y-d.y*dd.x)/std::pow(speed,3);
}

void test() {
    struct Case {
        const char* name;
        sketcher::CurveEquation formula;
        P (*analytic)(double);
        int level=2;
    };
    const Case cases[]{
        {"circle",{"60*cos(t)","60*sin(t)","0","2*pi",""},
            [](double u){return P{60*cos(2*pi*u),60*sin(2*pi*u),0};}},
        {"ellipse",{"100*cos(t)","8*sin(t)","0","2*pi",""},
            [](double u){return P{100*cos(2*pi*u),8*sin(2*pi*u),0};}},
        {"involute",{"50*(cos(t)+t*sin(t))","50*(sin(t)-t*cos(t))","0","1.3",""},
            [](double u){auto t=1.3*u;return P{50*(cos(t)+t*sin(t)),50*(sin(t)-t*cos(t)),0};}},
        {"cycloid",{"20*(t-sin(t))","20*(1-cos(t))","0","2*pi",""},
            [](double u){auto t=2*pi*u;return P{20*(t-sin(t)),20*(1-cos(t)),0};}},
        {"wankel",{"105*cos(t)+15*cos(3*t)","105*sin(t)+15*sin(3*t)","0","2*pi",""},
            [](double u){auto t=2*pi*u;return P{105*cos(t)+15*cos(3*t),105*sin(t)+15*sin(3*t),0};}},
        {"sine",{"t","sin(t)","0","2*pi",""},[](double u){return P{2*pi*u,sin(2*pi*u),0};}},
        {"fast",{"t","sin(32*t)","0","2*pi",""},[](double u){return P{2*pi*u,sin(64*pi*u),0};}},
        {"cam",{"(42+4*cos(3*t))*cos(t)","(42+4*cos(3*t))*sin(t)","0","2*pi",""},
            [](double u){auto t=2*pi*u,r=42+4*cos(3*t);return P{r*cos(t),r*sin(t),0};}},
        {"super",{"20*cos(t)/(cos(t)^4+sin(t)^4)^0.25","10*sin(t)/(cos(t)^4+sin(t)^4)^0.25","0","2*pi",""},
            [](double u){auto t=2*pi*u,r=pow(pow(cos(t),4)+pow(sin(t),4),-.25);return P{20*r*cos(t),10*r*sin(t),0};}},
        {"corner",{"t","abs(t)","-1","1",""},[](double u){return P{2*u-1,std::abs(2*u-1),0};},0},
        {"C1",{"t","t*abs(t)","-1","1",""},[](double u){return P{2*u-1,(2*u-1)*std::abs(2*u-1),0};},1},
        {"reverse",{"t","sin(t)","8","-1",""},[](double u){return P{8-9*u,sin(8-9*u),0};}},
        {"unequal",{"t","exp(10*t)","0","1",""},[](double u){return P{u,exp(10*u),0};}},
    };
    for(const auto& item:cases)for(bool legacy:{true,false}) {
        const auto fit=legacy?sketcher::legacy_equation_geometry:sketcher::equation_geometry;
        Curve c;
        std::array<double,5> times;
        for(auto& us:times) {
            const auto time=std::chrono::steady_clock::now();
            c=fit(item.formula);
            us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-time).count();
        }
        std::sort(times.begin(),times.end());
        check(c.degree==9&&c.poles.size()<=2048,"Invalid degree or pole count");
        double maximum=0,jump=0;
        for(int i=0;i<=12007;++i) {
            const double u=i/12007.;
            maximum=std::max(maximum,error(kernel::bspline_value(c,u),item.analytic(u)));
        }
        const auto first=differentiate(c),second=differentiate(first);
        const auto join=[&](double l,double r) {
            const auto d=kernel::bspline_value(first,l),e=kernel::bspline_value(first,r);
            const auto dd=kernel::bspline_value(second,l),ee=kernel::bspline_value(second,r);
            if(!legacy) {
                check((error(d,e)<1.e-6)==(item.level>=1),"Unexpected first derivative jump");
                if(item.level>=1)check((error(dd,ee)<1.e-4)==(item.level==2),"Unexpected second derivative jump");
            }
            jump=std::max(jump,std::abs(curvature(d,dd)-curvature(e,ee)));
        };
        std::array<int,3> levels{};
        for(std::size_t i=10;i<c.knots.size()-10;) {
            auto j=i+1;
            while(c.knots[j]==c.knots[i])++j;
            const auto level=int(9-(j-i));
            check(level>=0&&level<=2,"Invalid knot multiplicity");
            ++levels[level];
            if(!legacy)check(level==item.level,"Wrong continuity");
            join(std::nextafter(c.knots[i],0.),std::nextafter(c.knots[i],1.));
            i=j;
        }
        if(c.poles.front()==c.poles.back())join(1,0);
        std::cout<<item.name<<(legacy?" old ":" new ")<<c.poles.size()<<" "<<levels[0]<<"/"<<levels[1]<<"/"<<levels[2]
                 <<" err "<<maximum<<" jump "<<jump<<" us "<<times[2]<<std::endl;
        if(!legacy)check(maximum<=1.e-8,"Fit is outside tolerance");
    }
    const auto nonuniform=sketcher::equation_geometry({"t","abs(t-0.27)","0","1",""});
    check(std::count(nonuniform.knots.begin(),nonuniform.knots.end(),.27)==9,"Non-dyadic corner lost");
    const auto rectified=sketcher::equation_geometry({"t","abs(sin(t))","0","2*pi",""});
    check(std::count(rectified.knots.begin(),rectified.knots.end(),.5)==9,"Trigonometric corner lost");
    const auto cusp=sketcher::equation_geometry({"t^2","t^3","-1","1",""});
    check(error(kernel::bspline_value(differentiate(cusp),.5),{})<1.e-10,"Cusp was rounded");
    const auto closed_corner=sketcher::equation_geometry({"t*(1-t)","t*t*(1-t)","0","1",""});
    const auto tangent=differentiate(closed_corner);
    check(closed_corner.poles.front()==closed_corner.poles.back()&&
        error(kernel::bspline_value(tangent,0),kernel::bspline_value(tangent,1))>1,"Closed seam was rounded");
    for(const auto* formula:{"sin(100000*t)","1/(t-0.5)","floor(5*t)","sqrt(t)"}) {
        bool rejected=false;
        try{static_cast<void>(sketcher::equation_geometry({"t",formula,"0","1",""}));}
        catch(const std::invalid_argument&){rejected=true;}
        check(rejected,"Invalid or unresolved geometry accepted");
    }
    document::RelationInputs inputs;
    inputs["t"].value.data=.5;
    document::RelationFunction fn(document::RelationProgram(
        "x = t^3 + 2*t\ny = sind(t*180)\nz = sin(atan(t))\nw = exp(t)*ln(t)"),inputs,"t",{"x","y","z","w"});
    for(double t:{.125,.75,1.,2.}) {
        std::array<document::RelationJet,4> v;
        fn.evaluate(t,v);
        const auto near=[](double a,double b){return std::abs(a-b)<1.e-11;};
        check(near(v[0].first,3*t*t+2)&&near(v[0].second,6*t)&&
              near(v[1].first,pi*cos(pi*t))&&near(v[1].second,-pi*pi*sin(pi*t))&&
              near(v[2].first,pow(1+t*t,-1.5))&&near(v[2].second,-3*t*pow(1+t*t,-2.5))&&
              near(v[3].second,exp(t)*(log(t)+2/t-1/(t*t))),"Relation derivatives changed");
    }
    auto profile=sketcher::Sketch::create_default();
    const auto circle=sketcher::set_equation(profile,{},{"10+2*cos(t)","2*sin(t)","0","2*pi",""});
    auto offset=profile;
    const auto offset_id=offset.add_offset(circle,.1,false);
    for(double radius:{1.5,2.5}) {
        const auto text=std::to_string(radius);
        sketcher::set_equation(offset,circle,{"10+"+text+"*cos(t)",text+"*sin(t)","0","2*pi",""});
        const auto contour=sketcher::sketch_curve_geometry(offset,offset_id);
        for(int i=0;i<80;++i) {
            const auto v=kernel::bspline_value(contour,i/80.);
            check(std::abs(std::abs(std::hypot(v.x-10,v.y)-radius)-.1)<1.e-5,"Offset lost equation");
        }
    }
    const auto axis=profile.add_segment(0,-5,0,5,1.e-8,true);
    profile.set_segment_centerline(axis,true);
    auto feature=document::PartDocument::create_feature_container(profile.id);
    profile.owner_container_id=feature.id;
    feature.feature.axis_segment_id=axis;
    feature.feature.sides[0].operation=document::FeatureSideOperation::Revolution;
    feature.feature.sides[0].angle_degrees=180;
    auto model=document::PartDocument::create_default();
    model.history={feature};model.sketches={profile};
    kernel::OcctKernel kernel;
    const auto revolved=kernel.evaluate_history(model.kernel_operations()).back();
    check(revolved.calculation_errors.empty()&&std::abs(revolved.volume-40*pi*pi)<.001,"Equation revolution failed");
    // A real legacy pole layout must round-trip without implicit re-fitting.
    sketcher::Sketch s;
    s.id=sketcher::Sketch::create_point(0,0).id;s.name="Housing";
    const auto& eq=cases[4].formula;
    const auto old=sketcher::legacy_equation_geometry(eq);
    auto& curve=s.bsplines.emplace_back();
    curve.id=sketcher::Sketch::create_point(0,0).id;
    curve.equation=eq;curve.closed=true;
    curve.weights=old.weights;curve.knots=old.knots;curve.degree=old.degree;
    for(std::size_t i=0;i+1<old.poles.size();++i) {
        s.points.push_back(sketcher::Sketch::create_point(old.poles[i].x,old.poles[i].y));
        curve.control_point_ids.push_back(s.points.back().id);
    }
    curve.control_point_ids.push_back(curve.control_point_ids.front());
    const auto saved=s.serialized();
    auto restored=sketcher::Sketch::from_serialized(saved);
    check(restored.serialized()==saved,"Legacy equation changed on read");
    const auto id=curve.id;
    auto changed=eq;
    changed.x="104*cos(t)+15*cos(3*t)";
    check(sketcher::set_equation(restored,id,changed)==id&&
          restored.bsplines.front().control_point_ids.front()==curve.control_point_ids.front()&&
          restored.bsplines.front().knots!=curve.knots,"Equation edit lost identity or old layout persisted");
}
}
