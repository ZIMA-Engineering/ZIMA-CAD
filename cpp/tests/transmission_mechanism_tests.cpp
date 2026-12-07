#include <zima/mechanisms/transmission_mechanism.hpp>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <new>
#include <numbers>

namespace { std::atomic<std::size_t> allocations{}; }
void* operator new(std::size_t n){++allocations;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p) noexcept {std::free(p);}
void operator delete[](void* p) noexcept {std::free(p);}
void operator delete(void* p,std::size_t) noexcept {std::free(p);}
void operator delete[](void* p,std::size_t) noexcept {std::free(p);}

using namespace zima::mechanisms;
using zima::kernel::Vec3;
using zima::kernel::RigidTransform;
namespace {
constexpr double pi=std::numbers::pi;
void require(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
void near(double actual,double expected,double tolerance,const char* msg){
    if(!std::isfinite(actual)||std::abs(actual-expected)>tolerance){std::cerr.precision(17);std::cerr<<msg<<": "<<actual<<" != "<<expected<<'\n';throw std::runtime_error(msg);}
}
Vec3 add(Vec3 a,Vec3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
Vec3 sub(Vec3 a,Vec3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
void near(Vec3 a,Vec3 b,double t,const char* msg){near(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z),0,t,msg);}
void throws(const auto& action,const char* msg){try{action();}catch(const std::invalid_argument&){return;}throw std::runtime_error(msg);}
RigidTransform translation(Vec3 p){RigidTransform t;t.translation=p;return t;}
RigidTransform frame(bool tilted){return {zima::kernel::inertia_frame(tilted?Vec3{23,-38,61}:Vec3{}),{132.5,-81.25,44.1}};}
Vec3 turn_z(Vec3 p,Vec3 pivot,double angle){p=sub(p,pivot);const double c=std::cos(angle),s=std::sin(angle);return add(pivot,{c*p.x-s*p.y,s*p.x+c*p.y,p.z});}

TransmissionDefinition screw(int handed,int rotor_axis,int slide_axis,bool tilted,double lead=2.5) {
    const auto f=frame(tilted);TransmissionDefinition d;
    d.bodies={{"carrier",f,true},{"screw-occurrence",f*translation({6,-4,8}),false},{"nut-occurrence",f*translation({9,2,17}),false}};
    d.joints={{"bearing",JointKind::Revolute,0,1,{2,3,-7},{0,0,double(rotor_axis)},.43},
        {"guide",JointKind::Prismatic,0,2,{2,3,14},{0,0,double(slide_axis)},17.}};
    d.couplings={{"thread",TransmissionCouplingKind::Screw,0,1,lead,handed}};return d;
}

void screw_matrix() {
    std::size_t cases=0,poses=0;double worst=0;
    for(int handed:{-1,1})for(int ra:{-1,1})for(int sa:{-1,1})for(bool tilted:{false,true})for(bool linear_drive:{false,true}) {
        auto d=screw(handed,ra,sa,tilted);d.driven_joint=linear_drive?1:0;TransmissionMechanism m(d);++cases;
        const auto f=frame(tilted);const double rate=handed*ra*sa*2.5/(2*pi);
        const auto check=[&](double angle){
            const double height=rate*(angle-.43);const double input=linear_drive?17+height:angle;
            require(m.move_to(input).valid(),"Screw motion rejected");
            near(m.coordinate(0),angle,1e-10,"Unwrapped screw angle lost");
            near(m.coordinate(1),17+height,1e-10,"Screw advance does not equal lead per turn");
            require(m.poses()[0]==d.bodies[0].construction,"Ground moved");
            for(const Vec3 local: {Vec3{},Vec3{1,2,3},Vec3{-8,6,11}}) {
                const auto initial_screw=add(Vec3{6,-4,8},local);
                const auto expected_screw=f.point(turn_z(initial_screw,{2,3,-7},ra*(angle-.43)));
                const auto actual_screw=m.poses()[1].point(local);
                worst=std::max(worst,std::hypot(actual_screw.x-expected_screw.x,actual_screw.y-expected_screw.y,actual_screw.z-expected_screw.z));
                near(actual_screw,expected_screw,1e-8,"Spatial screw marker disagrees with independent axis oracle");
                near(m.poses()[2].point(local),f.point(add(add(Vec3{9,2,17},local),{0,0,sa*height})),1e-8,"Nut deviated from its straight guide");
            }
            for(Vec3 n:{Vec3{1,0,0},Vec3{0,1,0},Vec3{0,0,1}})near(m.poses()[2].direction(n),f.direction(n),1e-12,"Nut rotated in its guide");
            near(m.poses()[1].point({-4,7,-15}),f.point({2,3,-7}),1e-8,"Screw left its bearing pivot");
            near(m.poses()[1].direction({0,0,1}),f.direction({0,0,1}),1e-12,"Bearing axis changed");
            const auto prior=m.poses();const auto unchanged=m.move_to(m.input());
            require(unchanged.valid()&&unchanged.steps==0&&m.poses()==prior,"Unchanged input recalculated");++poses;
        };
        for(int i=-160;i<=160;++i)check(.43+8*pi*i/160.);
        for(int i=159;i>=-160;--i)check(.43+8*pi*i/160.);
        const auto saved=m.capture_pose();const auto before=m.poses();const auto before_input=m.input();
        check(.7);require(m.restore_pose(saved)&&m.poses()==before&&m.input()==before_input,"Cancel did not restore exact accepted state");
        TransmissionMechanism other(d);require(!other.restore_pose(saved),"Foreign checkpoint accepted");
        m.reset();for(std::size_t i=0;i<d.bodies.size();++i)require(m.poses()[i]==d.bodies[i].construction,"Reset altered construction");
    }
    std::cout<<"Screw: "<<cases<<" handedness/axis/frame/input cases, "<<poses<<" poses; max independent position error "<<worst<<" mm\n";
}

void limits_and_failures() {
    for(bool linear_drive:{false,true})for(int hand:{-1,1}) {
        auto d=screw(hand,1,1,true);d.driven_joint=linear_drive?1:0;
        d.joints[0].lower=.43-10*pi;d.joints[0].upper=.43+10*pi;
        d.joints[1].lower=7;d.joints[1].upper=27;TransmissionMechanism m(d);
        for(double turns:{-4.,4.,0.,1.,-1.}) {
            const double angle=.43+2*pi*turns,z=17+hand*2.5*turns;
            require(m.move_to(linear_drive?z:angle).valid(),"Admissible stop boundary rejected");
        }
        const auto before=m.poses();const auto value=m.input();
        for(double turns:{-4.01,4.01,-7.,7.})require(m.move_to(linear_drive?17+hand*2.5*turns:.43+2*pi*turns).status==MotionStatus::LimitReached,"Coupled coordinate limit ignored");
        require(m.move_to(std::numeric_limits<double>::quiet_NaN()).status==MotionStatus::InvalidInput,"NaN accepted");
        require(m.move_to(std::numeric_limits<double>::infinity()).status==MotionStatus::InvalidInput,"Infinity accepted");
        require(m.move_to(1e100).status==MotionStatus::InputTooLarge,"Unrepresentable motion accepted");
        require(m.poses()==before&&m.input()==value,"Rejected motion changed accepted pose");
    }
    auto d=screw(1,1,1,true);
    const auto bad=[&](const auto& change,const char* msg){auto copy=d;change(copy);throws([&]{TransmissionMechanism m(copy);},msg);};
    bad([](auto& c){c.joints[1].point.x+=.1;},"Noncoaxial screw accepted");
    bad([](auto& c){c.joints[1].direction={1,0,1};},"Tilted screw guide accepted");
    bad([](auto& c){c.couplings[0].value=0;},"Zero lead accepted");
    bad([](auto& c){c.couplings[0].value=-1;},"Negative lead accepted");
    bad([](auto& c){c.couplings[0].handedness=0;},"Missing handedness accepted");
    bad([](auto& c){c.couplings[0].kind=TransmissionCouplingKind::RotationRatio;},"Linear joint accepted as angular ratio");
    bad([](auto& c){std::swap(c.couplings[0].first,c.couplings[0].second);},"Malformed screw roles accepted");
    bad([](auto& c){c.couplings.clear();},"Free coordinate silently fixed");
    bad([](auto& c){c.bodies[1].grounded=true;},"Grounded moving body silently released");
    bad([](auto& c){c.joints[0].parent=2;c.joints[1].parent=1;},"Support loop accepted");
    bad([](auto& c){c.joints[1].child=1;},"Multiple body supports accepted");
    bad([](auto& c){c.bodies.push_back({"free",{},false});},"Disconnected free body accepted");
    bad([](auto& c){c.joints[0].direction={};},"Zero axis accepted");
    bad([](auto& c){c.joints[0].lower=1;},"Invalid construction limit accepted");
    bad([](auto& c){c.joints[0].construction_coordinate=1e100;},"Unrepresentable phase accepted");
    bad([](auto& c){c.bodies[0].construction.rotation[0]=2;},"Nonrigid construction accepted");
    bad([](auto& c){c.joints[0].id=c.joints[1].id;},"Duplicate joint identity accepted");
    bad([](auto& c){auto extra=c.couplings[0];extra.id="conflict";extra.value*=2;c.couplings.push_back(extra);},"Conflicting ratio cycle accepted");
    bad([](auto& c){c.joints[1].parent=1;},"Screw on different moving carriers accepted");
    // Separate grounded occurrences are legitimate rigid supports, even with
    // unrelated local coordinates and opposite selected axis directions.
    d.bodies.push_back({"second-support",translation({-10,23,40}),true});
    const auto old=frame(true),second=d.bodies.back().construction;
    d.joints[1].parent=3;d.joints[1].point=second.inverse_point(old.point({2,3,14}));
    d.joints[1].direction=second.inverse_direction(old.direction({0,0,1}));
    TransmissionMechanism split(d);require(split.move_to(.43+4*pi).valid(),"Separate grounded supports rejected");
    near(split.poses()[2].translation,old.point({9,2,22}),1e-8,"Separate guide frame changed screw advance");
    for(double lead:{.125,2.5,36.,254.}) {
        auto definition=screw(1,1,1,true,lead);TransmissionMechanism m(definition);
        require(m.move_to(.43+200*pi).valid(),"Multiple-turn lead motion failed");
        near(m.coordinate(1),17+lead*100,1e-8,"Lead interpreted as pitch or lost unit scaling");
        require(m.move_to(.43).valid(),"Return to construction failed");
        for(std::size_t i=0;i<definition.bodies.size();++i)require(m.poses()[i]==definition.bodies[i].construction,"Return to construction was not exact");
    }
}

void gear_train_and_carrier() {
    TransmissionDefinition d;
    d.bodies={{"base",{},true},{"carrier",translation({12,4,0}),false},
        {"wheel-a",translation({18,9,3}),false},{"wheel-b",translation({-8,20,7}),false}};
    d.joints={{"carrier-bearing",JointKind::Revolute,0,1,{5,-2,0},{0,0,1},.2},
        {"wheel-a-bearing",JointKind::Revolute,1,2,{6,5,3},{0,1,0},-.8},
        {"wheel-b-bearing",JointKind::Revolute,1,3,{-20,16,7},{0,1,0},1.7}};
    d.couplings={{"a-b",TransmissionCouplingKind::RotationRatio,1,2,-2.5},
        {"carrier-a",TransmissionCouplingKind::RotationRatio,0,1,.4},
        {"redundant-consistent",TransmissionCouplingKind::RotationRatio,2,0,-1.}};
    for(std::size_t driven:{0u,1u,2u}) {
        d.driven_joint=driven;TransmissionMechanism m(d);
        for(double delta:{-20.,.05,13.,-.7,0.}) {
            const double rates[]{1,.4,-1};const double input=d.joints[driven].construction_coordinate+rates[driven]*delta;
            require(m.move_to(input).valid(),"Connected ratio train failed");
            for(std::size_t i=0;i<3;++i)near(m.coordinate(i),d.joints[i].construction_coordinate+rates[i]*delta,1e-10,"Ratio/phase wrong");
            // Independent analytic parent/child motion of an off-axis marker.
            const auto local_y_turn=[](Vec3 p,Vec3 pivot,double a){p=sub(p,pivot);return add(pivot,{std::cos(a)*p.x+std::sin(a)*p.z,p.y,-std::sin(a)*p.x+std::cos(a)*p.z});};
            for(std::size_t body:{2u,3u}) {
                const Vec3 marker{3,5,-2};const auto initial=add(d.bodies[body].construction.translation,marker);
                const auto after_local=local_y_turn(initial,d.bodies[body].construction.translation,rates[body-1]*delta);
                near(m.poses()[body].point(marker),turn_z(after_local,{5,-2,0},delta),1e-8,"Moving carrier composition wrong");
            }
        }
    }
    // Input order is not topology order; all semantic indexes move with the rows.
    std::swap(d.joints[0],d.joints[2]);for(auto& c:d.couplings){if(c.first!=1)c.first=2-c.first;if(c.second!=1)c.second=2-c.second;}
    d.driven_joint=2;TransmissionMechanism reordered(d);require(reordered.move_to(1.2).valid(),"Reordered support graph failed");
    near(reordered.coordinate(0),.7,1e-10,"Reordered joint phase changed");
}

void performance() {
    auto d=screw(1,1,1,true);TransmissionMechanism m(d);
    constexpr int n=20000;std::vector<double> times;times.reserve(n);std::size_t allocated=0;
    for(int i=0;i<n;++i){const auto count=allocations.load();const auto start=std::chrono::steady_clock::now();
        const auto result=m.move_to(.43+12*pi*std::sin(i*.001));
        const auto end=std::chrono::steady_clock::now();allocated+=allocations.load()-count;
        require(result.valid(),"Measured screw motion failed");times.push_back(std::chrono::duration<double,std::micro>(end-start).count());}
    require(allocated==0,"Motion allocated during repeated input");std::sort(times.begin(),times.end());
    std::cout<<"Screw core only: "<<n<<" moves, allocations="<<allocated<<", p50="<<times[n/2]<<" us, p95="<<times[n*95/100]<<" us; excludes CAD preparation and GUI\n";
}
}
int main(){try{screw_matrix();limits_and_failures();gear_train_and_carrier();performance();std::cout<<"Transmission contracts passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
