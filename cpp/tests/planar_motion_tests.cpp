#include "profile_solid_fixture.hpp"
#include <zima/assembly/planar_motion.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/kernel/inertia.hpp>
#include <nlohmann/json.hpp>
#include <QTemporaryDir>
#include <chrono>
#include <iostream>
#include <numbers>

using namespace zima;
using namespace zima::assembly;
namespace {
using kernel::Vec3;
using kernel::Matrix3;
constexpr double pi=std::numbers::pi;
void check(bool value,const char* text){if(!value)throw std::runtime_error(text);}
Vec3 add(Vec3 a,Vec3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
Vec3 sub(Vec3 a,Vec3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
double norm(Vec3 p){return std::hypot(p.x,p.y,p.z);}
void near(Vec3 a,Vec3 b,const char* text){check(norm(sub(a,b))<2e-7,text);}
Matrix3 multiply(const Matrix3& a,const Matrix3& b){Matrix3 out{};for(int i=0;i<3;++i)for(int j=0;j<3;++j)for(int k=0;k<3;++k)out[3*i+j]+=a[3*i+k]*b[3*k+j];return out;}
void pose(PartOccurrence& item,Vec3 p,const Matrix3& rotation) {
    auto& out=item.placement;out.x=p.x;out.y=p.y;out.z=p.z;
    out.rotation_y=std::atan2(-rotation[6],std::hypot(rotation[0],rotation[3]))*180/pi;
    out.rotation_x=std::atan2(rotation[7],rotation[8])*180/pi;
    out.rotation_z=std::atan2(rotation[3],rotation[0])*180/pi;
}
struct Fixture {AssemblyDocument document;std::array<std::string,4> tips;Matrix3 frame;Vec3 origin;double size;int branch;bool axes;};
std::array<mechanisms::PlanarPose,4> oracle(double theta,double size,int branch) {
    const mechanisms::Point2 a{20*size*std::cos(theta),20*size*std::sin(theta)},d{80*size,0};
    const double dx=d[0]-a[0],dy=d[1]-a[1],distance=std::hypot(dx,dy),b_length=70*size,c_length=60*size;
    const double along=(b_length*b_length-c_length*c_length+distance*distance)/(2*distance);
    const double h=branch*std::sqrt(b_length*b_length-along*along);
    const mechanisms::Point2 b{a[0]+(along*dx-h*dy)/distance,a[1]+(along*dy+h*dx)/distance};
    return {{{},{ {},theta},{a,std::atan2(b[1]-a[1],b[0]-a[0])},{d,std::atan2(b[1],b[0]-d[0])}}};
}
MateReference reference(const Fixture& f,std::size_t body,bool tip,bool axis=false,const char* axis_key="origin:axis:z") {
    const auto& c=f.document.components[body];return {axis?MateReferenceKind::Axis:MateReferenceKind::Point,
        InstancePath{}.child(c.occurrence_id),tip?f.tips[body]:c.source_document_id+":origin",
        tip?(axis?"axis":"point"):(axis?axis_key:"origin:point")};
}
Fixture fixture(const std::filesystem::path& directory,double size,int branch,bool rotated,bool axes) {
    Fixture f{AssemblyDocument::create_default(),{},kernel::inertia_frame(rotated?Vec3{17,23,31}:Vec3{}),rotated?Vec3{123,-87,49}:Vec3{},size,branch,axes};
    kernel::OcctKernel kernel;const double lengths[]{80,20,70,60};
    for(std::size_t i=0;i<4;++i) {
        auto part=document::PartDocument::create_default();part.name="Motion link "+std::to_string(i);
        auto feature=test::rectangular_feature(part,{(lengths[i]+8)*size,8*size,4*size});feature.placement.x=lengths[i]*size/2;
        auto tip=document::PartDocument::create_construction(axes?document::ConstructionKind::Axis:document::ConstructionKind::Point);tip.origin={lengths[i]*size,0,0};tip.direction={0,0,1};
        f.tips[i]=axes?tip.entity_id:tip.container_origin.id;part.history={feature};part.constructions={tip};
        document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Link"));
        graph.insert({document::PartHistoryKind::Feature,feature.id});graph.insert({document::PartHistoryKind::Construction,tip.id});
        part.set_body_history(graph);part.resolve_constructions();const auto calculated=kernel.evaluate_history(part.kernel_operations());
        const auto path=directory/(std::to_string(i)+".prtz");part.save(path,calculated);
        auto occurrence=AssemblyDocument::create_part_occurrence(part.name,part.document_id,path,calculated.back());occurrence.grounded=i==0;
        const auto initial=oracle(.7,size,branch)[i];
        pose(occurrence,add(f.origin,kernel::inertia_transform(f.frame,{initial.origin[0],initial.origin[1],0})),
            multiply(f.frame,kernel::inertia_frame({0,0,initial.angle*180/pi})));
        f.document.components.push_back(occurrence);
    }
    f.document.synchronize_history();const auto path=directory/"linkage.asmz";f.document.save(path);f.document=AssemblyDocument::load(path);
    PlanarMechanismDefinition definition;definition.name="Exact native four-bar";definition.origin=f.origin;
    definition.x_axis=kernel::inertia_transform(f.frame,{1,0,0});definition.y_axis=kernel::inertia_transform(f.frame,{0,1,0});
    for(std::size_t i=0;i<4;++i)definition.components.push_back({f.document.components[i].occurrence_id,i==0,false});
    const std::array<MechanismReferencePair,4> pairs{{{reference(f,1,false,axes),reference(f,0,false,axes)},
        {reference(f,1,true,axes),reference(f,2,false,axes)},{reference(f,2,true,axes),reference(f,3,true,axes)},
        {reference(f,0,true,axes),reference(f,3,false,axes)}}};
    for(std::size_t i=0;i<4;++i) {
        MechanismJoint joint;joint.name="Joint "+std::to_string(i);
        if(i==0) {
            ComponentPlacementReference row{axes?MateKind::AxisCoincident:MateKind::PointCoincident,pairs[i].first,pairs[i].second};
            f.document.components[1].placement_references.push_back(row);
            joint.placement_reference=PlacementReferenceBinding{f.document.components[1].occurrence_id,row.id};
        }else joint.references=pairs[i];
        definition.joints.push_back(joint);
    }
    definition.driven_joint_id=definition.joints[0].id;
    definition.branches.push_back({{{{definition.joints[1].id,false},{definition.joints[3].id,false},{definition.joints[2].id,false}}},branch});
    f.document.mechanisms={definition};f.document.save(path);f.document=AssemblyDocument::load(path);
    return f;
}
void rejected(const AssemblyDocument& document,MotionPreparationIssue issue) {
    AssemblySession session(document);const auto before=session.document().serialized();bool caught=false;
    try {PreparedPlanarMotion motion(session,document.mechanisms.front().id);}
    catch(const MotionPreparationError& e){caught=e.issue==issue;}
    check(caught,"Wrong or missing preparation rejection");check(session.document().serialized()==before&&!session.can_undo(),"Failed preparation edited document");
}
void lifecycle(Fixture f) {
    const auto id=f.document.mechanisms.front().id;
    AssemblySession session(f.document);PreparedPlanarMotion motion(session,id);
    check(motion.move_to(session,-.8).valid(),"Lifecycle motion failed");const auto last=motion.poses();
    auto changed=session.document();changed.mechanisms[0].name="Renamed";session.commit(changed);
    check(motion.move_to(session,-.9).source_changed&&motion.poses()==last,"Stale definition changed the last accepted motion pose");
    check(session.undo()&&!motion.source_current(session)&&session.redo(),"Undo/Redo reused a stale preparation");
    PreparedPlanarMotion fresh(session,id);changed=session.document();changed.components[0].body_color="#FF0000";
    session.update_source_geometry(changed,true);check(fresh.source_current(session)&&fresh.move_to(session,-.8).valid(),"Appearance-only publication invalidated exact preparation");
    changed=session.document();changed.components[0].source_missing=true;session.update_source_geometry(changed);
    check(fresh.move_to(session,-.9).source_changed,"Source loss did not invalidate motion");rejected(session.document(),MotionPreparationIssue::MissingComponent);

    auto invalid=f.document;invalid.mechanisms[0].joints[1].references->first.semantic_key="missing";rejected(invalid,MotionPreparationIssue::MissingReference);
    invalid=f.document;invalid.mechanisms[0].branches[0].side*=-1;rejected(invalid,MotionPreparationIssue::BranchMismatch);
    invalid=f.document;invalid.components[1].grounded=true;rejected(invalid,MotionPreparationIssue::InvalidGrounding);
    invalid.mechanisms[0].components[1].release_grounding=true;{AssemblySession s(invalid);PreparedPlanarMotion m(s,id);check(m.move_to(s,-.9).valid(),"Explicit grounding release failed");}
    invalid=f.document;ComponentPlacementReference extra;extra.mate_type=MateKind::PlaneAngle;
    invalid.components[1].placement_references.push_back(extra);rejected(invalid,MotionPreparationIssue::UnreleasedConstraint);
    invalid.mechanisms[0].released_placement_references.push_back({invalid.components[1].occurrence_id,extra.id});
    std::swap(invalid.components[1].placement_references[0],invalid.components[1].placement_references[1]);
    {AssemblySession s(invalid);PreparedPlanarMotion m(s,id);check(m.move_to(s,-.9).valid(),"Reordered row ID or explicit constraint release failed");}
    invalid.components[1].placement_references[0].lower_limit=10.;
    rejected(invalid,MotionPreparationIssue::UnsupportedReference);
    invalid=f.document;
    const auto plane_ref=[&](std::size_t body){auto r=reference(f,body,false);r.kind=MateReferenceKind::Face;r.semantic_key="origin:plane:xy";return r;};
    invalid.components[1].placement_references.push_back({MateKind::PlaneCoincident,plane_ref(1),plane_ref(0)});
    {AssemblySession s(invalid);PreparedPlanarMotion m(s,id);check(m.move_to(s,-.9).valid(),"Invariant seating plane was lost");}
    invalid=f.document;auto outside=invalid.components[3];outside.occurrence_id="outside-mechanism";
    auto own=reference(f,3,false);own.instance_path=InstancePath{}.child(outside.occurrence_id);
    outside.placement_references={{MateKind::PointCoincident,own,reference(f,1,false)}};invalid.components.push_back(outside);
    rejected(invalid,MotionPreparationIssue::UnreleasedConstraint);
    invalid=f.document;invalid.mechanisms[0].joints[0].lower=-1.;invalid.mechanisms[0].joints[0].upper=-.2;
    {AssemblySession s(invalid);PreparedPlanarMotion m(s,id);check(m.move_to(s,-.99).valid(),"Reachable limit failed");const auto last=m.poses();
        check(m.move_to(s,-1.01).motion.status==mechanisms::MotionStatus::LimitReached&&m.poses()==last,"Limit failure was not atomic");}
    // Missing row is retained in native data, but cannot prepare motion.
    invalid=f.document;invalid.components[1].placement_references.clear();rejected(invalid,MotionPreparationIssue::MissingReference);
}
void owner_and_nested(Fixture f,const std::filesystem::path& directory) {
    auto simple=f.document;simple.components.resize(2);auto& definition=simple.mechanisms[0];definition.components.resize(2);
    definition.joints.resize(1);definition.branches.clear();
    simple.components[1].placement_references[0].target_reference={MateReferenceKind::Point,{},simple.document_id+":origin","origin:point"};
    definition.plane_reference=MateReference{MateReferenceKind::Face,{},simple.document_id+":origin","origin:plane:xy"};
    {AssemblySession s(simple);PreparedPlanarMotion m(s,definition.id);check(m.poses().size()==2&&m.move_to(s,-1).valid(),"Owning Assembly anchor or implicit ground failed");}
    simple.mechanisms[0].origin.z=1;rejected(simple,MotionPreparationIssue::InvalidFrame);

    auto nested=AssemblyDocument::create_default();auto child=f.document.components[1];
    child.placement={};child.placement_references.clear();nested.components={child};nested.synchronize_history();nested.save(directory/"nested.asmz");
    auto parent=AssemblyDocument::create_assembly_occurrence("Nested crank",nested.document_id,directory/"nested.asmz",nested);
    const auto previous=f.document.components[1];parent.occurrence_id=previous.occurrence_id;parent.placement=previous.placement;
    parent.placement_references=previous.placement_references;f.document.components[1]=parent;
    const auto prefix=[&](MateReference& r){if(!r.instance_path.occurrence_ids.empty()&&r.instance_path.occurrence_ids.front()==parent.occurrence_id)r.instance_path.occurrence_ids.push_back(child.occurrence_id);};
    for(auto& c:f.document.components)for(auto& row:c.placement_references){prefix(row.component_reference);prefix(row.target_reference);}
    for(auto& j:f.document.mechanisms[0].joints)if(j.references){prefix(j.references->first);prefix(j.references->second);}
    f.document.save(directory/"nested-top.asmz");f.document=AssemblyDocument::load(directory/"nested-top.asmz");
    AssemblySession session(f.document);PreparedPlanarMotion motion(session,f.document.mechanisms[0].id);
    check(motion.move_to(session,-1.2).valid(),"Nested exact reference preparation failed");
    near(motion.poses()[1].point({20*std::cos(.7),20*std::sin(.7),0}),{20*std::cos(1.2),20*std::sin(1.2),0},"Nested reference moved internal child instead of immediate owner");
    check(session.document().components[1].nested_snapshot==f.document.components[1].nested_snapshot,"Motion rewrote nested placements");
}
void slider(Fixture f) {
    auto& doc=f.document;doc.components.resize(2);auto& fixed=doc.components[0];auto& moving=doc.components[1];
    const auto moving_id=moving.occurrence_id;moving=fixed;moving.occurrence_id=moving_id;moving.grounded=false;moving.placement.x=17;
    fixed.placement={};moving.placement.rotation_x=moving.placement.rotation_y=moving.placement.rotation_z=0;moving.placement.y=moving.placement.z=0;
    moving.placement_references.clear();fixed.placement_references.clear();
    PlanarMechanismDefinition definition;definition.name="Native slider";
    definition.components={{fixed.occurrence_id,true,false},{moving.occurrence_id,false,false}};
    MechanismJoint joint;joint.kind=MechanismJointKind::Prismatic;joint.references=MechanismReferencePair{
        reference(f,0,false,true,"origin:axis:x"),reference(f,1,false,true,"origin:axis:x")};joint.lower=5;joint.upper=25;
    definition.joints={joint};definition.driven_joint_id=joint.id;doc.mechanisms={definition};
    AssemblySession session(doc);PreparedPlanarMotion motion(session,definition.id);check(std::abs(motion.input()-17)<1e-9,"Slider lost its native initial coordinate");
    for(int pass=0;pass<4;++pass)for(double target:{5.,7.,17.,25.,19.}) {check(motion.move_to(session,target).valid(),"Native slider motion failed");near(motion.poses()[1].point({17,0,0}),{target,0,0},"Slider delta is incorrect");}
    check(fixed.calculated_source.shares_with(moving.calculated_source),"Repeated native source fixture was copied");
    const auto last=motion.poses();check(!motion.move_to(session,26).valid()&&last==motion.poses(),"Slider limit was not atomic");
}
}

int main() {try {
    QTemporaryDir root;check(root.isValid(),"Missing native motion fixture directory");
    std::size_t count=0;double preparation_ms=0,motion_ms=0;
    for(double size:{.01,1.})for(int branch:{-1,1})for(bool rotated:{false,true})for(bool axes:{false,true}) {
        const auto directory=std::filesystem::path(root.path().toStdString())/std::to_string(count);std::filesystem::create_directories(directory);
        auto f=fixture(directory,size,branch,rotated,axes);AssemblySession session(f.document);
        const auto serialized=session.document().serialized();const auto revision=session.revision();const auto calculations=kernel::body_calculation_count.load();
        auto start=std::chrono::steady_clock::now();PreparedPlanarMotion motion(session,f.document.mechanisms.front().id);
        preparation_ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        check(std::abs(motion.input()+.7)<1e-10,"Native construction angle phase was lost");const auto reset=motion.poses();
        const auto* storage=motion.poses().data();
        std::array<std::vector<Vec3>,4> witnesses;
        for(std::size_t i=0;i<4;++i) {
            const auto initial=oracle(.7,size,branch)[i];
            for(Vec3 local:{Vec3{},Vec3{3*size,2*size,4*size}}) {
                const double c=std::cos(initial.angle),s=std::sin(initial.angle);
                witnesses[i].push_back(add(f.origin,kernel::inertia_transform(f.frame,{initial.origin[0]+c*local.x-s*local.y,initial.origin[1]+s*local.x+c*local.y,local.z})));
            }
        }
        for(int step=1;step<=144;++step) {
            const double theta=.7+(step<=72?step:144-step)*2*pi/36;
            start=std::chrono::steady_clock::now();const auto result=motion.move_to(session,-theta);
            motion_ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            check(result.valid(),"Native four-bar motion failed");check(motion.poses().data()==storage,"Motion reallocated its occurrence transform vector");
            const auto expected=oracle(theta,size,branch);
            for(std::size_t i=0;i<4;++i)for(std::size_t j=0;j<2;++j) {
                const Vec3 local=j?Vec3{3*size,2*size,4*size}:Vec3{};
                const double c=std::cos(expected[i].angle),s=std::sin(expected[i].angle);
                const auto world=add(f.origin,kernel::inertia_transform(f.frame,{expected[i].origin[0]+c*local.x-s*local.y,expected[i].origin[1]+s*local.x+c*local.y,local.z}));
                near(motion.poses()[i].point(witnesses[i][j]),world,"Native occurrence pose differs from independent circle oracle");
                near(motion.poses()[i].inverse_point(world),witnesses[i][j],"Inverse motion transform lost reference coordinates");
                near(motion.poses()[i].direction(kernel::inertia_transform(f.frame,{0,0,1})),kernel::inertia_transform(f.frame,{0,0,1}),"Motion changed the planar normal");
            }
            ++count;
        }
        const auto unchanged=motion.poses();const auto same=motion.move_to(session,motion.input());
        check(same.valid()&&same.motion.iterations==0&&same.motion.steps==0&&motion.poses()==unchanged,"Unchanged input performed work");
        motion.reset();check(motion.poses()==reset,"Reset did not restore exact identity transforms");
        check(kernel::body_calculation_count.load()==calculations&&session.revision()==revision&&!session.can_undo()&&session.document().serialized()==serialized,"Motion altered native construction/history or calculated material");
        if(size==1&&branch==1&&!rotated&&!axes){lifecycle(f);slider(f);owner_and_nested(f,directory);}
    }
    std::cout<<"Native planar adapter: "<<count<<" forward/reverse poses, 16 exact point/axis, branch, scale and 3D frame cases passed; average preparation "<<preparation_ms/16<<" ms; average native move+transform "<<motion_ms/count<<" ms (no renderer)\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
