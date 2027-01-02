#include <zima/assembly/spatial_motion.hpp>
#include <zima/assembly/machine_motion.hpp>
#include <zima/assembly/native_pitch_reference.hpp>
#include <zima/assembly/pitch_transmission_geometry.hpp>
#include <zima/assembly/motion_program.hpp>
#include <zima/assembly/component_positions.hpp>
#include <zima/assembly/spatial_motion_input.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/document/component_source.hpp>
#include "profile_solid_fixture.hpp"
#include "sweep_test_support.hpp"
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
std::unique_ptr<document::DocumentSession> flexible_source(bool angular);
void reject(AssemblyDocument doc,MotionPreparationIssue expected) {
    AssemblySession session(doc);const auto before=session.document().serialized();bool caught=false;
    try {PreparedSpatialMotion motion(session,doc.mechanisms.front().id);}catch(const MotionPreparationError& e){caught=e.issue==expected;}
    check(caught,"Missing or wrong spatial preparation rejection");check(before==session.document().serialized()&&!session.can_undo(),"Preparation failure changed native state");
}
void spherical_example(const std::filesystem::path& file) {
    const auto source=AssemblyDocument::load(file);
    const auto calls=kernel::body_calculation_count.load();
    check(source.components.size()==8&&source.mechanisms.size()==1,"Incomplete spherical four-bar example");
    // All selection orders at the four bearings, with both tree traversal orders.
    std::vector<kernel::RigidTransform> reference;
    for(unsigned mask=0;mask<32;++mask){
        auto doc=source;
        auto& m=doc.mechanisms.front();
        check(m.joints.size()==8,"Missing spherical example joints");
        for(unsigned j=0;j<4;++j)if(mask&(1u<<j)){
            auto& refs=m.joints[j].references.value();
            std::swap(refs.first,refs.second);
        }
        if(mask&16)std::ranges::reverse(m.joints);
        AssemblySession session(doc);
        const auto revision=session.revision();
        PreparedSpatialMotion player(session,m.id);
        const auto& d=player.definition();
        const auto initial=player.body_poses();
        std::size_t sample=0;
        for(double angle:{.4,1.3,3.8,5.1,2*std::numbers::pi,-.9,0.}){
            check(player.move_to(session,angle).valid(),"Cannot drive reordered spherical mechanism");
            const auto& poses=player.body_poses();
            for(std::size_t i=0;i<poses.size();++i){
                if(!mask)reference.push_back(poses[i]);
                for(kernel::Vec3 p:std::array<kernel::Vec3,3>{{{0,0,0},{120,0,0},{0,120,0}}}){
                    near(poses[i].point(p),reference.at(sample).point(p));
                    if(angle==0)near(poses[i].point(p),initial[i].point(p));
                }
                ++sample;
            }
            for(const auto& j:d.joints){
                const auto child_to_parent=initial[j.parent].inverse()*initial[j.child];
                const auto relative=poses[j.parent].inverse()*poses[j.child];
                if(j.fixed){
                    near(relative.point({}),child_to_parent.point({}));
                    near(relative.direction({0,0,1}),child_to_parent.direction({0,0,1}));
                }else{
                    const auto delta=relative*child_to_parent.inverse();
                    near(delta.point(j.point),j.point);
                    near(delta.direction(j.direction),j.direction);
                }
            }
        }
        check(revision==session.revision()&&!session.can_undo(),"Spherical playback changed the document");
    }
    check(kernel::body_calculation_count.load()==calls,"Motion recalculated the spherical parts");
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
        auto pitch=*c.pitch_transmission;
        const auto one=resolve_occurrence_pitch_circle(f.doc,f.first,pitch.first.reference);
        const auto two=resolve_occurrence_pitch_circle(f.doc,f.second,pitch.second.reference);
        check(one.value&&two.value,"Pitch fixture resolution failed");
        std::array circles{one.value->circle,two.value->circle};
        const auto match=match_gear_joints(f.doc,m,pitch,circles);
        if(kind==Kind::ParallelGears) {
            check(match&&match->first==c.first_joint&&match->second==c.second_joint&&!match->reverse_relative_rate,
                "Gear selection did not identify both revolute joints");
            std::swap(pitch.first,pitch.second);std::swap(circles[0],circles[1]);
            auto reversed=m;std::reverse(reversed.joints.begin(),reversed.joints.end());
            auto swapped=match_gear_joints(f.doc,reversed,pitch,circles);
            check(swapped&&swapped->second==match->first&&swapped->first==match->second,
                "Gear selection depends on joint order");
            auto duplicate=m;duplicate.joints.push_back(duplicate.joints.front());
            check(!match_gear_joints(f.doc,duplicate,pitch,circles),"Ambiguous bearings accepted");
            auto disconnected=m;disconnected.joints.pop_back();
            check(!match_gear_joints(f.doc,disconnected,pitch,circles),"Unattached gear accepted");
            circles[0].center.x+=1.e-5;
            check(!match_gear_joints(f.doc,m,pitch,circles),"Off-axis gear accepted");
        }else check(!match,"Non-gear transmission offered as a gear pair");
        auto manual=f.doc;manual.mechanisms[0].couplings[0].pitch_transmission.reset();
        auto legacy=manual.serialized();legacy["format_version"]=58;legacy.erase("sketch_truss");legacy.erase("welds");legacy["mechanisms"][0].erase("follower");
        legacy["mechanisms"][0]["couplings"][0].erase("pitch_transmission");
        check(AssemblyDocument::from_serialized(legacy).serialized()==manual.serialized(),"Legacy manual ratio changed");
        if(kind!=Kind::RollerChain)for(const auto version:{57,59}) {
            auto old=f.doc.serialized();old["format_version"]=version;old.erase("sketch_truss");old.erase("welds");old["mechanisms"][0].erase("follower");
            if(version==57)old.erase("fem_studies");
            check(AssemblyDocument::from_serialized(old).serialized()==f.doc.serialized(),"Pitch-only conversion changed identity");
        }
        auto bad=f.doc.serialized();bad.erase("sketch_truss");bad.erase("welds");bad["format_version"]=kind==Kind::RollerChain?59:58;bad["mechanisms"][0].erase("follower");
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
// Two tangent flanks join R20 and R10 circles whose centres are 15 mm apart.
// Optionally replace both straight flanks with internally tangent R40 arcs.
std::string pear_profile(sketcher::Sketch& s,bool arcs) {
    const double d=arcs?275./30.:40./3.,c=std::sqrt(400-d*d);
    const double x=arcs?c/3:c/2,y=15+(arcs?(15+d)/3:d/2);
    const auto anchor=s.add_arc(0,0,c,-d,-c,-d);
    if(arcs)(void)s.add_arc(c,d,-c,-d,-x,-y);
    else (void)s.add_segment(-x,-y,-c,-d); // deliberately reversed
    (void)s.add_arc(0,-15,-x,-y,x,-y);
    if(arcs)(void)s.add_arc(-c,d,x,-y,c,-d);
    else (void)s.add_segment(x,-y,c,-d);
    return "placement-route:arc:"+anchor;
}
// Independent analytic oracle. Offset the arcs and tangent lines by the
// roller radius, then intersect the offset profile with the slide axis.
// The flat face instead follows the support in the slide direction.
double pear_height(double angle,bool arcs,FollowerContact kind,double radius) {
    const double u=-std::cos(angle),v=std::abs(std::sin(angle));
    const double d=arcs?275./30.:40./3.,c=std::sqrt(400-d*d);
    const double t=arcs?(15+d)/30.:2./3.,r=10+radius;
    if(u<=d/20)return 20+radius;
    const auto flank=-c*v-d*u;
    if(kind==FollowerContact::Flat)return u>=t?15*u+10:40+flank;
    const double x=r*std::sqrt(1-t*t),y=15+r*t;
    if(u>=y/std::hypot(x,y))return 15*u+std::sqrt(r*r-225*v*v);
    if(!arcs)return (20+radius)*20/(-flank);
    return flank+std::sqrt((40+radius)*(40+radius)-400+flank*flank);
}
// An eccentric disk and a translating pointed follower. The green path is
// the editable native profile. No display polyline enters the equations.
void cam_example(const std::filesystem::path& folder,bool shaped=false,bool arcs=false,
                 FollowerContact kind=FollowerContact::Point,bool valve=false) {
    std::filesystem::create_directories(folder);
    auto doc=AssemblyDocument::create_default();doc.name="Eccentric cam";
    PlanarMechanismDefinition m;m.name="Eccentric cam - 10 mm";m.kinematics=MechanismKinematics::Spatial;
    m.drive_speed=std::numbers::pi/2;
    MechanismFollower f;
    f.contact=kind;f.roller_radius=kind==FollowerContact::Roller?5.:0.;
    const std::string follower=kind==FollowerContact::Roller?"Roller":kind==FollowerContact::Flat?"Flat":"Follower";
    const std::string wheel=!shaped?"Cam":arcs?"ArcCam":"TangentCam";
    if(shaped){doc.name=wheel+" - "+follower;m.name=doc.name+" - 5 mm";}
    const auto cam_path=folder/(wheel+".prtz"),slider_path=folder/(follower+".prtz");
    const auto file=folder/(valve?"Valve-Train.asmz":shaped?follower+".asmz":"Eccentric.asmz");
    for(bool disk:{true,false}) {
        auto part=document::PartDocument::create_default();
        part.name=disk?wheel:follower;
        if(valve)part.body_color=disk?"#E59D44":"#7C98BA";
        part.physical_parameters["MASS_DENSITY"]=disk?"7850":"2700";
        part.physical_parameter_units["MASS_DENSITY"]="kg/m^3";
        document::BodyHistoryGraph graph;(void)graph.create_body(part.name);
        auto profile=sketcher::Sketch::create_default();
        if(disk) {
            profile.name=shaped?wheel:"R25 - offset 5";
            f.curve_id=profile.id;
            f.sketch_entity_id=shaped?pear_profile(profile,arcs):"placement-route:circle:"+profile.add_circle(0,-5,25);
        }else if(kind==FollowerContact::Roller) {
            (void)profile.add_circle(0,0,f.roller_radius);
            if(valve)(void)profile.add_circle(0,0,1.55);
        }else if(kind==FollowerContact::Flat) {
            for(const auto& edge:std::array<std::array<double,4>,8>{{
                {-18,0,18,0},{18,0,18,4},{18,4,3,4},{3,4,3,26},
                {3,26,-3,26},{-3,26,-3,4},{-3,4,-18,4},{-18,4,-18,0}}})
                (void)profile.add_segment(edge[0],edge[1],edge[2],edge[3]);
        }else {
            for(const auto& edge:std::array<std::array<double,4>,5>{{{0,0,3,6},{3,6,3,26},{3,26,-3,26},{-3,26,-3,6},{-3,6,0,0}}})
                (void)profile.add_segment(edge[0],edge[1],edge[2],edge[3]);
        }
        auto feature=document::PartDocument::create_feature_container(profile.id);
        feature.feature.symmetric=true;
        feature.feature.sides[0].length=disk?4:2;
        profile.owner_container_id=feature.id;
        graph.insert({document::PartHistoryKind::Feature,feature.id});
        part.sketches.push_back(profile);part.history.push_back(feature);
        if(!disk) {
            auto tip=document::PartDocument::create_construction(document::ConstructionKind::Point);
            tip.name=kind==FollowerContact::Roller?"Centre":kind==FollowerContact::Flat?"Face centre":"Tip";f.point_id=tip.id;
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
        if(valve)component.body_color=disk?"#E59D44":"#7C98BA";
        if(disk) {f.carrier_id=component.occurrence_id;f.path_document_id=part.document_id;}
        else {component.placement.y=20+f.roller_radius;f.point_occurrence_id=component.occurrence_id;f.point_document_id=part.document_id;}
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
    // The eccentric example uses a regular Assembly Sketch as the path.
    // The disk's original profile is also exercised as an alternative source.
    const auto part_binding=f;
    if(!shaped) {
        auto layout=sketcher::Sketch::create_default();
        auto sketch_owner=document::PartDocument::create_sketch_container();
        layout.name=sketch_owner.name="Cam path";
        layout.owner_container_id=sketch_owner.id;
        f.curve_id=layout.id;f.path_document_id.clear();
        f.sketch_entity_id="placement-route:circle:"+layout.add_circle(0,-5,25);
        doc.insert_sketch(layout,sketch_owner);doc.synchronize_history();
    }
    AssemblySession edit(doc);doc.mechanisms.front().follower=f;edit.commit(doc);
    check(edit.undo()&&!edit.document().mechanisms.front().follower&&edit.redo()&&
        edit.document().mechanisms.front().follower==f,"Cam attachment Undo/Redo");
    doc.save(file);
    AssemblySession session(AssemblyDocument::load(file));
    check(session.document().mechanisms.front().follower==f,"Reopened cam identities changed");
    document::DocumentSession cam(document::PartDocument::load(cam_path)),slider(document::PartDocument::load(slider_path));
    const auto count=kernel::body_calculation_count.load();
    PreparedSpatialMotion motion(session,m.id,{},false,{},{&slider,shaped?&cam:nullptr});
    check(motion.guide_strokes().size()==(shaped?4:1),"Incorrect cam profile size");
    const auto start=std::chrono::steady_clock::now();
    for(int direction:{1,-1})for(int i=0;i<=360;++i) {
        const double a=direction*i*std::numbers::pi/180.;
        check(motion.move_to(session,a).valid(),"Cam rotation rejected");
        const double x=5*std::sin(a),h=-5*std::cos(a)+std::sqrt(625-x*x);
        near(motion.body_poses()[1].point({}),{0,shaped?pear_height(a,arcs,kind,f.roller_radius):h,0});
        near(motion.guide_frame().point({0,-5,0}),{x,-5*std::cos(a),0});
    }
    std::cout<<doc.name<<": 722 angles in "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<" ms\n";
    motion.reset();near(motion.body_poses()[1].point({}),{0,20+f.roller_radius,0});
    check(!motion.move_joint(session,1,1.).valid(),"Slider escaped the cam");
    near(motion.body_poses()[1].point({}),{0,20+f.roller_radius,0});
    check(kernel::body_calculation_count.load()==count&&!session.can_undo(),"Motion recalculated or mutated the assembly");
    if(shaped&&kind==FollowerContact::Roller&&arcs) {
        auto leaf=flexible_source(true);const auto& part=leaf->document();const auto& spring=part.flexibility.front();
        auto system=session.document();auto& def=system.mechanisms.front();
        auto support=AssemblyDocument::create_part_occurrence("Leaf",part.document_id,{},leaf->calculated_boundaries().back());
        support.grounded=true;support.placement.x=-50;support.placement.y=25;
        def.components.push_back({support.occurrence_id,true,false});
        system.components.push_back(support);system.synchronize_history();
        def.flexibility.push_back({support.occurrence_id,spring.id,spring.input_id,def.joints[1].id,1});
        std::array<FlexibleMotionSource,1> sources{{{def.flexibility[0],leaf.get()}}};
        const auto before=kernel::body_calculation_count.load();
        AssemblySession linked(system);PreparedSpatialMotion coupled(linked,m.id,sources,false,{},{&slider,&cam});
        for(int i=0;i<=72;++i) {
            const double a=i*std::numbers::pi/36;
            check(coupled.move_to(linked,a).valid(),"Cam with flexible follower rejected");
            const auto& body=*coupled.flexible_occurrences().front().motion;
            const auto end=body.definition().frame.inverse_point(body.moving_attachment().translation);
            check(std::abs(end.y-(pear_height(a,arcs,kind,f.roller_radius)-25))<1e-7,"Leaf lost roller lift");
        }
        check(kernel::body_calculation_count.load()==before&&!linked.can_undo(),"Cam with leaf rebuilt material or added Undo");
    }
    if(shaped) {
        auto wrong=session.document();wrong.components[1].placement.y+=.1;
        AssemblySession separated(wrong);
        bool refused=false;
        try{PreparedSpatialMotion lost(separated,m.id,{},false,{},{&slider,&cam});}catch(const MotionPreparationError&){refused=true;}
        check(refused,"Separated follower accepted");
        if(kind!=FollowerContact::Point) {
            // Contact on the opposite side must stay on the lower envelope
            // when the carrier turns, including across both flank junctions.
            auto reverse=session.document();reverse.components[1].placement.y=-25-f.roller_radius;
            AssemblySession underside(reverse);
            PreparedSpatialMotion lower(underside,m.id,{},false,{},{&slider,&cam});
            for(int i=1;i<=180;++i) {
                const double a=i*std::numbers::pi/90;
                check(lower.move_to(underside,a).valid(),"Reverse-side cam rejected");
                near(lower.body_poses()[1].point({}),{0,-pear_height(a+std::numbers::pi,arcs,kind,f.roller_radius),0});
            }
            const auto saved=session.document().serialized();
            const auto invalid=[&](auto corrupt) {
                auto copy=saved;corrupt(copy["mechanisms"][0]["follower"]);
                try{(void)AssemblyDocument::from_serialized(copy);}catch(const std::exception&){return true;}
                return false;
            };
            check(invalid([](auto& v){v.erase("contact");})&&
                  invalid([](auto& v){v.erase("roller_radius");})&&
                  invalid([](auto& v){v["contact"]="unknown";})&&
                  invalid([](auto& v){v["roller_radius"]=-1;})&&
                  invalid([](auto& v){v["contact"]="roller";v["roller_radius"]=0;})&&
                  invalid([](auto& v){v["contact"]="flat";v["roller_radius"]=2;}),
                  "Invalid follower contact data accepted");
        }
        return;
    }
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
#include "valve_example.inc"
void shaped_cams(const std::filesystem::path& folder,bool all) {
    for(bool arcs:{false,true})for(auto kind:{FollowerContact::Point,FollowerContact::Roller,FollowerContact::Flat}) {
        if(!all&&!(arcs?kind==FollowerContact::Roller:kind==FollowerContact::Flat))continue;
        const std::string name=kind==FollowerContact::Point?"point":kind==FollowerContact::Roller?"roller":"flat";
        cam_example(folder/(all?(arcs?"arcs-":"lines-")+name:name),true,arcs,kind);
    }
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
    auto old=saved;old["format_version"]=61;old.erase("sketch_truss");old.erase("welds");
    for(const auto* field:{"contact","roller_radius"})old["mechanisms"][0]["follower"].erase(field);
    check(AssemblyDocument::from_serialized(old).serialized()==saved,"Legacy multi-curve point conversion");
    old["format_version"]=60;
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
void program_playback() {
    Fixture fixture;
    auto& doc=fixture.doc;
    auto point=AssemblyDocument::create_construction(document::ConstructionKind::Point);
    point.name="Tool";point.origin={33,-4,49};
    auto& member=doc.components[3];
    point.references.push_back({InstancePath{}.child(member.occurrence_id).encoded(),
        "spatial-part:origin","origin:point"});
    auto a=AssemblyDocument::create_construction(document::ConstructionKind::Point);
    a.name="Target A";a.origin={41,-4,49};
    auto b=AssemblyDocument::create_construction(document::ConstructionKind::Point);
    b.name="Target B";b.origin={27,-4,49};
    auto bad=AssemblyDocument::create_construction(document::ConstructionKind::Point);
    bad.name="Beyond limit";bad.origin={88,-4,49};
    auto guide=AssemblyDocument::create_construction(document::ConstructionKind::Curve3D);
    guide.name="Path";guide.curve_type=document::Curve3DType::Polyline;
    for(double x:{25.,33.,45.}) {
        auto p=document::create_owned_point(guide.id);p.origin={x,-4,49};
        guide.curve_points.push_back(std::move(p));
    }
    auto rotated=AssemblyDocument::create_construction(document::ConstructionKind::Point);
    rotated.name="Rotated";rotated.rotation={0,0,.4*180./std::numbers::pi};
    rotated.origin={3+25*std::cos(.4),-4+25*std::sin(.4),49};
    doc.constructions={point,a,b,bad,guide,rotated};
    auto sketch=sketcher::Sketch::create_default();
    auto owner=document::PartDocument::create_sketch_container();
    sketch.owner_container_id=owner.id;sketch.plane_offset=49;sketch.refresh_default_frame();
    const auto anchor=sketch.add_segment(25,-4,33,-4);
    (void)sketch.add_segment(45,-4,33,-4);
    doc.insert_sketch(sketch,owner);doc.synchronize_history();
    auto position=capture_position(member,"Service");position.placement.x+=4;
    member.positions.push_back(position);
    AssemblySession session(doc);
    auto& program=doc.mechanisms[0].program.emplace();
    program.point_id=point.id;
    auto& first=program.steps.emplace_back();
    first.target_id=a.id;first.by_speed=true;first.timing=4;first.dwell=.5;
    auto& back=program.steps.emplace_back();
    back.target_id=b.id;back.path="curve";back.curve_id=guide.id;back.reverse=true;back.timing=2;
    auto& joint=program.steps.emplace_back();
    joint.target_id="position:"+position.id;joint.path="joints";joint.timing=1;
    session.commit(doc);
    const auto packet=doc.serialized();
    check(AssemblyDocument::from_serialized(packet).serialized()==packet,"Program readback");
    session.undo();check(!session.document().mechanisms[0].program,"Program undo");
    session.redo();check(session.document().serialized()==packet,"Program redo");
    PreparedSpatialMotion motion(session,doc.mechanisms.front().id);
    const auto local=motion.definition().bodies[3].construction.inverse().point(point.origin);
    const auto test_x=[&](double x) {
        const auto p=motion.body_poses()[3].point(local);
        if(std::hypot(p.x-x,p.y+4,p.z-49)>1e-6)throw std::runtime_error("Wrong tool frame at "+std::to_string(x)+" actual "+std::to_string(p.x));
    };
    const auto count=kernel::body_calculation_count.load();
    MotionProgramPlayer player(session,motion,program);
    check(std::abs(player.duration()-5.5)<1e-7,"Program duration");
    check(player.advance(1.),"Program midpoint");test_x(37);
    check(player.advance(2.25)&&player.step()==0,"Dwell");test_x(41);
    check(player.advance(3.5),"Reverse guide");test_x(34);
    check(player.advance(4.5),"End of guide");test_x(27);
    check(player.advance(5.5)&&player.finished(),"Joint transfer");test_x(37);
    auto sketch_case=program;
    sketch_case.steps[1].curve_id=sketch.id;
    sketch_case.steps[1].sketch_entity_id="placement-route:segment:"+anchor;
    MotionProgramPlayer on_sketch(session,motion,sketch_case);
    check(on_sketch.advance(3.5),"Reverse sketch route");test_x(34);
    check(on_sketch.advance(4.5),"Sketch route across shared endpoint");test_x(27);
    auto orientation_case=program;
    orientation_case.steps.resize(1);
    auto& oriented=orientation_case.steps.front();
    oriented.path="joints";oriented.by_speed=false;oriented.timing=1;oriented.dwell=0;
    oriented.target_id=rotated.id;oriented.offset={5,0,0};
    MotionProgramPlayer orient(session,motion,orientation_case);
    check(orient.advance(1.)&&orient.finished(),"Oriented transfer");
    const auto tip=motion.body_poses()[3].point(local);
    check(std::hypot(tip.x-3-30*std::cos(.4),tip.y+4-30*std::sin(.4),tip.z-49)<1e-6&&
        std::abs(motion.coordinate(0)-.4)<1e-6,"Target offset did not rotate with the tool");
    auto next=program;
    next.steps.resize(2);next.steps[0].arrival="blend";next.steps[0].tolerance=2;next.steps[0].dwell=0;
    bool invalid_blend=false;
    try{validate_motion_program(next);}catch(const std::exception&){invalid_blend=true;}
    check(invalid_blend,"Blend into a curve was accepted");
    next.steps[1].path="line";next.steps[1].curve_id.clear();next.steps[1].reverse=false;
    MotionProgramPlayer turn(session,motion,next);
    check(turn.advance(2.),"Blend failed");test_x(40);
    next.steps[0].arrival="pass";next.steps[0].tolerance=0;
    MotionProgramPlayer exact(session,motion,next);
    check(exact.advance(2.),"Pass failed");test_x(41);
    next.steps[1].target_id=bad.id;
    MotionProgramPlayer fail(session,motion,next);
    check(!fail.advance(5.)&&fail.step()==1,"Unreachable program step was accepted");
    const auto last=motion.poses();
    next.steps[0].target_id="missing";
    bool failed=false;
    try{MotionProgramPlayer missing(session,motion,next);}catch(const std::exception&){failed=true;}
    check(failed&&last==motion.poses(),"Unresolved step changed the last valid pose");
    check(session.document().serialized()==packet&&count==kernel::body_calculation_count.load(),
        "Program changed construction data or calculated geometry");
    std::cout<<"Program storage, timing, reverse curve, position, joints, stop, pass, blend and limits passed\n";
}
void machine_playback() {
    Fixture fixture;
    auto& child=fixture.doc;
    auto& drive=child.mechanisms.front();
    drive.driven_joint_id=drive.joints.at(2).id;
    auto point=AssemblyDocument::create_construction(document::ConstructionKind::Point);
    point.name="Carrier";point.origin={0,0,0};
    point.references.push_back({InstancePath{}.child(child.components.at(3).occurrence_id).encoded(),
        "spatial-part:origin","origin:point"});
    child.constructions={point};
    child.synchronize_history();
    auto root=AssemblyDocument::create_default();
    for(auto name:{"Tool","Bed"})root.components.push_back(AssemblyDocument::create_assembly_occurrence(
        name,child.document_id,"slider.asmz",child));
    root.synchronize_history();
    MachineSetup setup;
    setup.tool={{root.components.front().occurrence_id},point.id};
    setup.work={{root.components.back().occurrence_id},point.id};
    // Two instances share one source but have independent coordinates.
    setup.drives={{setup.tool.path,drive.id,{.75,0,0},0},{setup.work.path,drive.id,{-.25,0,0},0}};
    MachineMotion motion(root,{{child.document_id,child}},setup);
    const auto count=kernel::body_calculation_count.load();
    for(double x:{0.,12.,-8.,16.}){
        check(motion.move({x,0,0}),"Cannot drive both occurrences");
        near(motion.tool().translation,{.75*x,0,0});
        near(motion.work().translation,{-.25*x,0,0});
        near(motion.relative().translation,{x,0,0});
    }
    check(!motion.move({120,0,0})&&!motion.move({1,1,0}),"Unreachable demand accepted");
    near(motion.tool().translation,{12,0,0});
    near(motion.work().translation,{-4,0,0});
    check(kernel::body_calculation_count.load()==count,"Playback recalculated a solid");
    setup.work.path={"missing"};
    bool rejected=false;
    try{MachineMotion missing(root,{{child.document_id,child}},setup);}
    catch(const std::invalid_argument&){rejected=true;}
    check(rejected,"Missing tracking point path accepted");
}
void run() {
    machine_playback();
    program_playback();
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
    std::cout<<"Native spatial mechanism: 648 coordinate updates (216 articulated poses), 16 support orders, exact reset/checkpoint, limits/adopted angle, fixed tool, reference/source loss, explicit release, Undo/Redo and schema 64/50 roundtrip passed\n";
}
}
namespace {
#include "spatial_robot_tests.inc"
#include "spatial_flexibility_tests.inc"
#include "automatic_motion_tests.inc"
#include "spatial_pose_tests.inc"
}
int main(int argc,char** argv){try{
    if(argc==4&&std::string_view(argv[1])=="--write-valve"){valve_train(std::filesystem::u8path(argv[2]),std::filesystem::u8path(argv[3]));return 0;}
    if(argc==3&&std::string_view(argv[1])=="--test-valve"){valve_train(std::filesystem::u8path(argv[2]));return 0;}
    if(argc==3&&std::string_view(argv[1])=="--spherical"){spherical_example(std::filesystem::u8path(argv[2]));return 0;}
    if(argc==2&&std::string_view(argv[1])=="--placed"){placed_on_sketch();return 0;}
    if(argc==3&&std::string_view(argv[1])=="--write-cams"){shaped_cams(std::filesystem::absolute(std::filesystem::u8path(argv[2])),false);return 0;}
    if(argc==3&&std::string_view(argv[1])=="--test-cams"){shaped_cams(std::filesystem::absolute(std::filesystem::u8path(argv[2])),true);return 0;}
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
    if(argc==2){robot(std::filesystem::u8path(argv[1]));return 0;}run();pitch_motion();point_follower();placed_on_sketch();cam_example(std::filesystem::current_path()/"build/verification/cam-example");
    shaped_cams(std::filesystem::current_path()/"build/verification/shaped-cam",true);pointer_input();coupled_pointer_stops();flexible_spatial_motion();assembly_ground();return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
