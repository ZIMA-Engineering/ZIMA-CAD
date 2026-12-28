#include <zima/mechanisms/flexibility.hpp>
#include <zima/mechanisms/hose.hpp>
#include <zima/mechanisms/leaf_deflection.hpp>
#include <zima/mechanisms/coil_section_field.hpp>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <new>
#include <numbers>
#include <stdexcept>

namespace {std::atomic<std::size_t> allocations{};}
void* operator new(std::size_t n){++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{std::free(p);}
void operator delete[](void* p)noexcept{std::free(p);}
void operator delete(void* p,std::size_t)noexcept{std::free(p);}
void operator delete[](void* p,std::size_t)noexcept{std::free(p);}

using namespace zima::mechanisms;
using zima::kernel::Vec3;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
Vec3 sub(Vec3 a,Vec3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
double dot(Vec3 a,Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
void near(Vec3 a,Vec3 b,double t,const char* message){const auto d=sub(a,b);check(std::hypot(d.x,d.y,d.z)<t,message);}
void rejects(const auto& action){try{action();}catch(const std::invalid_argument&){return;}throw std::runtime_error("Invalid flexibility accepted");}
void verify(FlexibilityKind kind,bool tilted) {
    FlexibilityDefinition d;d.kind=kind;d.length=100;d.lower=kind==FlexibilityKind::HelicalSpring?-80:-90;d.upper=kind==FlexibilityKind::HelicalSpring?150:90;
    if(tilted)d.frame={zima::kernel::inertia_frame({23,-38,61}),{134,-82,57}};
    std::vector<FlexibilitySample> source;
    const auto sample=[&](Vec3 p,FlexibilityRole role,Vec3 n=Vec3{0,1,0}) {
        source.push_back({d.frame.point(p),d.frame.direction(n),role});
    };
    sample({0,0,0},FlexibilityRole::Fixed);sample({100,0,0},FlexibilityRole::Moving);
    sample({110,3,7},FlexibilityRole::Moving);sample({-12,9,4},FlexibilityRole::Fixed);
    // Both interfaces occur twice with independently assigned roles, as do
    // split/seam vertices in a final trimmed body packet.
    sample({0,0,0},FlexibilityRole::Deforming);sample({100,0,0},FlexibilityRole::Deforming);
    for(int i=0;i<=100;++i)sample({double(i),0,0},FlexibilityRole::Deforming);
    sample({40,2,3},FlexibilityRole::Deforming,{.6,.8,0});
    // Tangent-plane differences independently check inverse-transpose normals.
    sample({40+.8e-4,2-.6e-4,3},FlexibilityRole::Deforming);
    sample({40,2,3+1e-4},FlexibilityRole::Deforming);
    PreparedFlexibility first(d,source),second(d,source);
    for(double value:{.00000001,-.00000001,30.,-30.,*d.upper,*d.lower,0.,20.,-20.}) {
        const auto count=allocations.load();const auto result=first.move_to(value);
        check(result.valid&&result.coordinate==value&&!result.at_limit,"Valid flexibility motion rejected");
        check(allocations.load()==count,"Flexibility allocated during an input frame");
        const auto& out=first.samples();
        check(out[0].point==source[0].point&&out[3].point==source[3].point,"Fixed region changed");
        near(out[0].point,out[4].point,1e-10,"Fixed interface cracked");
        near(out[1].point,out[5].point,1e-10,"Moving interface cracked");
        near(out[1].point,first.moving_attachment().translation,1e-10,"Control attachment detached");
        const auto moving_offset=first.moving_attachment().inverse_direction(sub(out[2].point,out[1].point));
        near(moving_offset,{10,3,7},1e-10,"Moving end deformed instead of moving rigidly");
        const auto p=d.frame.inverse_point(out[56].point);
        if(kind==FlexibilityKind::HelicalSpring)near(p,{50*(1+value/100),0,0},1e-9,"Coil midpoint displacement is not proportional");
        else if(std::abs(value)>1e-5) {
            // Every neutral-line sample lies on the independently derived
            // circle; repeated chord lengths converge to the nominal arc.
            const double radius=100/(value*std::numbers::pi/180.);double length=0;
            for(std::size_t i=6;i<=106;++i) {
                const auto q=d.frame.inverse_point(out[i].point);
                check(std::abs(std::hypot(q.x,q.y-radius)-std::abs(radius))<1e-9,"Leaf neutral line violates circular geometry");
                if(i>6){const auto delta=sub(out[i].point,out[i-1].point);length+=std::hypot(delta.x,delta.y,delta.z);}
            }
            check(std::abs(length-100)<.002,"Leaf neutral-line arc length changed");
        }
        const auto n=out[107].normal;
        check(std::abs(std::hypot(n.x,n.y,n.z)-1)<1e-12,"Deformed normal is not unit length");
        check(std::abs(dot(n,sub(out[108].point,out[107].point)))<2e-10&&
            std::abs(dot(n,sub(out[109].point,out[107].point)))<2e-10,"Deformed normal is not perpendicular to the surface");
        check(second.coordinate()==0&&second.samples()[56].point==source[56].point,"One occurrence changed another occurrence");
    }
    check(first.move_to(1e6).at_limit&&first.coordinate()==*d.upper,"Upper flexibility stop was bypassed");
    check(first.move_to(-1e6).at_limit&&first.coordinate()==*d.lower,"Lower flexibility stop was bypassed");
    const auto last=first.samples()[56].point;const auto coordinate=first.coordinate();
    check(!first.move_to(std::numeric_limits<double>::quiet_NaN()).valid&&first.coordinate()==coordinate&&first.samples()[56].point==last,
        "Rejected flexibility input changed the accepted display");
    first.reset();
    for(std::size_t i=0;i<source.size();++i)check(first.samples()[i].point==source[i].point&&first.samples()[i].normal==source[i].normal,
        "Reset did not recover exact source samples");
    auto invalid=d;invalid.length=0;rejects([&]{PreparedFlexibility x(invalid,source);});
    invalid=d;invalid.lower=1;rejects([&]{PreparedFlexibility x(invalid,source);});
    invalid=d;invalid.frame.rotation[0]=2;rejects([&]{PreparedFlexibility x(invalid,source);});
    if(kind==FlexibilityKind::HelicalSpring){invalid=d;invalid.lower=-100;rejects([&]{PreparedFlexibility x(invalid,source);});}
    else {
        invalid=d;invalid.upper=3600;rejects([&]{PreparedFlexibility x(invalid,source);});
        invalid=d;invalid.lower.reset();invalid.upper.reset();PreparedFlexibility folding(invalid,source);
        check(!folding.move_to(3600).valid&&folding.coordinate()==0,"Leaf accepted a locally folded fibre");
    }
}
}
#include "coil_section_field_tests.inc"
void moving_hose_ends() {
    using Frame=zima::kernel::RigidTransform;
    auto path=std::make_shared<HosePath>();
    path->spans={{"route",{0,0,0},{100,0,0}}};
    FlexibilityDefinition d;d.kind=FlexibilityKind::Hose;d.length=100;d.upper=0;d.hose=path;
    std::vector<FlexibilitySample> points;
    for(int k=0;k<=2000;++k)for(int j=0;j<4;++j)points.push_back({{k*.05,double(j),0},{1,0,0}});
    PreparedFlexibility cable(d,points);
    const auto at=[](Vec3 angles,Vec3 p,Vec3 q) {
        Frame f{zima::kernel::inertia_frame(angles)};
        f.translation=sub(q,f.direction(p));return f;
    };
    const auto verify=[&](Frame a,Frame b) {
        const auto count=allocations.load();
        check(cable.move_ends(a,b).valid,"Feasible pair of moving ends rejected");
        check(allocations.load()==count,"Spatial hose allocated in a frame");
        const auto& samples=cable.samples();
        double total=0;
        for(std::size_t i=0;i<samples.size();i+=4) {
            if(i) {
                const auto dx=sub(samples[i].point,samples[i-4].point);
                total+=std::sqrt(dot(dx,dx));
            }
            const auto across=sub(samples[i+3].point,samples[i].point);
            check(std::abs(dot(across,across)-9)<1e-8&&std::abs(dot(across,samples[i].normal))<1e-8,
                "Ribbon width or tangent changed");
            if(i&&i+4<samples.size())continue;
            const auto& transform=i?b:a;
            for(int j=0;j<4;++j) {
                near(samples[i+j].point,transform.point(points[i+j].point),1e-8,"Fitting rotated about the wrong origin");
                near(samples[i+j].normal,transform.direction(points[i+j].normal),1e-8,"Fitting lost orientation");
            }
        }
        check(std::abs(total-100)<d.linear_tolerance,"Changing both fittings changed material length");
        near(cable.moving_attachment().translation,b.point({100,0,0}),1e-8,"Wrong attachment point");
    };
    const Frame rigid{zima::kernel::inertia_frame({0,0,180}),{37,-15,2}};
    verify(rigid,rigid);
    near(cable.samples()[4003].point,rigid.point({50,3,0}),1e-9,"Common half turn distorted cable");
    verify({},at({90,0,0},{100,0,0},{100,0,0}));
    near(cable.samples()[4003].point,{50,std::sqrt(4.5),std::sqrt(4.5)},1e-8,"Axial roll not distributed along cable");
    HoseRoll twist{};
    for(int degrees:{90,179,181,270,360,450,360,270,180,90,0}) {
        auto roll=at({double(degrees),0,0},{100,0,0},{100,0,0});
        if(degrees%360==0)roll={};
        check(cable.move_ends({},roll,&twist).valid,"Full turn rejected");
        const auto half=degrees*std::numbers::pi/360;
        near(cable.samples()[4003].point,{50,3*std::cos(half),3*std::sin(half)},1e-8,"Cable flipped across a half turn");
        const auto accepted=twist;
        check(!cable.move_ends({},at({},{100,0,0},{101,0,0}),&twist).valid&&twist==accepted,"Rejected pose changed turn count");
    }
    verify(at({12,-7,4},{},{4,3,-7}),at({-20,14,9},{100,0,0},{89,-12,6}));
    const auto last=cable.samples()[4003].point;
    check(!cable.move_ends({},at({},{100,0,0},{99,15,0})).valid,"Overlength accepted");
    check(!cable.move_ends({},at({0,10,0},{100,0,0},{100,0,0})).valid,"Taut tangent changed");
    check(cable.samples()[4003].point==last,"Rejected candidate changed the display");
    verify({},{});
    path=std::make_shared<HosePath>(*path);path->radius=80;d.hose=path;
    PreparedFlexibility restricted(d,points);
    check(!restricted.move_ends({},at({},{100,0,0},{80,0,0})).valid,"Spatial bending radius ignored");

    // Neither end may borrow length from the other through a clamp.
    path=std::make_shared<HosePath>();d.hose=path;d.length=50;d.frame.translation={50,0,0};
    path->spans={{"first",{0,0,0},{50,0,0}},{"last",{50,0,0},{100,0,0}}};
    for(bool pinned:{false,true}) {
        path->lock_first_grip=path->lock_start=pinned;
        PreparedFlexibility grips(d,points);
        check(grips.move_ends(at({},{},{5,3,1}),at({},{100,0,0},{92,-1,2})).valid,"Independent grip motion failed");
        near(grips.samples()[4000].point,{50,0,0},1e-8,"Middle grip translated");
        check((grips.samples()[4000].normal.x>1-1e-9)==pinned,"Middle grip tangent override");
        for(int base:{0,4000}) {
            double length=0;
            for(int i=base+4;i<=base+4000;i+=4) {
                const auto dx=sub(grips.samples()[i].point,grips.samples()[i-4].point);
                length+=std::sqrt(dot(dx,dx));
            }
            check(std::abs(length-50)<d.linear_tolerance,"Material slid through a grip");
        }
        check(!grips.move_ends(at({},{},{-1,0,0}),at({},{100,0,0},{85,0,0})).valid,"Borrowed length across a grip");
    }
}
void hose_equations() {
    using Segment=zima::kernel::Sweep3DRequest::PathSegment;
    // Material stations on four parallel strands, including clamped ends.
    for(const bool locked:{false,true}) {
        auto path=std::make_shared<HosePath>();
        path->spans={{"first",{-50,0,0},{0,0,0}},{"last",{0,0,0},{100,0,0}}};
        path->lock_start=path->lock_end=locked;
        FlexibilityDefinition d;d.kind=FlexibilityKind::Hose;d.length=100;d.upper=0;d.hose=path;
        std::vector<FlexibilitySample> points;
        for(int i=-1000;i<=2000;++i)for(int j=0;j<4;++j)points.push_back({{i*.05,0,double(j)},{1,0,0}});
        PreparedFlexibility cable(d,points);
        for(double q:{-5.,-20.,-2.}) {
            check(cable.move_to(q).valid,"Bend rejected");
            const auto& samples=cable.samples();
            double summed=0;
            for(unsigned k=0;k<samples.size();k+=4) {
                if(k<=4000)near(samples[k].point,points[k].point,1e-8,"Material slid through a fixed station");
                near(sub(samples[k+3].point,samples[k].point),{0,0,3},1e-8,"Ribbon width changed");
                if(k>4000) {
                    const auto dx=sub(samples[k].point,samples[k-4].point);
                    summed+=std::sqrt(dot(dx,dx));
                }
            }
            near(samples[samples.size()-4].point,{100+q,0,0},1e-8,"End station changed");
            if(locked)near(samples.back().normal,{1,0,0},1e-8,"Tangent rotated");
            check(std::abs(summed-100)<d.linear_tolerance,"Span length equation");
        }
        check(cable.move_to(1).at_limit&&cable.coordinate()==0,"Passed taut hose stop");
    }
    // The same quadratic represented as cubic rails with and without a
    // subdivision at u=1/4. Both parameterizations must give the same pose.
    {
        Segment whole{"whole",{0,0,0},{120,0,0}};
        whole.bezier_control_points={{0,0,0},{40,20,0},{80,20,0},{120,0,0}};
        Segment split{"split",whole.start,whole.end};
        split.bezier_spans.push_back({whole.start,Vec3{10,5,0},Vec3{20,8.75,0},Vec3{30,11.25,0}});
        split.bezier_spans.push_back({Vec3{30,11.25,0},Vec3{60,18.75,0},Vec3{90,15,0},whole.end});
        auto prepare=[&](const Segment& span){
            auto path=std::make_shared<HosePath>();path->spans={span};path->radius=30;
            FlexibilityDefinition d;d.kind=FlexibilityKind::Hose;d.length=120;d.linear_tolerance=.0001;d.hose=path;
            std::vector<FlexibilitySample> samples;
            for(int i=0;i<=200;++i) {
                const double t=i/200.;
                samples.push_back({{120*t,60*t*(1-t),0},{1,0,0}});
            }
            return PreparedFlexibility(d,samples);
        };
        auto a=prepare(whole),b=prepare(split);
        for(double q:{-3.,2.,-1.}) {
            check(a.move_to(q).valid&&b.move_to(q).valid,"Subdivided hose motion");
            for(unsigned k=0;k<a.samples().size();++k) {
                near(a.samples()[k].point,b.samples()[k].point,.0001,"Artificial knot changed hose shape");
                near(a.samples()[k].normal,b.samples()[k].normal,1e-5,"Artificial knot changed hose tangent");
            }
        }
    }
    const Segment arc{"arc",{0,0,0},{100,0,0},{},Vec3{50,50,0}};
    const double slack=50*std::numbers::pi-100;
    check(std::abs(hose_span_length(arc,.001)-100-slack)<1e-8,"Arc budget");
    auto path=std::make_shared<HosePath>();path->spans={arc};path->radius=49;
    FlexibilityDefinition d;d.kind=FlexibilityKind::Hose;d.length=100;d.upper=slack;d.hose=path;
    PreparedFlexibility bent(d,{{{50,50,0},{1,0,0}}});
    check(bent.move_to(slack+1).at_limit&&bent.coordinate()==slack,"Arc stop");
    near(bent.samples()[0].point,{25*std::numbers::pi,0,0},.001,"Taut arc midpoint");
    check(!bent.move_to(-10).valid&&bent.coordinate()==slack,"Arc radius failure lost last pose");
    path=std::make_shared<HosePath>(*path);path->radius=5;d.hose=path;
    std::vector<FlexibilitySample> rail;
    for(int i=0;i<=600;++i) {
        const auto angle=std::numbers::pi*i/600;
        rail.push_back({{50-50*std::cos(angle),50*std::sin(angle),0},{std::sin(angle),std::cos(angle),0}});
    }
    PreparedFlexibility moving(d,rail);
    const zima::kernel::RigidTransform a{zima::kernel::inertia_frame({-6,1,3}),{3,5,7}};
    const zima::kernel::RigidTransform b{zima::kernel::inertia_frame({4,2,-3}),{-3,2,0}};
    check(moving.move_ends(a,b).valid,"Arc with independent fittings rejected");
    double total=0;
    for(int i=0;i<=600;++i) {
        const auto& sample=moving.samples()[i];
        if(i) {
            const auto v=sub(sample.point,moving.samples()[i-1].point);
            total+=std::sqrt(dot(v,v));
        }
        if(i==0||i==600) {
            const auto& end=i?b:a;
            near(sample.point,end.point(rail[i].point),1e-7,"Detached arc endpoint");
            near(sample.normal,end.direction(rail[i].normal),1e-7,"Detached arc tangent");
        }
    }
    check(std::abs(total-50*std::numbers::pi)<.001,"Arc material length changed");
}
int main(){try{
    hose_equations();
    moving_hose_ends();
    {
        FlexibilityDefinition leaf;leaf.kind=FlexibilityKind::LeafSpring;leaf.length=100;
        const LeafDeflection bend(leaf);
        for(double mm:{-72.,-50.,-1.,-1e-12,0.,1e-12,1.,50.,72.}) {
            const double a=bend.angle(mm)*std::numbers::pi/180.;
            const double y=std::abs(a)<1e-7?50*a:100*(1-std::cos(a))/a;
            check(std::abs(y-mm)<=std::abs(mm)*1e-12,"Incorrect free-end displacement");
        }
        const double peak=bend.angle(100)*std::numbers::pi/180.;
        check(peak>2.33&&peak<2.34&&std::abs(std::tan(peak/2)-peak)<1e-12&&bend.angle(-100)==-bend.angle(100),
            "Linear leaf crossed its first transverse extremum");
    }
    verify_coil_section_field();
    for(auto kind:{FlexibilityKind::HelicalSpring,FlexibilityKind::LeafSpring})for(bool tilted:{false,true})verify(kind,tilted);
    {
        FlexibilityDefinition d;d.length=10;d.lower=-5;d.upper=5;
        d.frame={zima::kernel::inertia_frame({31,-17,82}),{40,7,-23}};
        std::vector<FlexibilitySample> wire;
        for(double station:{-.5,0.,10.,10.5})wire.push_back({d.frame.point({station,2,3}),d.frame.direction({0,1,0}),FlexibilityRole::Deforming});
        PreparedFlexibility coil(d,wire);
        for(double value:{-5.,5.,0.}) {
            check(coil.move_to(value).valid,"Coil end section outside centreline span rejected");
            for(std::size_t i=0;i<wire.size();++i) {
                auto expected=d.frame.inverse_point(wire[i].point);expected.x*=1+value/10;
                near(coil.samples()[i].point,d.frame.point(expected),1e-11,"Coil end section was clipped instead of mapped affinely");
            }
        }
        d.kind=FlexibilityKind::LeafSpring;rejects([&]{PreparedFlexibility leaf(d,wire);});
    }
    FlexibilityDefinition d;d.length=100;d.lower=-50;d.upper=50;
    std::vector<FlexibilitySample> samples; samples.reserve(100000);
    for(int i=0;i<100000;++i)samples.push_back({{double(i%101),double(i%13),double(i%7)},{0,1,0},FlexibilityRole::Deforming});
    PreparedFlexibility prepared(d,std::move(samples));const auto start=std::chrono::steady_clock::now();
    for(int i=0;i<120;++i)check(prepared.move_to(40*std::sin(i*.1)).valid,"Prepared spring benchmark failed");
    std::cout<<"Flexibility core: both kinds/signs, arbitrary frames, fixed/moving interfaces, normals, limits, rejection, independent occurrences, exact reset and zero frame allocations passed\n";
    std::cout<<"100000-sample axial mapping, 120 frames: mean_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/120<<" (CPU mapping only, not GUI latency)\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
