#include "planar_motion_fixture.hpp"
#include <zima/assembly/planar_motion_input.hpp>
#include <zima/assembly/planar_motion_scene.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <QTemporaryDir>
#include <nlohmann/json.hpp>
#include <chrono>
#include <iostream>
#include <limits>
using namespace zima;
using namespace zima::assembly;
using namespace zima::test::motion_fixture;
namespace {
Vec3 scaled(Vec3 p,double s){return {p.x*s,p.y*s,p.z*s};}
std::pair<Vec3,Vec3> ray(const kernel::RigidTransform& frame,Vec3 p,bool perspective) {
    p=frame.point(p);const auto eye=perspective?frame.point({130,70,200}):add(p,frame.direction({0,0,200}));
    return {eye,sub(p,eye)};
}
void angular(Fixture f,bool swapped,bool perspective,std::size_t& samples,double& duration) {
    if(swapped) {
        auto& j=f.document.mechanisms[0].joints[0];j.placement_reference.reset();
        j.references=MechanismReferencePair{reference(f,0,false,f.axes),reference(f,1,false,f.axes)};
        f.document.components[1].placement_references.clear();
    }
    AssemblySession session(f.document);PreparedPlanarMotion motion(session,f.document.mechanisms[0].id);
    const kernel::RigidTransform parent{kernel::inertia_frame({-13,11,24}),{71,-38,17}};
    const auto plane=parent*motion.plane_frame();PlanarMotionInput input(session,motion,parent);
    PreparedPlanarMotionScene display(session,motion,parent);
    const auto initial=motion.poses();const auto initial_input=motion.input();
    const auto serialized=session.document().serialized();const auto calculations=kernel::body_calculation_count.load();
    const auto radius=12*f.size;
    const auto point=[&](double angle){return Vec3{radius*std::cos(angle),radius*std::sin(angle),0};};
    auto r=ray(plane,point(.7),perspective);
    check(input.begin(r.first,r.second,radius,.001*f.size),"Angular drag did not start");
    check(!input.begin(r.first,r.second,radius,.001*f.size),"Nested begin overwrote drag checkpoint");
    for(int step=1;step<=144;++step) {
        const double theta=.7+(step<=72?step:144-step)*2*pi/36;
        r=ray(plane,point(theta),perspective);
        const auto start=std::chrono::steady_clock::now();const auto moved=input.move(r.first,r.second);
        check(moved.status==MotionInputStatus::Moved,"Valid angular input was rejected");
        check(display.synchronize(session,motion),"Drag did not publish native pose");
        duration+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        check(std::abs(motion.input()-(swapped?theta:-theta))<2e-9,"Angular drag lost sign/turn phase");
        const auto expected=oracle(theta,f.size,f.branch),construction=oracle(.7,f.size,f.branch);
        for(std::size_t i=0;i<4;++i) {
            const auto before=add(f.origin,kernel::inertia_transform(f.frame,{construction[i].origin[0],construction[i].origin[1],0}));
            const auto after=add(f.origin,kernel::inertia_transform(f.frame,{expected[i].origin[0],expected[i].origin[1],0}));
            near(motion.poses()[i].point(before),after,"Pointer-driven links disagree with circle intersection");
        }
        ++samples;
    }
    check(input.finish(true)&&motion.poses()==initial&&motion.input()==initial_input,"Cancel did not restore exact drag-start pose");
    // Exact snapshots cannot be applied to another preparation.
    PreparedPlanarMotion other(session,f.document.mechanisms[0].id);
    check(!other.restore_pose(session,motion.capture_pose()),"Foreign checkpoint was accepted");
    r=ray(plane,point(.7),perspective);check(input.begin(r.first,r.second,radius,.001*f.size),"Second drag failed");
    const auto before=motion.poses();const auto center=ray(plane,{},perspective);
    check(input.move(center.first,center.second).status==MotionInputStatus::InvalidRay&&motion.poses()==before,"Center ray changed the pose");
    r=ray(plane,point(1.0),perspective);
    check(input.move(r.first,r.second).status==MotionInputStatus::Unchanged&&motion.poses()==before,"Reacquisition jumped across an undefined direction");
    r=ray(plane,point(1.1),perspective);check(input.move(r.first,r.second).status==MotionInputStatus::Moved,"Reacquired drag failed");
    check(std::abs(motion.input()-(initial_input+(swapped?.1:-.1)))<1e-9,"Reacquired drag lost its input offset");
    check(input.finish(false),"Release failed");const auto released=motion.poses();
    r=ray(plane,point(.8),perspective);check(input.begin(r.first,r.second,radius,.001*f.size),"Third drag failed");
    check(input.move({},{}).status==MotionInputStatus::InvalidRay&&motion.poses()==released,"Zero ray mutated motion");
    check(input.finish(true)&&motion.poses()==released,"Cancel returned to construction instead of drag start");
    check(session.document().serialized()==serialized&&!session.can_undo()&&kernel::body_calculation_count.load()==calculations,"Input changed native history or calculated material");
    // Changing a source must never restore old references through a checkpoint.
    check(input.begin(r.first,r.second,radius,.001*f.size),"Stale-source drag did not start");
    auto changed=session.document();changed.components[0].source_missing=true;session.update_source_geometry(changed);
    check(input.move(r.first,r.second).status==MotionInputStatus::SourceChanged,"Stale source still accepted pointer input");
    check(!input.finish(true)&&!input.active()&&motion.poses()==released,"Stale Cancel altered retained pose");
}
void limits(Fixture f) {
    auto& j=f.document.mechanisms[0].joints[0];j.lower=-.9;j.upper=-.5;
    AssemblySession session(f.document);PreparedPlanarMotion motion(session,f.document.mechanisms[0].id);PlanarMotionInput input(session,motion);
    const auto frame=motion.plane_frame();const auto sample=[&](double a){return ray(frame,{12*std::cos(a),12*std::sin(a),0},false);};
    auto r=sample(.7);check(input.begin(r.first,r.second,12,.001),"Limited drag failed");
    r=sample(1.3);check(input.move(r.first,r.second).status==MotionInputStatus::AtLimit&&motion.input()==-.9,"Input did not stop at exact native limit");
    r=sample(1.25);check(input.move(r.first,r.second).status==MotionInputStatus::Moved&&std::abs(motion.input()+.85)<1e-10,"Reversing from limit retained invisible overshoot");
    check(input.finish(true)&&std::abs(motion.input()+.7)<1e-12,"Limited Cancel failed");
    r=sample(.7);check(!input.begin(r.first,frame.direction({1,0,0}),12,.001),"Parallel angular ray was accepted");
    check(!input.begin(r.first,scaled(r.second,-1),12,.001),"Backward ray was accepted");
    check(!input.begin({std::numeric_limits<double>::quiet_NaN(),0,0},r.second,12,.001),"Nonfinite ray was accepted");
}
void stepped_angle(Fixture f) {
    AssemblySession session(f.document);PreparedPlanarMotion motion(session,f.document.mechanisms[0].id);
    PlanarMotionInput input(session,motion);input.set_increments(1.,pi/180.);
    const auto frame=motion.plane_frame();const auto initial=motion.capture_pose();const auto start=motion.input();
    const auto sample=[&](double degrees){const double a=.7+degrees*pi/180.;return ray(frame,{12*std::cos(a),12*std::sin(a),0},false);};
    auto r=sample(0);check(input.begin(r.first,r.second,12,.001),"Stepped planar input did not begin");
    const auto move=[&](double degrees){r=sample(degrees);const auto result=input.move(r.first,r.second);check(result.status==MotionInputStatus::Moved||result.status==MotionInputStatus::Unchanged,"Stepped planar input rejected");check(std::abs(motion.input()-(start-std::round(degrees)*pi/180.))<1e-9,"Sub-degree samples lost their phase or a full turn");};
    for(int i=1;i<=100;++i)move(i*.2);
    for(int i=3;i<=80;++i)move(i*10.);
    for(int i=79;i>=0;--i)move(i*10.);
    check(input.finish(true)&&motion.input()==start,"Stepped planar Cancel changed the fractional press value");
    check(motion.restore_pose(session,initial),"Stepped planar checkpoint lost identity");
}
void slider(Fixture f,bool swapped,bool perspective) {
    auto& doc=f.document;doc.components.resize(2);auto& fixed=doc.components[0];auto& moving=doc.components[1];
    const auto moving_id=moving.occurrence_id;moving=fixed;moving.occurrence_id=moving_id;moving.grounded=false;
    fixed.placement={};moving.placement={};moving.placement.x=17;fixed.placement_references.clear();moving.placement_references.clear();
    PlanarMechanismDefinition d;d.name="Pointer-controlled slider";d.components={{fixed.occurrence_id,true,false},{moving.occurrence_id,false,false}};
    MechanismJoint j;j.kind=MechanismJointKind::Prismatic;j.references=MechanismReferencePair{
        reference(f,swapped?1:0,false,true,"origin:axis:x"),reference(f,swapped?0:1,false,true,"origin:axis:x")};
    j.lower=swapped?-25:5;j.upper=swapped?-5:25;d.joints={j};d.driven_joint_id=j.id;doc.mechanisms={d};
    AssemblySession session(doc);PreparedPlanarMotion motion(session,d.id);
    const kernel::RigidTransform parent{kernel::inertia_frame({17,-23,41}),{140,-71,96}};PlanarMotionInput input(session,motion,parent);
    const auto initial=motion.poses();auto r=ray(parent,{17,0,0},perspective);check(input.begin(r.first,r.second,12,.001),"Slider drag failed");
    for(double x:{20.,23.,18.,12.,5.,8.,17.}) {r=ray(parent,{x,0,0},perspective);const auto moved=input.move(r.first,r.second);
        check(moved.status==MotionInputStatus::Moved||moved.status==MotionInputStatus::AtLimit,"Valid slider input failed");
        check(std::abs(motion.input()-(swapped?-x:x))<1e-9,"Slider pointer sign or scale changed");
        near(input.handle(12)->position,parent.point({x,0,0}),"Slider grip was not on moving support");}
    check(input.finish(true)&&motion.poses()==initial,"Slider Cancel changed construction");
    input.set_increments(1.,pi/180.);r=ray(parent,{17,0,0},perspective);check(input.begin(r.first,r.second,12,.001),"Stepped slider did not begin");
    for(double delta:{.1,.2,.4,.6,.8,1.2,1.4,1.6,2.2,-.4,-.6}) {
        r=ray(parent,{17+delta,0,0},perspective);const auto moved=input.move(r.first,r.second);
        check(moved.status==MotionInputStatus::Moved||moved.status==MotionInputStatus::Unchanged,"Stepped slider rejected a valid ray");
        check(std::abs(motion.input()-(swapped?-1.:1.)*(17+std::round(delta)))<1e-9,"Stepped slider lost sub-mm samples, sign or display transform");
    }
    check(input.finish(true)&&motion.poses()==initial,"Stepped slider Cancel changed its initial pose");
    r=ray(parent,{17,0,0},perspective);check(!input.begin(r.first,parent.direction({1,0,0}),12,.001),"End-on slider input was accepted");
}
}
int main(){try {
    QTemporaryDir root;check(root.isValid(),"Missing input test directory");std::size_t samples=0;double elapsed=0;
    for(bool rotated:{false,true})for(int branch:{-1,1})for(bool axes:{false,true}) {
        const auto path=std::filesystem::path(root.path().toStdString())/std::to_string(samples);std::filesystem::create_directories(path);
        auto f=fixture(path,rotated?.01:1.,branch,rotated,axes);
        for(bool swapped:{false,true})for(bool perspective:{false,true}) {
            std::cout<<"angular rotated="<<rotated<<" branch="<<branch<<" axes="<<axes<<" swapped="<<swapped<<" perspective="<<perspective<<std::endl;
            angular(f,swapped,perspective,samples,elapsed);
        }
        if(!rotated&&branch==1&&!axes){std::cout<<"limits and manual increments"<<std::endl;limits(f);stepped_angle(f);for(bool swapped:{false,true})for(bool perspective:{false,true}){std::cout<<"slider swapped="<<swapped<<" perspective="<<perspective<<std::endl;slider(f,swapped,perspective);}}
    }
    std::cout<<samples<<" pointer-driven native poses passed; mean ray/solve/publication "<<elapsed/samples<<" ms (no GUI/raster); limits, invalid rays, sign/order, exact Cancel and stale sources passed\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
