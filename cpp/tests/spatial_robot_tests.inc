// Optional real-data acceptance. The caller supplies an isolated current-format
// copy; no native source file or nominal component placement is modified.
void transfer_robot_mechanism(const std::filesystem::path& input,const std::filesystem::path& demo,
        const std::filesystem::path& output) {
    check(!std::filesystem::exists(output),"Transfer requires a new staging output");
    auto doc=AssemblyDocument::load(input);const auto example=AssemblyDocument::load(demo);
    check(doc.components.size()==7&&doc.mechanisms.size()==1&&example.components.size()==4&&example.mechanisms.size()==1,
        "Unexpected GP10 transfer inputs");
    for(std::size_t i=0;i<4;++i)check(doc.components[i].occurrence_id==example.components[i].occurrence_id&&
        doc.components[i].placement==example.components[i].placement&&
        doc.components[i].placement_references==example.components[i].placement_references,"Demo no longer matches authored robot placement");
    const auto original=doc.serialized();auto definition=example.mechanisms.front();
    definition.id=doc.mechanisms.front().id;definition.name="GP10 – ruční pohyb";
    check(definition.joints.size()==3&&definition.driven_joint_id.empty(),"Unexpected demo joint definition");
    for(std::size_t i=0;i<3;++i)definition.joints[i].name="Kloub "+std::to_string(i+1)+" – "+doc.components[i+1].name;
    // Part 5 already references Part 4. Keep its authored relative pose as a
    // fixed follower in this three-joint demonstration, retaining every row.
    const auto& follower=doc.components[4];const auto& parent=doc.components[3];
    check(!follower.placement_references.empty(),"Robot follower has no authored attachment");
    for(const auto& row:follower.placement_references)check(
        row.target_reference.instance_path.occurrence_ids==std::vector{parent.occurrence_id},"Follower targets an unexpected occurrence");
    definition.components.push_back({follower.occurrence_id,false,false});
    const auto origin=[](const PartOccurrence& part){return MateReference{MateReferenceKind::Point,
        InstancePath{}.child(part.occurrence_id),part.source_document_id+":origin","origin:point"};};
    MechanismJoint fixed;fixed.kind=MechanismJointKind::Fixed;fixed.name="Pevně s ramenem – "+follower.name;
    fixed.references=MechanismReferencePair{origin(follower),origin(parent)};definition.joints.push_back(fixed);
    doc.mechanisms={definition};doc.validate_mechanisms();
    AssemblySession session(AssemblyDocument::load(input));session.commit(doc);
    check(session.undo()&&session.document().serialized()==original&&session.redo(),"Transfer Undo/Redo changed source construction");
    PreparedSpatialMotion motion(session,definition.id);const auto calls=kernel::body_calculation_count.load();
    const auto relative=motion.body_poses()[3].inverse()*motion.body_poses()[4];
    for(std::size_t joint=0;joint<3;++joint)for(double degrees:{-5.,-1.,1.,5.}) {
        motion.reset();const auto before=motion.poses();
        check(motion.move_joint(session,joint,motion.coordinate(joint)+degrees*std::numbers::pi/180.).valid(),"Transferred robot joint did not move");
        check(motion.poses()!=before,"Transferred joint retained the stationary pose");
        const auto actual=motion.body_poses()[3].inverse()*motion.body_poses()[4];
        near(actual.translation,relative.translation);
        for(const auto axis:{kernel::Vec3{1,0,0},kernel::Vec3{0,1,0},kernel::Vec3{0,0,1}})near(actual.direction(axis),relative.direction(axis));
    }
    motion.reset();for(const auto& pose:motion.poses())check(static_cast<const kernel::RigidTransform&>(pose)==kernel::RigidTransform{},"Transfer reset drifted");
    auto comparable=session.document().serialized();comparable["mechanisms"]=original["mechanisms"];
    check(comparable==original&&kernel::body_calculation_count.load()==calls,"Transfer changed unrelated native content or calculated material");
    session.document().save(output);const auto reopened=AssemblyDocument::load(output);
    auto saved=reopened.serialized();saved["mechanisms"]=original["mechanisms"];
    check(saved==original&&reopened.mechanisms==doc.mechanisms,"Transferred robot changed on native reopening");
    AssemblySession restored(reopened);PreparedSpatialMotion prepared(restored,definition.id);
    check(prepared.move_joint(restored,1,prepared.coordinate(1)+.01).valid(),"Reopened robot cannot move");
    std::cout<<"Robot mechanism transfer: all seven Parts retained, three moving joints, fixed Part 5 follower, 12 moves, exact reset, Undo/Redo and native reopen passed; only mechanism definition changed\n";
}
void robot(const std::filesystem::path& file) {
    auto doc=AssemblyDocument::load(file);check(doc.components.size()==4,"Expected the saved four-member GP10 arm");
    const auto original=doc.serialized();const auto calls=kernel::body_calculation_count.load();
    PlanarMechanismDefinition definition;definition.name="GP10 spatial motion verification";
    definition.kinematics=MechanismKinematics::Spatial;
    for(std::size_t i=0;i<4;++i) {
        auto& part=doc.components[i];check(!part.source_missing&&!part.calculated_source->mesh.triangles.empty(),"Robot source was not hydrated");
        definition.components.push_back({part.occurrence_id,i==0,false});if(!i)continue;
        MechanismJoint joint;joint.name=part.name;
        for(const auto& row:part.placement_references) {
            const PlacementReferenceBinding binding{part.occurrence_id,row.id};
            if(row.mate_type==MateKind::AxisCoincident)joint.placement_reference=binding;
            else if(row.mate_type==MateKind::PlaneAngle)joint.coordinate_reference=binding;
            // These global construction planes deliberately hold the posed arm.
            // Release them only in this test mechanism, retaining the native rows.
            else if(i>1)definition.released_placement_references.push_back(binding);
        }
        check(joint.placement_reference&&joint.coordinate_reference,"Robot joint lost a native axis or angle");
        definition.joints.push_back(joint);
    }
    doc.mechanisms={definition}; // Manual motion has no authored motor.
    AssemblySession session(doc);
    std::unique_ptr<PreparedSpatialMotion> prepared;
    try {prepared=std::make_unique<PreparedSpatialMotion>(session,definition.id);}
    catch(const MotionPreparationError& e){std::cerr<<"Robot preparation issue="<<int(e.issue)<<" detail="<<e.what()<<'\n';throw;}
    auto& motion=*prepared;
    const auto add=[](kernel::Vec3 a,kernel::Vec3 b){return kernel::Vec3{a.x+b.x,a.y+b.y,a.z+b.z};};
    const auto sub=[](kernel::Vec3 a,kernel::Vec3 b){return kernel::Vec3{a.x-b.x,a.y-b.y,a.z-b.z};};
    const auto scale=[](kernel::Vec3 a,double b){return kernel::Vec3{a.x*b,a.y*b,a.z*b};};
    const auto turn=[&](kernel::Vec3 point,kernel::Vec3 pivot,kernel::Vec3 axis,double angle) {
        const auto v=sub(point,pivot);const double dot=v.x*axis.x+v.y*axis.y+v.z*axis.z;
        const kernel::Vec3 cross{axis.y*v.z-axis.z*v.y,axis.z*v.x-axis.x*v.z,axis.x*v.y-axis.y*v.x};
        return add(pivot,add(add(scale(v,std::cos(angle)),scale(cross,std::sin(angle))),scale(axis,dot*(1-std::cos(angle)))));
    };
    std::array<kernel::Vec3,3> pivots,axes;std::array<double,3> phases;
    for(std::size_t i=0;i<3;++i) {
        const auto& j=motion.definition().joints[i];const auto& parent=motion.definition().bodies[j.parent].construction;
        pivots[i]=parent.point(j.point);axes[i]=parent.direction(j.direction);phases[i]=j.construction_coordinate;
        const auto* row=doc.find_placement_reference(*definition.joints[i].coordinate_reference);
        check(std::abs(phases[i]-row->offset*std::numbers::pi/180.)<1e-12,"Robot adoption changed the signed phase");
    }
    const auto verify=[&] {
        for(std::size_t member=0;member<4;++member) {
            const auto& c=doc.components[member];const kernel::RigidTransform placement{kernel::inertia_frame({c.placement.rotation_x,c.placement.rotation_y,c.placement.rotation_z}),{c.placement.x,c.placement.y,c.placement.z}};
            for(const kernel::Vec3 local:{kernel::Vec3{},kernel::Vec3{17,-29,43},kernel::Vec3{-31,7,90}}) {
                const auto nominal=placement.point(local);auto expected=nominal;
                for(std::size_t reverse=member;reverse>0;--reverse) {
                    const auto joint=reverse-1;expected=turn(expected,pivots[joint],axes[joint],motion.coordinate(joint)-phases[joint]);
                }
                near(motion.poses()[member].point(nominal),expected);
            }
        }
    };
    for(int repeat=0;repeat<4;++repeat)for(std::size_t i=0;i<3;++i)for(double degrees:{-20.,-1.,0.,1.,20.}) {
        check(motion.move_joint(session,i,phases[i]+degrees*std::numbers::pi/180.).valid(),"Robot native joint rejected motion");verify();
    }
    motion.reset();for(const auto& pose:motion.poses())check(static_cast<const kernel::RigidTransform&>(pose)==kernel::RigidTransform{},"Robot reset was not exact");
    auto unchanged=session.document().serialized();unchanged["mechanisms"]=original["mechanisms"];
    check(unchanged==original&&!session.can_undo()&&calls==kernel::body_calculation_count.load(),"Robot motion changed source, nominal placement or calculation state");
    const auto output=file.parent_path()/"robot-mechanism-test.asmz";check(!std::filesystem::exists(output),"Robot output must be a new test copy");
    session.document().save(output);const auto reopened=AssemblyDocument::load(output);check(reopened.mechanisms==doc.mechanisms,"Robot mechanism save/reopen lost native identity");
    std::cout<<"GP10 native: all three joints, 60 moves, 720 independent marker equations, phase, exact reset, unchanged nominal definition and save/reopen passed; no body calculation\n";
}
