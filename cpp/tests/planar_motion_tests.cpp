#include "planar_motion_fixture.hpp"
#include <zima/assembly/four_bar_closure.hpp>
#include "progressive_mechanism_contract.hpp"
#include <zima/assembly/planar_motion.hpp>
#include <zima/assembly/planar_motion_scene.hpp>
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
using namespace zima::test::motion_fixture;
namespace {
void verify_closure(const Fixture& f,const std::filesystem::path& directory) {
    auto doc=f.document;doc.mechanisms.clear();
    auto& link=doc.components[2];auto& rocker=doc.components[3];
    rocker.placement_references.push_back({MateKind::AxisCoincident,reference(f,3,false,true),reference(f,0,true,true)});
    link.placement_references.push_back({MateKind::AxisCoincident,reference(f,2,false,true),reference(f,1,true,true)});
    link.placement_references.push_back({MateKind::AxisCoincident,reference(f,2,true,true),reference(f,3,true,true)});
    const auto place=[&](PartOccurrence& item,double degrees) {
        const auto p=item.placement;
        pose(item,{p.x,p.y,p.z},multiply(f.frame,kernel::inertia_frame({0,0,degrees})));
    };
    place(rocker,45);place(link,10);
    auto locked=doc;locked.components[3].value_locks.insert("placement:rotation_z");
    check(close_planar_four_bar(locked,link.occurrence_id)==ClosureResult::NotApplicable,"Locked rocker moved");
    auto unreachable=doc;
    auto& crank=unreachable.components[1];
    // Exchange crank and coupler. At 180 degrees the two pivots are
    // 80 + 70 apart, but the remaining links only reach 60 + 20.
    crank.placement_references={{MateKind::AxisCoincident,reference(f,1,false,true),reference(f,2,true,true)},
        {MateKind::AxisCoincident,reference(f,1,true,true),reference(f,3,true,true)}};
    auto& long_crank=unreachable.components[2];
    long_crank.placement_references={{MateKind::AxisCoincident,reference(f,2,false,true),reference(f,0,false,true)}};
    pose(long_crank,f.origin,multiply(f.frame,kernel::inertia_frame({0,0,180})));
    const auto frozen=unreachable.serialized();bool rejected=false;
    try{static_cast<void>(close_planar_four_bar(unreachable,crank.occurrence_id));}
    catch(const std::runtime_error& error){rejected=std::string(error.what()).starts_with("The linkage cannot close");}
    check(rejected&&unreachable.serialized()==frozen,"Unreachable linkage was not rejected atomically");
    auto previous=doc;previous.components[2].placement_references.pop_back();
    check(close_planar_four_bar(previous,link.occurrence_id)==ClosureResult::NotApplicable,"Open chain moved");
    AssemblySession session(previous);
    check(close_planar_four_bar(doc,link.occurrence_id)==ClosureResult::Two,"Four-bar did not close");
    const auto first=link.placement;
    doc.calculate_placement_references();
    check(rocker.placement!=previous.components[3].placement&&link.placement==first,"Unstable four-bar closure");
    const auto path=directory/"closed.asmz";doc.save(path);auto opened=AssemblyDocument::load(path);
    opened.calculate_placement_references();
    check(opened.components[2].placement==first,"Closure branch lost on reload");
    session.commit(doc);session.undo();
    check(session.document().components[3].placement==previous.components[3].placement,"Rocker Undo failed");
    session.redo();check(session.document().components[2].placement==first,"Link Redo failed");
    check(close_planar_four_bar(doc,link.occurrence_id,true)==ClosureResult::Two,"Second branch unavailable");
    check(link.placement!=first,"Second branch ignored");doc.calculate_placement_references();
    check(doc.components[0].placement==previous.components[0].placement&&doc.components[1].placement==previous.components[1].placement,
        "Ground or crank moved during closure");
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
void hidden_supports(const Fixture& f) {
    const auto calculations=kernel::body_calculation_count.load();
    for(std::size_t hidden=0;hidden<f.document.components.size();++hidden) {
        auto source=f.document;source.components[hidden].visible=false;
        AssemblySession session(source);const auto before=session.document().serialized();
        PreparedPlanarMotion motion(session,source.mechanisms.front().id);
        PreparedPlanarMotionScene display(session,motion);
        check(display.scene().instances().size()==source.components.size()-1,"Hidden support became visible in planar motion");
        for(double theta:{1.,1.4,.4,1.1}) {
            check(motion.move_to(session,-theta).valid()&&display.synchronize(session,motion),"Hidden support blocked planar motion");
            const auto initial=oracle(.7,f.size,f.branch),expected=oracle(theta,f.size,f.branch);
            for(std::size_t i=0;i<source.components.size();++i) {
                const Vec3 local{3*f.size,2*f.size,4*f.size};
                const auto point=[&](const auto& pose) {
                    const double c=std::cos(pose.angle),s=std::sin(pose.angle);
                    return add(f.origin,kernel::inertia_transform(f.frame,{pose.origin[0]+c*local.x-s*local.y,pose.origin[1]+s*local.x+c*local.y,local.z}));
                };
                near(motion.poses()[i].point(point(initial[i])),point(expected[i]),"Hidden support changed the exact planar branch");
            }
        }
        check(session.document().serialized()==before&&!session.can_undo(),"Hidden support preparation changed visibility or native state");
        source.components[hidden].suppressed=true;rejected(source,MotionPreparationIssue::MissingComponent);
    }
    check(kernel::body_calculation_count.load()==calculations,"Hidden support preparation calculated material");
}
void owner_and_nested(Fixture f,const std::filesystem::path& directory) {
    auto simple=f.document;simple.components.resize(2);auto& definition=simple.mechanisms[0];definition.components.resize(2);
    definition.joints.resize(1);definition.branches.clear();
    simple.components[1].placement_references[0].target_reference={MateReferenceKind::Point,{},simple.document_id+":origin","origin:point"};
    definition.plane_reference=MateReference{MateReferenceKind::Face,{},simple.document_id+":origin","origin:plane:xy"};
    {AssemblySession s(simple);PreparedPlanarMotion m(s,definition.id);check(m.poses().size()==2&&m.move_to(s,-1).valid(),"Owning Assembly anchor or implicit ground failed");}
    simple.mechanisms[0].origin.z=1;rejected(simple,MotionPreparationIssue::InvalidFrame);

    auto nested=AssemblyDocument::create_default();auto child=f.document.components[1];
    const kernel::RigidTransform child_frame{kernel::inertia_frame({13,17,29}),{2,3,4}};
    pose(child,child_frame.translation,child_frame.rotation);child.placement_references.clear();nested.components={child};nested.synchronize_history();nested.save(directory/"nested.asmz");
    auto parent=AssemblyDocument::create_assembly_occurrence("Nested crank",nested.document_id,directory/"nested.asmz",nested);
    const auto previous=f.document.components[1];parent.occurrence_id=previous.occurrence_id;parent.placement=previous.placement;
    const kernel::RigidTransform previous_frame{kernel::inertia_frame({previous.placement.rotation_x,previous.placement.rotation_y,previous.placement.rotation_z}),{previous.placement.x,previous.placement.y,previous.placement.z}};
    const auto parent_frame=previous_frame*child_frame.inverse();pose(parent,parent_frame.translation,parent_frame.rotation);
    parent.placement_references=previous.placement_references;f.document.components[1]=parent;
    const auto prefix=[&](MateReference& r){if(!r.instance_path.occurrence_ids.empty()&&r.instance_path.occurrence_ids.front()==parent.occurrence_id)r.instance_path.occurrence_ids.push_back(child.occurrence_id);};
    for(auto& c:f.document.components)for(auto& row:c.placement_references){prefix(row.component_reference);prefix(row.target_reference);}
    for(auto& j:f.document.mechanisms[0].joints)if(j.references){prefix(j.references->first);prefix(j.references->second);}
    f.document.save(directory/"nested-top.asmz");f.document=AssemblyDocument::load(directory/"nested-top.asmz");
    AssemblySession session(f.document);PreparedPlanarMotion motion(session,f.document.mechanisms[0].id);
    const auto initial_input=motion.input();
    check(motion.move_to(session,initial_input-.5).valid(),"Nested exact reference preparation failed");
    near(motion.poses()[1].point({20*std::cos(.7),20*std::sin(.7),0}),{20*std::cos(1.2),20*std::sin(1.2),0},"Nested reference moved internal child instead of immediate owner");
    check(session.document().components[1].nested_snapshot==f.document.components[1].nested_snapshot,"Motion rewrote nested placements");
    const kernel::RigidTransform ancestor{kernel::inertia_frame({-19,32,8}),{117,85,-52}};
    PreparedPlanarMotionScene display(session,motion,ancestor,"3:top");
    const auto* packet=&display.scene().instances()[1].geometry->mesh();
    check(packet==&session.document().components[1].calculated_source->mesh,"Nested motion flattened a second source packet");
    const auto leaf_path="3:top"+InstancePath{}.child(parent.occurrence_id).child(child.occurrence_id).encoded();
    const auto initial_revision=session.revision();const auto calculations=kernel::body_calculation_count.load();
    for(int step=0;step<24;++step) {
        check(motion.move_to(session,initial_input-step*.13).valid()&&display.synchronize(session,motion),"Nested scene motion failed");
        // Independent ordinary Assembly scene is a test oracle only. Production
        // motion must not rebuild this flattened packet on each accepted pose.
        auto expected=session.document();
        for(std::size_t i=0;i<expected.components.size();++i) {
            const auto& p=session.document().components[i].placement;
            const auto frame=motion.poses()[i]*kernel::RigidTransform{kernel::inertia_frame({p.rotation_x,p.rotation_y,p.rotation_z}),{p.x,p.y,p.z}};
            pose(expected.components[i],frame.translation,frame.rotation);
        }
        const auto flattened=expected.build_scene();
        for(std::size_t triangle=0;triangle<packet->triangles.size()/3;triangle+=2) {
            const auto a=packet->vertices[packet->triangles[3*triangle]],b=packet->vertices[packet->triangles[3*triangle+1]],c=packet->vertices[packet->triangles[3*triangle+2]];
            const auto u=sub(b,a),v=sub(c,a);Vec3 n{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
            const auto length=norm(n);if(length<1e-12)continue;n={n.x/length,n.y/length,n.z/length};
            const Vec3 center{(a.x+b.x+c.x)/3,(a.y+b.y+c.y)/3,(a.z+b.z+c.z)/3};
            const auto& frame=display.scene().poses()[1];const auto origin=frame.point(add(center,{10*n.x,10*n.y,10*n.z}));
            const auto direction=frame.direction({-n.x,-n.y,-n.z});
            const auto actual=display.scene().faces(origin,direction);
            const auto expected_hits=viewer::ordered_ray_candidates(flattened,ancestor.inverse_point(origin),ancestor.inverse_direction(direction),true,nullptr,"3:top");
            check(actual.size()==expected_hits.size(),"Nested instance ray count differs from ordinary Assembly scene");
            bool found_leaf=false;
            for(std::size_t i=0;i<actual.size();++i) {
                // Coplanar overlapping links tie in depth. Inverse versus
                // flattened arithmetic may perturb that tie; compare all exact
                // identities and corresponding depths, not floating-point tie
                // order from the ungrouped ordinary primitive oracle.
                const auto hit=std::ranges::find_if(expected_hits,[&](const auto& value){return value.reference==actual[i].candidate.reference;});
                check(hit!=expected_hits.end(),"Nested instance ray lost owner, side or leaf occurrence");
                check(std::abs(actual[i].candidate.distance-hit->distance)<2e-7,"Nested source identity moved to a different ray depth");
                check(std::abs(actual[i].candidate.distance-expected_hits[i].distance)<2e-7,"Nested instance ray depth differs from ordinary Assembly scene");
                found_leaf=found_leaf||actual[i].candidate.reference.instance_path==leaf_path;
            }
            check(found_leaf,"Nested source face was not offered with its full leaf path");
        }
    }
    motion.reset();check(display.synchronize(session,motion),"Nested display Reset failed");
    check(session.revision()==initial_revision&&kernel::body_calculation_count.load()==calculations&&!session.can_undo(),"Nested motion calculated material or changed native history");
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

void shared_scene_lifecycle(Fixture f) {
    auto repeated=f.document.components[1];repeated.occurrence_id="passive-copy";repeated.grounded=true;
    repeated.placement_references.clear();repeated.placement.x+=300;f.document.components.push_back(repeated);
    auto hidden=repeated;hidden.occurrence_id="hidden-copy";hidden.visible=false;f.document.components.push_back(hidden);
    f.document.synchronize_history();AssemblySession session(f.document);
    PreparedPlanarMotion motion(session,f.document.mechanisms[0].id);PreparedPlanarMotionScene display(session,motion);
    const auto& scene=display.scene();check(scene.instances().size()==5,"Hidden component entered the motion geometry");
    check(scene.instances()[1].geometry==scene.instances()[4].geometry,"Repeated source body was not shared");
    const auto passive=scene.poses()[4];const auto* packet=&scene.instances()[1].geometry->mesh();
    check(packet==&session.document().components[1].calculated_source->mesh,"Prepared motion copied a calculated source packet");
    check(motion.move_to(session,-1.2).valid()&&display.synchronize(session,motion),"Shared-source motion failed");
    check(scene.poses()[4]==passive&&scene.poses()[1]!=scene.poses()[4],"Passive repeated source moved with its active sibling");
    const auto retained=scene.poses();const auto revision=scene.revision();
    PreparedPlanarMotion other(session,f.document.mechanisms[0].id);
    check(!display.synchronize(session,other)&&scene.poses()==retained,"A different motion controller reused a prepared scene");
    auto changed=session.document();changed.components[0].body_color="#FF0000";session.update_source_geometry(changed,true);
    check(display.synchronize(session,motion)&&scene.revision()==revision,"Appearance-only update rebuilt pose preparation");
    changed=session.document();changed.components[0].source_missing=true;session.update_source_geometry(changed);
    check(!display.synchronize(session,motion)&&scene.poses()==retained&&scene.revision()==revision,"Source loss changed retained display or allowed stale motion");
    check(packet==&scene.instances()[1].geometry->mesh()&&!packet->vertices.empty(),"Retained source packet lifetime was lost");
}

int main() {try {
    QTemporaryDir root;check(root.isValid(),"Missing native motion fixture directory");
    std::size_t count=0;double preparation_ms=0,motion_ms=0,scene_preparation_ms=0,scene_update_ms=0;
    for(double size:{.01,1.})for(int branch:{-1,1})for(bool rotated:{false,true})for(bool axes:{false,true}) {
        const auto directory=std::filesystem::path(root.path().toStdString())/std::to_string(count);std::filesystem::create_directories(directory);
        auto f=fixture(directory,size,branch,rotated,axes);if(axes)verify_closure(f,directory);
        AssemblySession session(f.document);
        if(count==0)test::progressive_mechanism_contract<PreparedPlanarMotion>(f.document,directory);
        const auto serialized=session.document().serialized();const auto revision=session.revision();const auto calculations=kernel::body_calculation_count.load();
        auto start=std::chrono::steady_clock::now();PreparedPlanarMotion motion(session,f.document.mechanisms.front().id);
        preparation_ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        check(std::abs(motion.input()+.7)<1e-10,"Native construction angle phase was lost");const auto reset=motion.poses();
        const auto* storage=motion.poses().data();
        const kernel::RigidTransform parent{kernel::inertia_frame({13,27,19}),{210,-83,111}};
        start=std::chrono::steady_clock::now();PreparedPlanarMotionScene display(session,motion,parent,"3:top");
        scene_preparation_ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        const auto display_reset=display.scene().poses();const auto* display_storage=display.scene().poses().data();
        for(std::size_t i=0;i<4;++i) {
            check(&display.scene().instances()[i].geometry->mesh()==&session.document().components[i].calculated_source->mesh,"Motion display copied native vertices");
            check(display.scene().instances()[i].instance_path=="3:top"+InstancePath{}.child(f.document.components[i].occurrence_id).encoded(),"Motion display lost nested occurrence identity");
        }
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
            start=std::chrono::steady_clock::now();check(display.synchronize(session,motion),"Accepted native motion did not reach source packets");
            scene_update_ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            check(display.scene().poses().data()==display_storage,"Display pose vector was reallocated");
            const auto expected=oracle(theta,size,branch);
            for(std::size_t i=0;i<4;++i) {
                const auto& mesh=display.scene().instances()[i].geometry->mesh();
                for(std::size_t vertex:{std::size_t(0),mesh.vertices.size()/2,mesh.vertices.size()-1}) {
                    const auto p=mesh.vertices[vertex];const double c=std::cos(expected[i].angle),s=std::sin(expected[i].angle);
                    const auto world=add(f.origin,kernel::inertia_transform(f.frame,{expected[i].origin[0]+c*p.x-s*p.y,expected[i].origin[1]+s*p.x+c*p.y,p.z}));
                    near(display.scene().poses()[i].point(p),parent.point(world),"Source vertex pose disagrees with native circle-intersection oracle");
                }
            }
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
        const auto display_revision=display.scene().revision();check(display.synchronize(session,motion)&&display.scene().revision()==display_revision,"Unchanged motion changed display revision");
        motion.reset();check(motion.poses()==reset,"Reset did not restore exact identity transforms");
        check(display.synchronize(session,motion)&&display.scene().poses()==display_reset,"Display Reset did not restore exact construction transforms");
        check(kernel::body_calculation_count.load()==calculations&&session.revision()==revision&&!session.can_undo()&&session.document().serialized()==serialized,"Motion altered native construction/history or calculated material");
        hidden_supports(f);
        if(size==1&&branch==1&&!rotated&&!axes){lifecycle(f);slider(f);shared_scene_lifecycle(f);owner_and_nested(f,directory);}
    }
    std::cout<<"Native planar adapter: "<<count<<" forward/reverse poses, 16 exact point/axis, branch, scale and 3D frame cases passed; average preparation "<<preparation_ms/16<<" ms; average native move+transform "<<motion_ms/count<<" ms (no renderer)\n";
    std::cout<<"Shared native source display: "<<count<<" poses, nested parent frames, repeated passive sources, hidden components, invalidation and exact reset passed; mean source preparation "<<scene_preparation_ms/16<<" ms; mean pose publication "<<scene_update_ms/count<<" ms (no raster/GUI)\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
