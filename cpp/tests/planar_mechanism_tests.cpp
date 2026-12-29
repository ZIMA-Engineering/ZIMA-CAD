#include <zima/mechanisms/planar_mechanism.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>

using namespace zima::mechanisms;
namespace {
constexpr double pi=std::numbers::pi;
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
void near(double a,double b,double tolerance,const char* message){
    if(!std::isfinite(a)||std::abs(a-b)>tolerance){std::cerr.precision(17);std::cerr<<message<<": actual="<<a<<", expected="<<b<<", difference="<<a-b<<'\n';throw std::runtime_error(message);}
}
Point2 world(const PlanarPose& p,Point2 q) {
    return {p.origin[0]+std::cos(p.angle)*q[0]-std::sin(p.angle)*q[1],
            p.origin[1]+std::sin(p.angle)*q[0]+std::cos(p.angle)*q[1]};
}
double distance(Point2 a,Point2 b){return std::hypot(a[0]-b[0],a[1]-b[1]);}
void throws(const auto& action,const char* message) {
    try {action();}catch(const std::invalid_argument&){return;}throw std::runtime_error(message);
}

// Test-only analytic oracle. The production solver contains no four-bar formula.
Point2 intersection(Point2 a,double b,Point2 d,double c,int branch) {
    const double dx=d[0]-a[0],dy=d[1]-a[1],r=std::hypot(dx,dy);
    const double u=(b*b-c*c+r*r)/(2*r),h2=b*b-u*u;
    require(h2>0,"Fixture is not a two-branch four-bar");
    const double h=branch*std::sqrt(h2);
    return {a[0]+(u*dx-h*dy)/r,a[1]+(u*dy+h*dx)/r};
}

PlanarDefinition four_bar(int branch,double scale=1,double rotation=0,Point2 offset={}) {
    const double theta=.7,ground=80*scale,crank=20*scale,coupler=70*scale,rocker=60*scale;
    const Point2 a{crank*std::cos(theta),crank*std::sin(theta)},d{ground,0};
    const auto b=intersection(a,coupler,d,rocker,branch);
    const PlanarPose frame{offset,rotation};
    PlanarDefinition result;
    result.length_scale=100*scale;
    result.bodies={{"ground",{offset,rotation},true},
        {"crank",{offset,rotation+theta},false},
        {"coupler",{world(frame,a),rotation+std::atan2(b[1]-a[1],b[0]-a[0])},false},
        {"rocker",{world(frame,d),rotation+std::atan2(b[1]-d[1],b[0]-d[0])},false}};
    result.joints={{"O",JointKind::Revolute,{0,{0,0}},{1,{0,0}}},
        {"A",JointKind::Revolute,{1,{crank,0}},{2,{0,0}}},
        {"B",JointKind::Revolute,{2,{coupler,0}},{3,{rocker,0}}},
        {"D",JointKind::Revolute,{0,{ground,0}},{3,{0,0}}}};
    result.branches={{{1,{crank,0}},{0,{ground,0}},{2,{coupler,0}}}};
    return result;
}

double check_four_bar(const PlanarMechanism& m,int branch,double scale,double rotation,Point2 offset) {
    const auto& p=m.poses();const auto input=m.input();
    const double crank=20*scale,coupler=70*scale,rocker=60*scale;
    const Point2 a{crank*std::cos(input),crank*std::sin(input)},d{80*scale,0};
    const auto b=intersection(a,coupler,d,rocker,branch);const PlanarPose frame{offset,rotation};
    const auto actual_a=world(p[1],{crank,0}),actual_b=world(p[2],{coupler,0});
    const double error=std::max({distance(actual_a,world(frame,a)),distance(actual_b,world(frame,b)),
        distance(actual_a,p[2].origin),distance(actual_b,world(p[3],{rocker,0})),
        distance(p[3].origin,world(frame,d)),std::abs(distance(actual_a,actual_b)-coupler),
        std::abs(distance(p[3].origin,actual_b)-rocker)});
    require(error<=2e-8,"Four-bar violates independent point/length oracle");
    require(p[0]==m.definition().bodies[0].construction,"Ground moved");
    near(p[1].angle-p[0].angle,input,1e-10,"Input lost its winding count");
    return error;
}

void primitives() {
    {
        // A crank pin is guided on a horizontal slot. A prismatic joint
        // alone would incorrectly prevent the connecting rod from rotating.
        PlanarDefinition d;
        d.bodies={{"base",{},true},{"crank",{},false},{"rod",{{1.,0.},0.},false}};
        d.joints={{"drive",JointKind::Revolute,{0,{}},{1,{}}},
                  {"pin",JointKind::Revolute,{1,{1.,0.}},{2,{}}}};
        d.contacts.push_back({{0,{3.,0.}},{2,{2.,0.}},{{0.,1.}},
            [](Point2 delta){return delta[0]>=-.2;}});
        PlanarMechanism slot(std::move(d));
        require(slot.move_to(.3).valid(),"Guided rod cannot rotate");
        const auto pin=slot.poses()[2].point({2.,0.});
        near(pin[1],0.,1.e-8,"Pin left the slot axis");
        near(pin[0],std::cos(.3)+std::sqrt(4.-std::pow(std::sin(.3),2)),1.e-8,"Wrong contact branch");
        const auto accepted=slot.poses();
        require(slot.move_to(.7).status==MotionStatus::LimitReached&&slot.poses()==accepted,"Slot limit published a failed pose");
        require(slot.move_to(0.).valid(),"Slot could not back away from its limit");
    }
    PlanarDefinition d;d.bodies={{"ground",{{12,-30},.8},true},{"lever",{{12,-30},1.1},false}};
    d.joints={{"pivot",JointKind::Revolute,{0,{}},{1,{}}}};
    PlanarMechanism lever(d);
    for(double input:{.4,6*pi,-4*pi,0.}) {
        require(lever.move_to(input).valid(),"Revolute motion failed");
        near(lever.poses()[1].angle,.8+input,1e-10,"Revolute angle mismatch");
        near(distance(lever.poses()[1].origin,d.bodies[0].construction.origin),0,1e-9,"Revolute pivot moved");
    }
    d.bodies[1].construction.angle=.8;
    d.joints[0].kind=JointKind::Prismatic;d.joints[0].axis={3,4};d.joints[0].lower=-50;d.joints[0].upper=150;
    PlanarMechanism slider(d);
    for(double input:{100.,-40.,150.,-50.,0.}) {
        require(slider.move_to(input).valid(),"Prismatic motion failed");
        const auto expected=world(d.bodies[0].construction,{.6*input,.8*input});
        near(distance(slider.poses()[1].origin,expected),0,1e-8,"Slider failed exact rotated axis");
        near(slider.poses()[1].angle,.8,1e-10,"Slider rotated");
    }
    auto before=slider.poses();const auto old_input=slider.input();
    require(slider.move_to(151).status==MotionStatus::LimitReached,"Slider limit not enforced");
    require(slider.poses()==before&&slider.input()==old_input,"Rejected motion changed state");
    require(slider.move_to(std::numeric_limits<double>::quiet_NaN()).status==MotionStatus::InvalidInput,"NaN accepted");
    require(slider.move_to(std::numeric_limits<double>::infinity()).status==MotionStatus::InvalidInput,"Infinity accepted");
    PlanarMechanism free_lever({{{"g",{},true},{"b",{},false}},{{"j",JointKind::Revolute,{0,{}},{1,{}}}}});
    require(free_lever.move_to(1e100).status==MotionStatus::InputTooLarge,"Unbounded continuation work accepted");
    require(free_lever.poses()[1]==PlanarPose{},"Invalid input moved lever");
}

void four_bar_matrix() {
    double worst=0.;std::size_t cases=0,poses=0;
    for(int branch:{-1,1})for(double scale:{.01,1.,100.})for(double rotation:{0.,.9}) {
        const Point2 offset{130.5,-81.25};auto d=four_bar(branch,scale,rotation,offset);
        PlanarMechanism mechanism(d);++cases;
        for(int i=0;i<=720;++i) {
            const double angle=.7+4*pi*i/720;
            require(mechanism.move_to(angle).valid(),"Forward four-bar continuation failed");
            worst=std::max(worst,check_four_bar(mechanism,branch,scale,rotation,offset));++poses;
        }
        for(int i=719;i>=0;--i) {
            const double angle=.7+4*pi*i/720;
            require(mechanism.move_to(angle).valid(),"Reverse four-bar continuation failed");
            worst=std::max(worst,check_four_bar(mechanism,branch,scale,rotation,offset));++poses;
        }
        mechanism.reset();
        for(std::size_t i=0;i<d.bodies.size();++i)require(mechanism.poses()[i]==d.bodies[i].construction,"Reset altered construction");
        const auto unchanged=mechanism.move_to(mechanism.input());
        require(unchanged.valid()&&unchanged.iterations==0&&unchanged.steps==0,"Unchanged input recalculated");
    }
    std::cout<<"Four-bar: "<<cases<<" branch/scale/rotation cases, "<<poses<<" forward/reverse poses, max oracle error "<<worst<<" mm\n";
}

void slider_crank() {
    for(int branch:{-1,1}) {
        constexpr double r=25,l=100,e=12;const double theta=.5;
        const Point2 a{r*std::cos(theta),r*std::sin(theta)};
        const double x=a[0]+branch*std::sqrt(l*l-(e-a[1])*(e-a[1]));
        PlanarDefinition d;d.bodies={{"ground",{},true},{"crank",{{},theta},false},
            {"rod",{a,std::atan2(e-a[1],x-a[0])},false},{"slider",{{x,e},0},false}};
        d.joints={{"O",JointKind::Revolute,{0,{}},{1,{}}},
            {"A",JointKind::Revolute,{1,{r,0}},{2,{}}},
            {"B",JointKind::Revolute,{2,{l,0}},{3,{}}},
            {"rail",JointKind::Prismatic,{0,{0,e}},{3,{}}}};
        PlanarMechanism m(d);
        for(int i=0;i<=720;++i) {
            const double input=theta+4*pi*i/720;
            require(m.move_to(input).valid(),"Slider-crank did not pass dead center");
            const double ay=r*std::sin(input),ax=r*std::cos(input);
            const double expected=ax+branch*std::sqrt(l*l-(e-ay)*(e-ay));
            near(m.poses()[3].origin[0],expected,1e-8,"Slider-crank oracle mismatch");
            near(m.poses()[3].origin[1],e,1e-8,"Slider left rail");
            near(distance(world(m.poses()[1],{r,0}),m.poses()[3].origin),l,1e-8,"Rod length changed");
        }
    }
    std::cout<<"Shared revolute/prismatic equations: two offset slider-crank branches and complete turns passed\n";
}

void rejection_and_redundancy() {
    auto d=four_bar(1);d.bodies[2].construction.origin[0]+=1;
    throws([&]{PlanarMechanism invalid(d);},"Inconsistent construction accepted");
    d=four_bar(1);d.bodies[2].id=d.bodies[1].id;
    throws([&]{PlanarMechanism invalid(d);},"Duplicate identity accepted");
    d=four_bar(1);d.bodies.push_back({"unconnected",{},false});
    throws([&]{PlanarMechanism invalid(d);},"Unconnected body accepted");
    d=four_bar(1);d.joints.pop_back();
    throws([&]{PlanarMechanism invalid(d);},"Underconstrained mechanism accepted");
    d=four_bar(1);d.joints[0].second.body=900;
    throws([&]{PlanarMechanism invalid(d);},"Invalid body address accepted");
    d=four_bar(1);d.branches[0].third=d.branches[0].second;
    throws([&]{PlanarMechanism invalid(d);},"Merged branch accepted as initial state");
    d=four_bar(1);auto redundant=d.joints.back();redundant.id="duplicate geometric constraint";d.joints.push_back(redundant);
    PlanarMechanism consistent(d);require(consistent.move_to(1.).valid(),"Consistent redundant equation rejected");
    check_four_bar(consistent,1,1,0,{});
    d=four_bar(1);PlanarMechanism reference(d);require(reference.move_to(1.).valid(),"Passive-limit reference failed");
    const double next=reference.coordinate(3),initial=d.bodies[3].construction.angle;
    if(next>initial)d.joints[3].upper=(next+initial)/2;else d.joints[3].lower=(next+initial)/2;
    PlanarMechanism limited(d);const auto before=limited.poses();
    require(limited.move_to(1.).status==MotionStatus::LimitReached,"Passive joint limit ignored");
    require(limited.poses()==before,"Partial path leaked after passive limit");

    // Non-Grashof four-bar: initially closed; the opposite crank direction is
    // impossible. No-convergence is deliberately not labelled proof of impossibility.
    d=four_bar(1);const double a=50,b=40,c=35,g=80,theta=.4;
    const Point2 pivot{a*std::cos(theta),a*std::sin(theta)};
    const auto end=intersection(pivot,b,{g,0},c,1);
    d.bodies[1].construction.angle=theta;d.bodies[2].construction={pivot,std::atan2(end[1]-pivot[1],end[0]-pivot[0])};
    d.bodies[3].construction={{g,0},std::atan2(end[1],end[0]-g)};
    d.joints[1].first.local={a,0};d.joints[2].first.local={b,0};d.joints[2].second.local={c,0};
    d.branches={{{1,{a,0}},{0,{g,0}},{2,{b,0}}}};
    PlanarMechanism bounded(d);const auto old=bounded.poses();const auto value=bounded.input();
    require(!bounded.move_to(pi).valid(),"Unreachable loop accepted");
    require(bounded.poses()==old&&bounded.input()==value,"Failure changed previous valid pose");
    require(bounded.move_to(.45).valid(),"Valid motion after failure did not recover");
    std::cout<<"Invalid definitions, rank, redundant equations, passive limits and atomic failure/recovery passed\n";
}

void moving_slider_frame() {
    // A rotating slotted lever, an offset slider anchor and a rod to a second
    // grounded pivot. This exercises the moving prismatic axis derivative.
    for(int branch:{-1,1}) {
        const auto slider_point=[&](double angle) {
            const double transverse=7+80*std::sin(angle);
            const double along=80*std::cos(angle)+branch*std::sqrt(40*40-transverse*transverse);
            return world({{},angle},{along,7});
        };
        const double initial=.2;const auto point=slider_point(initial);
        const Point2 local{5,-2},anchor_shift=world({{},initial+.3},local);
        PlanarDefinition d;d.bodies={{"ground",{},true},{"slotted lever",{{},initial},false},
            {"rod",{{80,0},std::atan2(point[1],point[0]-80)},false},
            {"slider",{{point[0]-anchor_shift[0],point[1]-anchor_shift[1]},initial+.3},false}};
        d.joints={{"O",JointKind::Revolute,{0,{}},{1,{}}},
            {"D",JointKind::Revolute,{0,{80,0}},{2,{}}},
            {"B",JointKind::Revolute,{2,{40,0}},{3,local}},
            {"rail",JointKind::Prismatic,{1,{0,7}},{3,local},{2,0},.3}};
        // Reverse a revolute support pair and reorder rows independently of body
        // and drive identity. Physical equations and resulting poses stay equal.
        std::swap(d.joints[1].first,d.joints[1].second);
        std::swap(d.joints[0],d.joints[2]);d.driven_joint=2;
        PlanarMechanism m(d);
        for(int i=0;i<=600;++i) {
            const double angle=i<=300?-.2+i*.55/300:.35-(i-300)*.55/300;
            require(m.move_to(angle).valid(),"Moving slider frame failed");
            near(distance(world(m.poses()[3],local),slider_point(angle)),0,1e-8,"Moving-axis oracle mismatch");
            near(m.poses()[3].angle-m.poses()[1].angle,.3,1e-10,"Slider relative orientation changed");
            near(distance(world(m.poses()[3],local),{80,0}),40,1e-8,"Moving-frame rod changed length");
        }
    }
    std::cout<<"Moving prismatic frame: offset anchors, relative orientation, reversed support order and both branches passed\n";
}

void benchmark() {
    PlanarMechanism m(four_bar(1));std::vector<double> micros;micros.reserve(2000);
    for(int i=1;i<=2000;++i) {
        const auto start=std::chrono::steady_clock::now();const auto result=m.move_to(.7+i*.01);
        const auto end=std::chrono::steady_clock::now();require(result.valid(),"Benchmark motion failed");
        micros.push_back(std::chrono::duration<double,std::micro>(end-start).count());
    }
    std::ranges::sort(micros);
    std::cout<<"Synthetic four-bar solve only (2000 warm moves): median="<<micros[1000]<<" us, p95="<<micros[1900]<<" us, max="<<micros.back()<<" us; excludes CAD preparation, rendering and GUI latency\n";
}
}

int main() {
    try {primitives();four_bar_matrix();slider_crank();moving_slider_frame();rejection_and_redundancy();benchmark();return 0;}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
