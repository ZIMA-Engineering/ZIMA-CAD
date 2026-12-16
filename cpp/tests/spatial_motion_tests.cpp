#include <zima/assembly/spatial_motion.hpp>
#include <zima/assembly/spatial_motion_input.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include "profile_solid_fixture.hpp"
#include "pitch_motion_fixture.hpp"
#include <nlohmann/json.hpp>
#include <iostream>
#include <numbers>
#include <array>
#include <chrono>

#include "progressive_mechanism_contract.hpp"
using namespace zima;
using namespace zima::assembly;
namespace {
void check(bool value,const char* text){if(!value)throw std::runtime_error(text);}
void near(kernel::Vec3 a,kernel::Vec3 b){check(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<1e-8,"Native articulated marker equation failed");}
struct Fixture {
    AssemblyDocument doc=AssemblyDocument::create_default();
    MateReference ref(std::size_t body,const char* key) const {
        const auto& c=doc.components[body];const std::string name=key;
        return {name.starts_with("origin:plane")?MateReferenceKind::Face:name=="origin:point"?MateReferenceKind::Point:MateReferenceKind::Axis,
            InstancePath{}.child(c.occurrence_id),name.starts_with("origin:")?c.source_document_id+":origin":"native-support",key};
    }
    Fixture() {
        kernel::BodyResult source;
        source.mesh.original_references.axes={{{0,0,0},{0,0,1},10,{"native-support","hinge-z",{}}},
            {{0,0,40},{0,1,0},10,{"native-support","hinge-y",{}}},{{30,0,40},{1,0,0},10,{"native-support","slider-x",{}}}};
        kernel::BodySnapshot shared(std::move(source));
        PlanarMechanismDefinition m;m.name="Spatial native test";m.kinematics=MechanismKinematics::Spatial;
        for(int i=0;i<5;++i) {
            auto c=AssemblyDocument::create_part_occurrence("Link "+std::to_string(i),"spatial-part",{},shared);
            c.placement.x=3;c.placement.y=-4;c.placement.z=9;c.grounded=i==0;
            if(i==4){c.placement.x=40;c.placement.y=1;c.placement.z=12;}
            m.components.push_back({c.occurrence_id,i==0,false});doc.components.push_back(std::move(c));
        }
        for(int i=0;i<4;++i) {
            MechanismJoint j;j.name="Joint "+std::to_string(i);j.kind=i==3?MechanismJointKind::Fixed:i==2?MechanismJointKind::Prismatic:MechanismJointKind::Revolute;
            const auto* key=i==0?"hinge-z":i==1?"hinge-y":i==2?"slider-x":"origin:point";
            j.references=MechanismReferencePair{ref(i+1,key),ref(i,key)};
            if(i<3){j.lower=i==2?-10:-1.5;j.upper=i==2?20:1.5;}
            m.joints.push_back(j);
        }
        m.driven_joint_id=m.joints.front().id;doc.mechanisms={m};doc.synchronize_history();
    }
};
void reject(AssemblyDocument doc,MotionPreparationIssue expected) {
    AssemblySession session(doc);const auto before=session.document().serialized();bool caught=false;
    try {PreparedSpatialMotion motion(session,doc.mechanisms.front().id);}catch(const MotionPreparationError& e){caught=e.issue==expected;}
    check(caught,"Missing or wrong spatial preparation rejection");check(before==session.document().serialized()&&!session.can_undo(),"Preparation failure changed native state");
}
void pitch_motion() {
    using Kind=MechanismPitchTransmissionKind;
    const auto calculations=kernel::body_calculation_count.load();
    for(auto kind:{Kind::ParallelGears,Kind::OpenVBelt,Kind::CrossedVBelt,Kind::RollerChain})for(bool reverse:{false,true})for(bool internal:{false,true}) {
        if(internal&&kind!=Kind::ParallelGears)continue;
        test::PitchFixture f(kind,reverse,internal);
        auto& m=f.doc.mechanisms.front();const auto& c=m.couplings.front();
        document::DocumentSession first(f.first),second(f.second);
        std::array<PitchMotionSource,2> sources{{{c.id,true,&second},{c.id,false,&first}}};
        auto manual=f.doc;manual.mechanisms[0].couplings[0].pitch_transmission.reset();
        auto legacy=manual.serialized();legacy["format_version"]=58;legacy["mechanisms"][0].erase("follower");
        legacy["mechanisms"][0]["couplings"][0].erase("pitch_transmission");
        check(AssemblyDocument::from_serialized(legacy).serialized()==manual.serialized(),"Legacy manual ratio changed");
        if(kind!=Kind::RollerChain)for(const auto version:{57,59}) {
            auto old=f.doc.serialized();old["format_version"]=version;old["mechanisms"][0].erase("follower");
            if(version==57)old.erase("fem_studies");
            check(AssemblyDocument::from_serialized(old).serialized()==f.doc.serialized(),"Pitch-only conversion changed identity");
        }
        auto bad=f.doc.serialized();bad["format_version"]=kind==Kind::RollerChain?59:58;bad["mechanisms"][0].erase("follower");
        bool rejected=false;try{(void)AssemblyDocument::from_serialized(bad);}catch(const std::exception&){rejected=true;}
        check(rejected,"Pitch support accepted under a manual-only format");
        AssemblySession session(manual);session.commit(f.doc);
        check(session.undo()&&session.document().mechanisms==manual.mechanisms&&session.redo()&&session.document().mechanisms==f.doc.mechanisms,"Pitch Undo/Redo failed");
        const auto before=session.document().serialized();
        PreparedSpatialMotion motion(session,m.id,{},false,sources);
        const double ratio=(reverse?-1.:1.)*(internal?1./3:(kind==Kind::OpenVBelt||kind==Kind::RollerChain)?.5:-.5);
        for(double q:{.45,-.5,.9,-1.2}) {
            check(motion.move_joint(session,0,q).valid()&&std::abs(motion.coordinate(1)-q*ratio)<1e-10,"Incorrect pitch ratio or direction");
            check(motion.move_joint(session,1,q*ratio*.5).valid()&&std::abs(motion.coordinate(0)-q*.5)<1e-10,"Reverse drive failed");
        }
        check(before==session.document().serialized(),"Pitch motion rewrote the assembly");
        const auto reject_pair=[&](AssemblyDocument doc,const auto& inputs) {
            AssemblySession copy(doc);bool failed=false;
            try{PreparedSpatialMotion other(copy,m.id,{},false,inputs);}catch(const MotionPreparationError&){failed=true;}
            check(failed&&!copy.can_undo(),"Invalid transmission silently used a cached ratio");
        };
        auto invalid=f.doc;invalid.components[3].placement.x+=5;invalid.components[2].placement.x+=5;
        if(kind!=Kind::ParallelGears)invalid.components[3].placement.z+=5;
        reject_pair(invalid,sources);
        auto missing=sources;missing[0].source=nullptr;reject_pair(f.doc,missing);
        missing=sources;missing[0].source=&first;reject_pair(f.doc,missing);
        auto changed=f.second;changed.history.front().suppressed=true;second.commit(changed);
        check(!motion.source_current(session)&&!motion.move_joint(session,0,.2).valid(),"Stale source reused");
        reject_pair(f.doc,sources);
        check(second.undo(),"Pitch source undo missing");
        PreparedSpatialMotion refreshed(session,m.id,{},false,sources);
        check(refreshed.move_joint(session,0,.4).valid(),"Pitch motion not restored after undo");
    }
    check(kernel::body_calculation_count==calculations,"Pitch motion recalculated material");
}
void assembly_ground() {
    Fixture fixture;auto doc=fixture.doc;auto& m=doc.mechanisms.front();
    doc.components.erase(doc.components.begin());m.components.erase(m.components.begin());
    auto axis=AssemblyDocument::create_construction(document::ConstructionKind::Axis);
    axis.name="Assembly bearing";axis.origin={3,-4,9};axis.direction={0,0,1};axis.direction_axis="z";
    doc.constructions.push_back(axis);doc.resolve_constructions();
    m.joints.front().references->second={MateReferenceKind::Axis,{},axis.entity_id,"axis"};
    doc.synchronize_history();
    check(mechanism_has_motion_inputs(m),"Owning Assembly datum did not count as spatial ground");
    const auto calculations=kernel::body_calculation_count.load();
    for(bool reverse:{false,true}) {
        auto candidate=doc;if(reverse)std::swap(candidate.mechanisms[0].joints[0].references->first,candidate.mechanisms[0].joints[0].references->second);
        AssemblySession session(candidate);const auto before=session.document().serialized();
        PreparedSpatialMotion motion(session,m.id);
        for(double q:{-.8,.2,1.1,-.4}) {
            check(motion.move_joint(session,0,q).valid(),"Assembly-grounded joint did not move");
            near(motion.poses().front().point({13,-4,9}),{3+10*std::cos(q),-4+10*std::sin(q),9});
        }
        motion.reset();near(motion.poses().front().point({13,-4,9}),{13,-4,9});
        check(session.document().serialized()==before&&!session.can_undo(),"Assembly-ground motion changed native state");
        const auto folder=std::filesystem::current_path()/"build/verification/spatial-native-storage-1208";
        std::filesystem::create_directories(folder);const auto file=folder/(kernel::make_stable_id()+".asmz");
        candidate.save(file);auto loaded=AssemblyDocument::load(file,{},false);
        check(loaded.serialized()==candidate.serialized(),"Assembly ground native definition changed");
        // This fixture's synthetic source supports have no external files.
        // Hydrate their unchanged authoritative packets after reading native
        // joint definitions, as a Workspace does for actual source Parts.
        for(auto& c:loaded.components)c.calculated_source=candidate.find_occurrence(c.occurrence_id)->calculated_source;
        AssemblySession reopened(loaded);
        PreparedSpatialMotion again(reopened,m.id);check(again.move_joint(reopened,0,.2).valid(),"Assembly ground did not survive native reopen");
    }
    auto broken=doc;broken.constructions.clear();reject(broken,MotionPreparationIssue::MissingReference);
    auto planar=m;planar.kinematics=MechanismKinematics::Planar;
    check(!mechanism_has_motion_inputs(planar),"Spatial Assembly ground changed planar readiness");
    check(kernel::body_calculation_count.load()==calculations,"Assembly datum motion calculated material");
    std::cout<<"Assembly datum ground: both support orders, repeated movement, Reset, native reopen and missing support passed\n";
}
// An eccentric disk and a translating pointed follower. The green path is
// the editable native profile. No display polyline enters the equations.
void cam_example(const std::filesystem::path& folder) {
    std::filesystem::create_directories(folder);
    auto doc=AssemblyDocument::create_default();doc.name="Eccentric cam";
    PlanarMechanismDefinition m;m.name="Eccentric cam - 10 mm";m.kinematics=MechanismKinematics::Spatial;
    m.drive_speed=std::numbers::pi/2;
    MechanismFollower f;
    const auto cam_path=folder/"Cam.prtz",slider_path=folder/"Follower.prtz",file=folder/"Eccentric.asmz";
    for(bool disk:{true,false}) {
        auto part=document::PartDocument::create_default();
        part.name=disk?"Cam":"Follower";
        part.physical_parameters["MASS_DENSITY"]=disk?"7850":"2700";
        part.physical_parameter_units["MASS_DENSITY"]="kg/m^3";
        document::BodyHistoryGraph graph;(void)graph.create_body(part.name);
        auto profile=sketcher::Sketch::create_default();
        if(disk) {
            profile.name="R25 - offset 5";
            f.curve_id=profile.id;
            f.sketch_entity_id="placement-route:circle:"+profile.add_circle(0,-5,25);
        }else {
            for(const auto& edge:std::array<std::array<double,4>,5>{{{0,0,3,6},{3,6,3,26},{3,26,-3,26},{-3,26,-3,6},{-3,6,0,0}}})
                (void)profile.add_segment(edge[0],edge[1],edge[2],edge[3]);
        }
        auto feature=document::PartDocument::create_extrusion_container(profile.id);
        feature.extrusion.extent_mode=document::ProfileExtentMode::Symmetric;
        feature.extrusion.length_forward=disk?4:2;
        profile.owner_container_id=feature.id;
        graph.insert({document::PartHistoryKind::Feature,feature.id});
        part.sketches.push_back(profile);part.history.push_back(feature);
        if(!disk) {
            auto tip=document::PartDocument::create_construction(document::ConstructionKind::Point);
            tip.name="Tip";f.point_id=tip.id;
            graph.insert({document::PartHistoryKind::Construction,tip.id});
            part.constructions.push_back(tip);
        }
        part.set_body_history(graph);part.resolve_constructions();
        kernel::OcctKernel kernel;
        const auto calculated=kernel.evaluate_history(part.kernel_operations());
        check(!calculated.empty(),"Cam material missing");
        const auto path=disk?cam_path:slider_path;
        part.save(path,calculated);
        auto component=AssemblyDocument::create_part_occurrence(part.name,part.document_id,path,calculated.back());
        if(disk) {f.carrier_id=component.occurrence_id;f.path_document_id=part.document_id;}
        else {component.placement.y=20;f.point_occurrence_id=component.occurrence_id;f.point_document_id=part.document_id;}
        m.components.push_back({component.occurrence_id,false,false});
        const auto key=disk?"origin:axis:z":"origin:axis:y";
        MechanismJoint j;j.name=disk?"Rotation":"Lift";
        j.kind=disk?MechanismJointKind::Revolute:MechanismJointKind::Prismatic;
        j.references=MechanismReferencePair{
            {MateReferenceKind::Axis,InstancePath{{component.occurrence_id}},part.document_id+":origin",key},
            {MateReferenceKind::Axis,{},doc.document_id+":origin",key}};
        if(disk)m.driven_joint_id=j.id;
        m.joints.push_back(j);doc.components.push_back(std::move(component));
    }
    doc.mechanisms={m};doc.synchronize_history();
    // In the distributed example a regular Assembly Sketch is the path.
    // The disk's original profile is also exercised as an alternative source.
    const auto part_binding=f;
    auto layout=sketcher::Sketch::create_default();
    auto sketch_owner=document::PartDocument::create_sketch_container();
    layout.name=sketch_owner.name="Cam path";
    layout.owner_container_id=sketch_owner.id;
    f.curve_id=layout.id;f.path_document_id.clear();
    f.sketch_entity_id="placement-route:circle:"+layout.add_circle(0,-5,25);
    doc.insert_sketch(layout,sketch_owner);doc.synchronize_history();
    AssemblySession edit(doc);doc.mechanisms.front().follower=f;edit.commit(doc);
    check(edit.undo()&&!edit.document().mechanisms.front().follower&&edit.redo()&&
        edit.document().mechanisms.front().follower==f,"Cam attachment Undo/Redo");
    doc.save(file);
    AssemblySession session(AssemblyDocument::load(file));
    check(session.document().mechanisms.front().follower==f,"Reopened cam identities changed");
    document::DocumentSession cam(document::PartDocument::load(cam_path)),slider(document::PartDocument::load(slider_path));
    const auto count=kernel::body_calculation_count.load();
    PreparedSpatialMotion motion(session,m.id,{},false,{},{&slider,nullptr});
    check(motion.guide_strokes().size()==1,"Expected one circular path");
    const auto start=std::chrono::steady_clock::now();
    for(int direction:{1,-1})for(int i=0;i<=360;++i) {
        const double a=direction*i*std::numbers::pi/180.;
        check(motion.move_to(session,a).valid(),"Cam rotation rejected");
        const double x=5*std::sin(a),h=-5*std::cos(a)+std::sqrt(625-x*x);
        near(motion.body_poses()[1].point({}),{0,h,0});
        near(motion.guide_frame().point({0,-5,0}),{x,-5*std::cos(a),0});
    }
    std::cout<<"Cam: 722 angles in "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<" ms\n";
    motion.reset();near(motion.body_poses()[1].point({}),{0,20,0});
    check(!motion.move_joint(session,1,1.).valid(),"Slider escaped the cam");
    near(motion.body_poses()[1].point({}),{0,20,0});
    check(kernel::body_calculation_count.load()==count&&!session.can_undo(),"Motion recalculated or mutated the assembly");
    auto from_part=session.document();from_part.mechanisms.front().follower=part_binding;
    session.commit(from_part);
    PreparedSpatialMotion part_motion(session,m.id,{},false,{},{&slider,&cam});
    check(part_motion.move_to(session,std::numbers::pi).valid(),"Cannot follow the native Part profile");
    near(part_motion.body_poses()[1].point({}),{0,30,0});
    auto changed=cam.document();changed.sketches.front().suppressed=true;cam.commit(changed);
    check(!part_motion.source_current(session)&&!part_motion.move_to(session,.4).valid(),"Stale cam source reused");
    bool refused=false;
    try{PreparedSpatialMotion lost(session,m.id,{},false,{},{&slider,&cam});}catch(const MotionPreparationError&){refused=true;}
    check(refused,"Suppressed guide accepted");
    cam.undo();
    PreparedSpatialMotion recovered(session,m.id,{},false,{},{&slider,&cam});
    check(recovered.move_to(session,std::numbers::pi).valid(),"Cannot recover cam after source undo");
    near(recovered.body_poses()[1].point({}),{0,30,0});
}
void placed_on_sketch() {
    auto doc=AssemblyDocument::create_default();
    auto sketch=sketcher::Sketch::create_default();
    auto owner=document::PartDocument::create_sketch_container();
    sketch.owner_container_id=owner.id;
    const auto anchor=sketch.add_segment(0,0,40,0);
    (void)sketch.add_segment(40,0,40,20);
    doc.insert_sketch(sketch,owner);
    auto point=AssemblyDocument::create_construction(document::ConstructionKind::Point);
    point.origin={0,0,0};
    point.references.push_back({{},sketch.id,"placement-route:segment:"+anchor});
    doc.constructions.push_back(point);
    auto part=AssemblyDocument::create_part_occurrence("Follower","guide-tip",{},kernel::BodyResult{});
    ComponentPlacementReference row;
    row.mate_type=MateKind::PointCoincident;
    row.component_reference={MateReferenceKind::Point,InstancePath{{part.occurrence_id}},part.source_document_id+":origin","origin:point"};
    row.target_reference={MateReferenceKind::Point,{},point.container_origin.id,"point"};
    part.placement_references.push_back(row);
    doc.components.push_back(part);
    PlanarMechanismDefinition m;m.name="Existing placement";m.kinematics=MechanismKinematics::Spatial;
    m.components.push_back({part.occurrence_id,false,false});
    doc.mechanisms={m};doc.synchronize_history();
    AssemblySession session(doc);
    const auto before=session.document().serialized();
    PreparedSpatialMotion motion(session,m.id,{},true);
    check(motion.guide_point()&&motion.guide_strokes().size()==2,"Point mate lost its assembly path");
    for(auto p:{kernel::Vec3{23,0,0},{40,0,0},{40,18,0},{40,2,0},{22,0,0}}) {
        check(motion.move_point(session,0,{},{p.x,p.y,5}).valid(),"Inferred follower could not cross a sketch junction");
        near(motion.body_poses()[0].point({}),p);
    }
    check(!session.can_undo()&&session.document().serialized()==before,"Inferred route rewrote the placement");
    motion.reset();near(motion.body_poses()[0].point({}),{});
}
void point_follower() {
    Fixture f;
    auto& doc=f.doc;
    auto point=AssemblyDocument::create_construction(document::ConstructionKind::Point);
    point.name="Follower";
    point.origin={33,-4,49};
    point.references.push_back({InstancePath{}.child(doc.components[3].occurrence_id).encoded(),
        "spatial-part:origin","origin:point"});
    auto curve=AssemblyDocument::create_construction(document::ConstructionKind::Curve3D);
    curve.name="Guide";
    curve.curve_type=document::Curve3DType::Polyline;
    for(double x:{26.,33.,45.}) {
        auto p=document::create_owned_point(curve.id);p.origin={x,-4,49};
        curve.curve_points.push_back(std::move(p));
    }
    doc.constructions={point,curve};doc.synchronize_history();
    AssemblySession session(doc);
    doc.mechanisms[0].follower=MechanismFollower{point.id,curve.id};
    session.commit(doc);
    const auto saved=doc.serialized();
    check(AssemblyDocument::from_serialized(saved).serialized()==saved,"Follower readback");
    session.undo();check(!session.document().mechanisms[0].follower,"Follower undo");
    session.redo();check(session.document().serialized()==saved,"Follower redo");
    PreparedSpatialMotion motion(session,doc.mechanisms[0].id);
    const auto local=motion.definition().bodies[3].construction.inverse().point(point.origin);
    for(double x:{36.,41.,28.,33.}) {
        const auto r=motion.move_point(session,3,local,{x,10,49});
        if(!r.valid())std::cerr<<"guide x="<<x<<" status="<<int(r.motion.status)<<" error="<<r.motion.position_error<<'\n';
        check(r.valid(),"Direct follower move");
        const auto p=motion.body_poses()[3].point(local);
        check(std::hypot(p.x-x,p.y+4,p.z-49)<1e-6,"Off guide after direct move");
    }
    check(motion.move_point(session,3,local,{37.,30.,80.},kernel::Vec3{0,0,-1}).valid(),"Projected follower move");
    const auto p=motion.body_poses()[3].point(local);
    check(std::hypot(p.x-37.,p.y+4,p.z-49)<1e-6,"Off guide after ray move");
    const auto prior=motion.poses();
    check(!motion.move_joint(session,1,.2).valid()&&motion.poses()==prior,"Follower escaped on rotation");
    motion.reset();
    check(session.document().serialized()==saved,"Motion modified the follower definition");
    auto old=saved;old["format_version"]=60;
    for(const auto* field:{"carrier_id","point_occurrence_id","point_document_id","path_document_id","sketch_entity_id"})
        old["mechanisms"][0]["follower"].erase(field);
    check(AssemblyDocument::from_serialized(old).serialized()==saved,"Legacy fixed guide conversion");
    old["format_version"]=61;bool malformed=false;
    try{(void)AssemblyDocument::from_serialized(old);}catch(const std::exception&){malformed=true;}
    check(malformed,"Missing path identities accepted");
    auto sketch=sketcher::Sketch::create_default();
    auto owner=document::PartDocument::create_sketch_container();
    sketch.owner_container_id=owner.id;sketch.plane_offset=49;sketch.refresh_default_frame();
    const auto anchor=sketch.add_segment(26,-4,33,-4);
    (void)sketch.add_segment(45,-4,33,-4);
    (void)sketch.add_segment(26,9,45,9);
    auto layout=doc;layout.insert_sketch(sketch,owner);layout.synchronize_history();
    layout.mechanisms[0].follower=MechanismFollower{point.id,sketch.id,"placement-route:segment:"+anchor};
    auto restored=AssemblyDocument::from_serialized(layout.serialized());
    for(auto& c:restored.components)c.calculated_source=layout.find_occurrence(c.occurrence_id)->calculated_source;
    AssemblySession attached(restored);
    PreparedSpatialMotion chain(attached,layout.mechanisms[0].id);
    check(chain.guide_strokes().size()==2,"Disconnected sketch included or connected member omitted");
    for(double x:{32.,44.,30.,33.,36.}) {
        check(chain.move_point(attached,3,local,{x,9,49}).valid(),"Cannot cross the Sketch junction");
        near(chain.body_poses()[3].point(local),{x,-4,49});
    }
    layout.sketches.back().suppressed=true;reject(layout,MotionPreparationIssue::MissingReference);
    doc.constructions.back().suppressed=true;
    reject(doc,MotionPreparationIssue::MissingReference);
}
void pointer_input() {
    Fixture f;AssemblySession session(f.doc);PreparedSpatialMotion motion(session,f.doc.mechanisms[0].id);
    const kernel::RigidTransform display{kernel::inertia_frame({23,-31,47}),{60,-17,90}};
    SpatialMotionInput input(session,motion,display);
    const auto add=[](kernel::Vec3 a,kernel::Vec3 b){return kernel::Vec3{a.x+b.x,a.y+b.y,a.z+b.z};};
    const auto scale=[](kernel::Vec3 a,double b){return kernel::Vec3{a.x*b,a.y*b,a.z*b};};
    const auto cross=[](kernel::Vec3 a,kernel::Vec3 b){return kernel::Vec3{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
    for(std::size_t joint=0;joint<3;++joint)for(int repeat=0;repeat<6;++repeat) {
        check(input.select_joint(joint),"Spatial joint could not be selected");const auto h=*input.handle(15);const auto before=motion.poses();
        for(std::size_t other=0;other<3;++other)
            check(input.handle(other,15).has_value(),"Read-only joint ring geometry missing");
        check(!input.handle(3,15)&&input.handle(15)->position==h.position&&motion.poses()==before,
            "Drawing other joint rings changed the active input or pose");
        auto camera=h.angular?h.normal:cross(h.direction,std::abs(h.direction.z)<.9?kernel::Vec3{0,0,1}:kernel::Vec3{0,1,0});
        camera=scale(camera,1/std::hypot(camera.x,camera.y,camera.z));const auto ray=scale(camera,-1);
        check(input.begin(add(h.position,scale(camera,100)),ray,15,1e-8),"Spatial gesture failed to begin");
        check(!input.select_joint((joint+1)%3),"Joint switched during a gesture");
        const auto side=cross(h.normal,h.direction);
        const auto point=[&](double value){return h.angular?add(h.center,add(scale(h.direction,15*std::cos(value)),scale(side,15*std::sin(value)))):add(h.position,scale(h.direction,value));};
        const double step=h.angular?.3:4.;
        check(input.move(add(point(step),scale(camera,100)),ray).status==MotionInputStatus::Moved,"Spatial pointer did not move");
        check(std::abs(motion.coordinate(joint)-step)<1e-10,"Spatial pointer changed coordinate sign or scale");
        const auto at=motion.poses();check(input.move(h.center,{0,0,0}).status==MotionInputStatus::InvalidRay&&motion.poses()==at,"Invalid spatial ray moved geometry");
        check(input.finish(true)&&motion.poses()==before,"Spatial pointer Cancel did not restore exact accepted state");
        check(input.begin(add(h.position,scale(camera,100)),ray,15,1e-8),"Spatial limit gesture failed");
        const double beyond=h.angular?2.:30.;
        check(input.move(add(point(beyond),scale(camera,100)),ray).status==MotionInputStatus::AtLimit,"Spatial overshoot did not stop at limit");
        check(motion.coordinate(joint)==*motion.definition().joints[joint].upper,"Spatial limit changed value");
        check(input.move(add(point(beyond-.1),scale(camera,100)),ray).status==MotionInputStatus::Moved,"Spatial control remained stuck after reversing from a stop");
        check(input.finish(true)&&motion.poses()==before,"Spatial limit Cancel changed construction");
    }
    check(!input.select_joint(3)&&!session.can_undo(),"Fixed connection acquired a motion input");
    input.set_increments(1.,std::numbers::pi/180.);
    for(std::size_t joint=0;joint<3;++joint) {
        check(motion.move_joint(session,joint,.123).valid(),"Fractional spatial fixture failed");
        check(input.select_joint(joint),"Stepped spatial joint selection failed");
        const auto h=*input.handle(15);const auto start=motion.coordinate(joint);const auto before=motion.poses();
        const auto unit=h.angular?std::numbers::pi/180.:1.;
        const auto camera=h.angular?h.normal:cross(h.direction,std::abs(h.direction.z)<.9?kernel::Vec3{0,0,1}:kernel::Vec3{0,1,0});
        const auto ray=scale(camera,-1);const auto side=cross(h.normal,h.direction);
        const auto point=[&](double delta){const double a=delta*unit;return add(h.angular?add(h.center,add(scale(h.direction,15*std::cos(a)),scale(side,15*std::sin(a)))):add(h.position,scale(h.direction,a)),scale(camera,100));};
        check(input.begin(point(0),ray,15,1e-8),"Stepped spatial drag did not begin");
        for(double delta:{.1,.2,.4,.6,.8,1.2,1.4,1.6,2.2,-.4,-.6}) {
            const auto result=input.move(point(delta),ray);check(result.status==MotionInputStatus::Moved||result.status==MotionInputStatus::Unchanged,"Stepped spatial input rejected");
            check(std::abs(motion.coordinate(joint)-start-std::round(delta)*unit)<1e-9,"Spatial increments lost fractional baseline, sub-step accumulation or sign");
        }
        check(input.finish(true)&&motion.poses()==before,"Stepped spatial Cancel failed");
        check(input.begin(point(0),ray,15,1e-8),"Stepped stop gesture did not begin");
        const double upper=*motion.limits(joint).upper,beyond=(upper-start)/unit+5.;
        check(input.move(point(beyond),ray).status==MotionInputStatus::AtLimit&&motion.coordinate(joint)==upper,
            "Step grid overrode an exact non-grid hard stop");
        check(input.move(point(beyond-1.1),ray).status==MotionInputStatus::Moved&&
            motion.coordinate(joint)<upper&&motion.coordinate(joint)>=upper-2*unit,
            "Stepped reversal retained invisible overshoot at a hard stop");
        check(input.finish(true)&&motion.poses()==before,"Stepped hard-stop Cancel changed the fractional initial pose");
    }
    std::cout<<"Spatial camera-ray control: 18 gestures in a tilted display frame, every movable joint, invalid rays, rapid stop overshoot/reversal, exact Cancel and fixed-joint rejection passed\n";
}
void coupled_pointer_stops() {
    for(double ratio:{-2.,2.})for(std::size_t driver:{0u,1u}) {
        Fixture f;auto& m=f.doc.mechanisms[0];m.joints[0].lower.reset();m.joints[0].upper.reset();
        m.joints[1].lower=-.6;m.joints[1].upper=.8;
        MechanismCoupling c;c.first_joint=m.joints[0].id;c.second_joint=m.joints[1].id;c.value=ratio;m.couplings={c};
        AssemblySession session(f.doc);PreparedSpatialMotion motion(session,m.id);SpatialMotionInput input(session,motion);
        check(input.select_joint(driver),"Coupled input selection failed");const auto h=*input.handle(15);
        const auto add=[](kernel::Vec3 a,kernel::Vec3 b){return kernel::Vec3{a.x+b.x,a.y+b.y,a.z+b.z};};
        const auto scale=[](kernel::Vec3 a,double b){return kernel::Vec3{a.x*b,a.y*b,a.z*b};};
        const auto side=kernel::Vec3{h.normal.y*h.direction.z-h.normal.z*h.direction.y,h.normal.z*h.direction.x-h.normal.x*h.direction.z,h.normal.x*h.direction.y-h.normal.y*h.direction.x};
        const auto ray=scale(h.normal,-1);
        check(input.begin(add(h.position,scale(h.normal,100)),ray,15,1e-8),"Coupled drag failed to begin");
        const auto point=[&](double angle){return add(add(h.center,scale(h.normal,100)),add(scale(h.direction,15*std::cos(angle)),scale(side,15*std::sin(angle))));};
        check(input.move(point(1.),ray).status==MotionInputStatus::AtLimit,"Coupled stop rejected rather than clamped");
        const auto& limits=motion.limits(driver);check(std::abs(motion.coordinate(driver)-*limits.upper)<1e-12,"Coupled input stopped at wrong bound");
        check(motion.coordinate(1)>=-.6&&motion.coordinate(1)<=.8,"Pointer escaped coupled native stop");
        check(input.move(point(.9),ray).status==MotionInputStatus::Moved,"Coupled stop retained pointer overshoot");
        check(input.finish(true)&&motion.coordinate(0)==0&&motion.coordinate(1)==0,"Coupled Cancel changed phase");
    }
    std::cout<<"Coupled camera-ray stops: both ratio signs and both inputs, stop/reverse/Cancel passed\n";
}
void run() {
    Fixture f;const auto initial=f.doc.serialized();const auto calculations=kernel::body_calculation_count.load();
    AssemblySession session(f.doc);PreparedSpatialMotion motion(session,f.doc.mechanisms[0].id);
    const kernel::Vec3 origin{3,-4,9};
    const auto expected=[&](kernel::Vec3 p,double z,double y,double x) {
        p.x-=origin.x;p.y-=origin.y;p.z-=origin.z;
        p.x+=x;const double a=p.x,b=p.z-40;
        p.x=std::cos(y)*a+std::sin(y)*b;p.z=40-std::sin(y)*a+std::cos(y)*b;
        const double u=p.x,v=p.y;p.x=std::cos(z)*u-std::sin(z)*v;p.y=std::sin(z)*u+std::cos(z)*v;
        return kernel::Vec3{p.x+origin.x,p.y+origin.y,p.z+origin.z};
    };
    for(int pass=0;pass<8;++pass)for(double z:{-.8,0.,.9})for(double y:{-1.,.2,1.})for(double x:{-10.,0.,20.}) {
        check(motion.move_joint(session,0,z).valid()&&motion.move_joint(session,1,y).valid()&&motion.move_joint(session,2,x).valid(),"Native spatial input failed");
        for(const auto point:{kernel::Vec3{40,1,12},kernel::Vec3{33,-4,49}})near(motion.poses()[4].point(point),expected(point,z,y,x));
        check(motion.poses()[0].rotation==kernel::RigidTransform{}.rotation&&motion.poses()[0].translation==kernel::Vec3{},"Grounded member moved");
    }
    const auto checkpoint=motion.capture_pose();const auto last=motion.poses();
    check(!motion.move_joint(session,2,20.01).valid()&&motion.poses()==last,"Native stop rejection changed accepted pose");
    check(motion.move_joint(session,1,-.5).valid()&&motion.restore_pose(session,checkpoint)&&motion.poses()==last,"Spatial checkpoint did not restore exact pose");
    motion.reset();for(const auto& pose:motion.poses())check(static_cast<const kernel::RigidTransform&>(pose)==kernel::RigidTransform{},"Spatial Reset drifted");
    check(session.document().serialized()==initial&&!session.can_undo()&&calculations==kernel::body_calculation_count.load(),"Motion changed source or calculated material");
    for(unsigned mask=0;mask<16;++mask) {
        auto ordered=f.doc;for(std::size_t j=0;j<4;++j)if(mask&(1u<<j))std::swap(ordered.mechanisms[0].joints[j].references->first,ordered.mechanisms[0].joints[j].references->second);
        AssemblySession s(ordered);PreparedSpatialMotion m(s,ordered.mechanisms[0].id);
        check(m.move_joint(s,0,.4).valid()&&m.move_joint(s,1,-.7).valid()&&m.move_joint(s,2,13.).valid(),"Reference selection order changed spatial preparation");
        near(m.poses()[4].point({40,1,12}),expected({40,1,12},.4,-.7,13.));
    }
    for(std::size_t hidden=0;hidden<f.doc.components.size();++hidden) {
        auto doc=f.doc;doc.components[hidden].visible=false;AssemblySession s(doc);const auto before=s.document().serialized();
        PreparedSpatialMotion hidden_motion(s,doc.mechanisms[0].id);
        check(hidden_motion.move_joint(s,0,.4).valid()&&hidden_motion.move_joint(s,1,-.7).valid()&&hidden_motion.move_joint(s,2,13.).valid(),"Hidden spatial member lost its authored supports");
        near(hidden_motion.poses()[4].point({40,1,12}),expected({40,1,12},.4,-.7,13.));
        check(s.document().serialized()==before&&!s.document().components[hidden].visible,"Motion changed source visibility");
    }
    auto invalid=f.doc;invalid.components[2].source_missing=true;reject(invalid,MotionPreparationIssue::MissingComponent);
    invalid=f.doc;invalid.mechanisms[0].joints[1].references->first.semantic_key="missing";reject(invalid,MotionPreparationIssue::MissingReference);
    invalid=f.doc;invalid.components[1].placement_references.push_back({MateKind::PlaneAngle,f.ref(1,"origin:plane:xz"),f.ref(0,"origin:plane:xz")});reject(invalid,MotionPreparationIssue::UnreleasedConstraint);
    invalid.mechanisms[0].released_placement_references.push_back({invalid.components[1].occurrence_id,invalid.components[1].placement_references.back().id});
    {AssemblySession s(invalid);PreparedSpatialMotion m(s,invalid.mechanisms[0].id);check(m.move_joint(s,0,.2).valid(),"Explicit mechanism release failed");}
    invalid.components[1].placement_references.back().upper_limit=30.;reject(invalid,MotionPreparationIssue::UnsupportedReference);
    // Adopt a signed angular coordinate and retain the original one-sided stop.
    auto adopted=f.doc;auto& part=adopted.components[1];auto& joint=adopted.mechanisms[0].joints[0];
    ComponentPlacementReference bearing{MateKind::AxisCoincident,f.ref(1,"hinge-z"),f.ref(0,"hinge-z")};
    ComponentPlacementReference angle{MateKind::PlaneAngle,f.ref(1,"origin:plane:xz"),f.ref(0,"origin:plane:xz")};
    angle.offset=0;angle.lower_limit=-35;angle.upper_limit=25;part.placement_references={bearing,angle};
    joint.references.reset();joint.placement_reference=PlacementReferenceBinding{part.occurrence_id,bearing.id};
    joint.coordinate_reference=PlacementReferenceBinding{part.occurrence_id,angle.id};
    {AssemblySession s(adopted);PreparedSpatialMotion m(s,adopted.mechanisms[0].id);
        const double stop=25*std::numbers::pi/180.;check(m.move_joint(s,0,stop).valid(),"Adopted angular stop rejected");
        const auto pose=m.poses();check(!m.move_joint(s,0,stop+.001).valid()&&m.poses()==pose,"Adopted native limit escaped");}
    part.placement_references.back().offset_locked=true;reject(adopted,MotionPreparationIssue::UnsupportedReference);
    auto changed=session.document();changed.mechanisms[0].name="Changed";session.commit(changed);
    check(motion.move_joint(session,0,.1).source_changed&&session.undo()&&!motion.source_current(session)&&session.redo(),"Spatial source generation guard failed");
    const auto folder=std::filesystem::current_path()/"build/verification/spatial-native-storage-1208";std::filesystem::create_directories(folder);
    const auto file=folder/(f.doc.document_id+".asmz");f.doc.save(file);
    test::progressive_mechanism_contract<PreparedSpatialMotion>(f.doc,folder);
    check(AssemblyDocument::load(file,{},false).serialized()==initial,"Spatial native save/reopen changed definition or geometry");
    auto old=initial;old["format_version"]=55;bool caught=false;try{static_cast<void>(AssemblyDocument::from_serialized(old));}catch(const std::exception&){caught=true;}check(caught,"Historical Assembly schema accepted");
    std::cout<<"Native spatial mechanism: 648 coordinate updates (216 articulated poses), 16 support orders, exact reset/checkpoint, limits/adopted angle, fixed tool, reference/source loss, explicit release, Undo/Redo and schema 61/47 roundtrip passed\n";
}
}
namespace {
#include "spatial_robot_tests.inc"
#include "spatial_flexibility_tests.inc"
#include "automatic_motion_tests.inc"
#include "spatial_pose_tests.inc"
}
int main(int argc,char** argv){try{
    if(argc==2&&std::string_view(argv[1])=="--placed"){placed_on_sketch();return 0;}
    if(argc==3&&std::string_view(argv[1])=="--write-example"){cam_example(std::filesystem::absolute(std::filesystem::u8path(argv[2])));return 0;}
    if(argc==2&&std::string_view(argv[1])=="--pose") {pose_matrix();return 0;}
    if(argc==3&&std::string_view(argv[1])=="--inspect-wrist") {inspect_robot_wrist(std::filesystem::u8path(argv[2]));return 0;}
    if(argc==4&&std::string_view(argv[1])=="--complete-wrist") {complete_robot_wrist(std::filesystem::u8path(argv[2]),std::filesystem::u8path(argv[3]));return 0;}
    if(argc==3&&std::string_view(argv[1])=="--automatic-robot") {automatic_robot(std::filesystem::u8path(argv[2]));return 0;}
    if(argc==2&&std::string_view(argv[1])=="--automatic") {automatic_native();return 0;}
    if(argc==5&&std::string_view(argv[1])=="--transfer-robot-mechanism") {
        transfer_robot_mechanism(std::filesystem::u8path(argv[2]),std::filesystem::u8path(argv[3]),std::filesystem::u8path(argv[4]));return 0;
    }
    if(argc==4&&std::string_view(argv[1])=="--prepare-robot") {
        const auto output=std::filesystem::u8path(argv[3]);check(!std::filesystem::exists(output),"Robot demo destination already exists");
        auto source=AssemblyDocument::load(std::filesystem::u8path(argv[2]));
        check(source.components.size()>=4,"Robot does not contain its first four arm members");
        source.components.resize(4);source.mechanisms.clear();source.synchronize_history();source.save(output);
        robot(output);return 0;
    }
    if(argc==2){robot(std::filesystem::u8path(argv[1]));return 0;}run();pitch_motion();point_follower();placed_on_sketch();cam_example(std::filesystem::current_path()/"build/verification/cam-example");pointer_input();coupled_pointer_stops();flexible_spatial_motion();assembly_ground();return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
