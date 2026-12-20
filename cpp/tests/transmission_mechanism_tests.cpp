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
        near(*m.limits(0).lower,.43-8*pi,1e-12,"Linear stop was not mapped to the rotary input");
        near(*m.limits(0).upper,.43+8*pi,1e-12,"Linear upper stop was not mapped to the rotary input");
        near(*m.limits(1).lower,7,1e-12,"Coupled linear lower stop changed");
        near(*m.limits(1).upper,27,1e-12,"Coupled linear upper stop changed");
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
    auto bounded=d;bounded.joints[2].lower=.7;
    for(std::size_t selected:{0u,1u,2u}) {
        TransmissionMechanism m(bounded);const auto& bound=m.limits(selected);
        if(selected==2)require(bound.lower&&!bound.upper,"Negative ratio changed one-sided stop direction");
        else require(!bound.lower&&bound.upper,"Inverse ratio lost one-sided stop");
        const double stop=selected==2?*bound.lower:*bound.upper;
        require(m.move_joint(selected,stop).valid(),"Mapped one-sided stop rejected");
        near(m.coordinate(2),.7,1e-10,"Ratio group did not reach original authored stop");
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

void articulated_chain() {
    std::size_t actions=0;
    for(bool tilted:{false,true})for(double axis_sign:{-1.,1.}) {
        const auto f=frame(tilted);TransmissionDefinition d;d.independent_inputs=true;
        d.bodies={{"base",f,true},{"column",f*translation({10,0,0}),false},
            {"upper-arm",f*translation({10,30,0}),false},{"forearm",f*translation({10,30,40}),false},
            {"fixed-tool",f*translation({15,35,45}),false},{"piston",f*translation({10,30,50}),false},
            {"housing",f*translation({100,120,0}),true}};
        d.joints={{"base-axis",JointKind::Revolute,0,1,{5,0,0},{0,0,axis_sign},.3},
            {"shoulder",JointKind::Revolute,1,2,{0,25,0},{0,axis_sign,0},-.4,-1.,1.},
            {"elbow",JointKind::Revolute,2,3,{0,0,35},{axis_sign,0,0},.7,-2.,2.},
            {"rigid-tool",JointKind::Revolute,3,4,{},{0,0,1},0,{},{},true},
            {"stroke",JointKind::Prismatic,3,5,{0,0,10},{0,0,axis_sign},7,2.,14.}};
        TransmissionMechanism m(d);
        const auto turn_y=[](Vec3 p,Vec3 pivot,double a){p=sub(p,pivot);return add(pivot,{std::cos(a)*p.x+std::sin(a)*p.z,p.y,-std::sin(a)*p.x+std::cos(a)*p.z});};
        const auto turn_x=[](Vec3 p,Vec3 pivot,double a){p=sub(p,pivot);return add(pivot,{p.x,std::cos(a)*p.y-std::sin(a)*p.z,std::sin(a)*p.y+std::cos(a)*p.z});};
        const auto verify=[&] {
            require(m.poses()[0]==d.bodies[0].construction&&m.poses()[6]==d.bodies[6].construction,"Articulated chain moved a grounded body");
            for(std::size_t body=1;body<6;++body)for(Vec3 local:{Vec3{},Vec3{1,2,3},Vec3{-8,6,11}}) {
                auto p=f.inverse().point(d.bodies[body].construction.point(local));
                if(body==5)p.z+=axis_sign*(m.coordinate(4)-7);
                if(body>=3)p=turn_x(p,{10,30,35},axis_sign*(m.coordinate(2)-.7));
                if(body>=2)p=turn_y(p,{10,25,0},axis_sign*(m.coordinate(1)+.4));
                p=turn_z(p,{5,0,0},axis_sign*(m.coordinate(0)-.3));
                near(m.poses()[body].point(local),f.point(p),1e-8,"Independent articulated marker equation failed");
            }
            const auto attached=m.poses()[3].inverse()*m.poses()[4];
            const auto nominal=d.bodies[3].construction.inverse()*d.bodies[4].construction;
            near(attached.translation,nominal.translation,1e-9,"Rigidly attached tool separated");
            for(std::size_t i=0;i<9;++i)near(attached.rotation[i],nominal.rotation[i],1e-11,"Rigidly attached tool rotated");
        };
        for(int step=0;step<80;++step)for(std::size_t joint:{0u,1u,2u,4u}) {
            const std::array<double,5> before{m.coordinate(0),m.coordinate(1),m.coordinate(2),m.coordinate(3),m.coordinate(4)};
            const auto value=joint==0?.3+7*std::sin(step*.13):joint==1?std::sin(step*.11):joint==2?1.8*std::cos(step*.09):8+6*std::sin(step*.07);
            const auto allocated=allocations.load();const auto result=m.move_joint(joint,value);
            require(allocations.load()==allocated,"Articulated joint input allocated");
            require(result.valid(),"Independent articulated joint rejected");
            for(std::size_t other=0;other<5;++other)if(other!=joint)require(m.coordinate(other)==before[other],"Independent input moved another joint coordinate");
            verify();++actions;
        }
        const auto saved=m.capture_pose();const auto before=m.poses();
        require(m.move_joint(3,.1).status==MotionStatus::InvalidInput,"Fixed attachment exposed a coordinate");
        require(m.move_joint(1,1.01).status==MotionStatus::LimitReached,"Independent angle exceeded its bound");
        require(m.move_joint(4,1.99).status==MotionStatus::LimitReached,"Independent slide exceeded its bound");
        require(m.move_joint(50,0).status==MotionStatus::InvalidInput&&m.poses()==before,"Rejected independent input changed the pose");
        require(m.move_joint(0,.3).valid(),"Returning one joint to construction failed");verify();
        require(m.restore_pose(saved)&&m.poses()==before,"Articulated checkpoint was not exact");
        auto reused=m.capture_pose();const auto allocated=allocations.load();
        require(m.capture_pose(reused)&&allocations.load()==allocated,"Reusable pose checkpoint allocated");
        auto moved=std::move(reused);
        require(!m.capture_pose(reused)&&!m.restore_pose(reused)&&m.poses()==before,"Moved-from checkpoint changed or corrupted a mechanism");
        require(m.restore_pose(moved),"Moved checkpoint lost its owner");
        m.reset();for(std::size_t i=0;i<d.bodies.size();++i)require(m.poses()[i]==d.bodies[i].construction,"Articulated reset drifted");
        // A ratio group has one input, while another bearing remains independently
        // controllable. Driving either side preserves the construction phase.
        d.couplings={{"shoulder-elbow",TransmissionCouplingKind::RotationRatio,1,2,-2.}};
        TransmissionMechanism coupled(d);
        require(coupled.move_joint(2,1.3).valid(),"Independent ratio group rejected");
        near(coupled.coordinate(1),-.7,1e-12,"Independent ratio group lost its phase");
        const auto shoulder=coupled.coordinate(1),elbow=coupled.coordinate(2);
        require(coupled.move_to(2).valid()&&coupled.coordinate(1)==shoulder&&coupled.coordinate(2)==elbow,"Independent base changed coupled joint coordinates");
        const auto good=coupled.poses();require(coupled.move_joint(2,2.1).status==MotionStatus::LimitReached&&coupled.poses()==good,"Coupled independent limit was not atomic");
        d.driven_joint=3;throws([&]{TransmissionMechanism bad(d);},"Fixed attachment accepted as driver");
    }
    std::cout<<"Articulated chain: "<<actions<<" independent signed/frame actions, exact markers, fixed tool, stroke, ratio groups, limits and reset passed\n";
}
}
void spherical_four_bar(){
    const Vec3 origin{22,-31,47};
    constexpr double rad=pi/180;
    for(const double sign:{-1.,1.}){
        const double sb=std::sin(25*rad),cb=std::cos(25*rad);
        const double z=(std::cos(82*rad)-.5*sb)/cb;
        const Vec3 b{sb,0,cb},c{.5,sign*std::sqrt(.75-z*z),z};
        TransmissionDefinition d;
        d.bodies={{"Base",{},true},{"Crank",{}},{"Coupler",{}},{"Rocker",{}},{"Pin",{}}};
        d.joints={{"Input",JointKind::Revolute,0,1,add(origin,{0,0,80}),{0,0,1}},
                  {"B",JointKind::Revolute,1,2,origin,b},
                  {"C",JointKind::Revolute,3,2,origin,c},
                  {"D",JointKind::Revolute,0,3,add(origin,{-25,0,0}),{1,0,0}},
                  {"Pin",JointKind::Revolute,1,4}};
        d.joints.back().fixed=true;
        TransmissionMechanism m(d);
        const auto initial=m.capture_pose();
        const auto count=allocations.load();
        const auto start=std::chrono::steady_clock::now();
        for(int pass:{1,-1})for(int i=0;i<=720;++i){
            const auto t=pass==1?i*.5*rad:(720-i)*.5*rad;
            const auto result=m.move_to(t);
            require(result.valid(),"Spherical crank did not complete both turns");
            const auto& p=m.poses();
            for(auto& pose:p)near(pose.point(origin),origin,1e-8,"Spherical centre moved");
            const Vec3 expected{sb*std::cos(t),sb*std::sin(t),cb};
            near(p[1].direction(b),expected,1e-10,"Wrong drive");
            near(p[2].direction(b),expected,1e-10,"Lost crank connection");
            const auto out=p[3].direction(c);
            near(p[2].direction(c),out,1e-10,"Lost coupler connection");
            near(out.x,.5,1e-10,"Wrong rocker angle");
            require((expected.z*out.y-expected.y*out.z)*sign>0,"Spherical branch changed");
            near(p[4].direction(b),expected,1e-10,"Pin detached");
        }
        const auto elapsed=std::chrono::steady_clock::now()-start;
        require(allocations.load()==count,"Spherical update allocated");
        std::cout<<"Spherical 4R, 1442 frames (ms) "<<std::chrono::duration<double,std::milli>(elapsed).count()<<'\n';
        const auto target=add(origin,b);
        require(m.move_to(.04).valid(),"Cannot prepare point target");
        auto point=m.poses()[2].point(target);
        m.reset();
        require(m.move_point(2,target,point).valid(),"Coupler point did not reach target");
        near(m.poses()[2].point(target),point,1e-8,"Spherical point error");
        require(m.restore_pose(initial)&&m.move_joint(2,.01).status==MotionStatus::Singular,
                "Driving through a dead centre should be rejected");
        require(m.move_to(.37).valid(),"Cannot prepare alternate input");
        const auto start_pose=m.capture_pose();
        for(unsigned j=0;j<4;++j){
            require(m.restore_pose(start_pose),"Lost start pose");
            const double goal=m.coordinate(j)+.001;
            require(m.move_joint(j,goal).valid(),"Joint could not drive loop");
            near(m.coordinate(j),goal,1e-10,"Input joint lost");
        }
        m.reset();
        const auto accepted=m.poses();
        require(m.move_to(2*pi).valid(),"Direct revolution failed");
        for(std::size_t k=0;k<accepted.size();++k)near(m.poses()[k].point(b),b,1e-8,"Loop did not close");
        auto limited=d;limited.joints[0].upper=.5;
        TransmissionMechanism stop(limited);
        require(stop.move_to(.6).status==MotionStatus::LimitReached&&stop.poses()==accepted&&stop.input()==0,
                "Spherical stop changed accepted pose");
        auto bad=d;bad.joints[1].point.y+=.001;
        throws([&]{TransmissionMechanism x(bad);},"Nonconcurrent axes accepted");
        bad=d;bad.joints[2].kind=JointKind::Prismatic;
        throws([&]{TransmissionMechanism x(bad);},"Mixed cycle accepted");
        auto bounded=d;bounded.joints[2].direction={.8,.4,std::sqrt(.2)};
        TransmissionMechanism bounded_motion(bounded);
        require(!bounded_motion.move_to(2*pi).valid()&&bounded_motion.poses()==accepted,
                "Crossed an inaccessible interval");
    }
}
int main(){try{spherical_four_bar();screw_matrix();limits_and_failures();gear_train_and_carrier();articulated_chain();performance();std::cout<<"Transmission contracts passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
