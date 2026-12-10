void automatic_native() {
    Fixture f;f.doc.components.resize(2);auto& m=f.doc.mechanisms[0];m.joints.clear();m.components.resize(2);m.driven_joint_id.clear();
    auto& p=f.doc.components[1];p.placement_references={{MateKind::PointCoincident,f.ref(1,"origin:point"),f.ref(0,"origin:point")}};
    f.doc.synchronize_history();AssemblySession s(f.doc);const auto native=s.document().serialized();
    PreparedSpatialMotion ball(s,m.id,{},true);
    check(ball.derived_joints().size()==1&&ball.derived_joints()[0].kind==DerivedJointKind::Spherical,"Point coincidence was not inferred as spherical");
    const auto persistence=[&](const AssemblySession& source,const PreparedSpatialMotion& prepared,MechanismJointKind expected) {
        auto saved=source.document();saved.mechanisms[0]=prepared.derived_definition();
        check(saved.mechanisms[0].joints[0].kind==expected,"Derived native joint kind differs");
        const auto folder=std::filesystem::temp_directory_path()/"zima-automatic-motion";std::filesystem::create_directories(folder);
        const auto path=folder/(saved.document_id+".asmz");saved.save(path);
        const auto reopened=AssemblyDocument::load(path,{},false);
        check(reopened.mechanisms==saved.mechanisms,"Native automatic joint save/reopen changed IDs or types");
        saved.mechanisms=reopened.mechanisms;AssemblySession restored(saved);PreparedSpatialMotion again(restored,m.id,{},true);
        check(again.derived_definition()==saved.mechanisms[0],"Unchanged evaluation changed persisted joint identity");
        auto renamed=saved;renamed.mechanisms[0].joints[0].id="controller-addressed-joint";AssemblySession renamed_session(renamed);
        PreparedSpatialMotion address(renamed_session,m.id,{},true);
        check(address.derived_definition().joints[0].id=="controller-addressed-joint","Evaluation replaced a controller-addressed native ID");
        auto lost=saved;lost.components[1].placement_references.clear();
        AssemblySession history(saved);history.commit(lost);check(history.document().mechanisms==saved.mechanisms,"Reference loss deleted a joint definition");
        history.undo();check(history.document().serialized()==saved.serialized(),"Automatic definition Undo failed");history.redo();
        check(history.document().mechanisms==saved.mechanisms,"Automatic definition Redo changed identity");
    };
    persistence(s,ball,MechanismJointKind::Spherical);
    const kernel::Vec3 point{17,8,11};
    for(int repeat=0;repeat<20;++repeat) {
        const double a=.02*repeat,b=-.015*repeat;
        const auto center=ball.definition().bodies[0].construction.translation;
        const kernel::Vec3 target{center.x+std::cos(a)*(point.x*std::cos(b)+point.z*std::sin(b))-std::sin(a)*point.y,
            center.y+std::sin(a)*(point.x*std::cos(b)+point.z*std::sin(b))+std::cos(a)*point.y,
            center.z-point.x*std::sin(b)+point.z*std::cos(b)};
        const auto result=ball.move_point(s,1,point,target);
        check(result.valid(),"Spherical attached-point IK failed");near(ball.body_poses()[1].point(point),target);
        near(ball.body_poses()[1].translation,center);
    }
    const auto pose=ball.body_poses();check(!ball.move_point(s,1,point,{1e6,0,0}).valid()&&ball.body_poses()==pose,"Unreachable ball target changed accepted pose");
    ball.reset();check(s.document().serialized()==native&&!s.can_undo(),"Ball motion wrote native state");
    p.placement_references={{MateKind::AxisCoincident,f.ref(1,"hinge-z"),f.ref(0,"hinge-z")},
        {MateKind::PlaneCoincident,f.ref(1,"origin:plane:xy"),f.ref(0,"origin:plane:xy")}};
    AssemblySession revolute(f.doc);PreparedSpatialMotion rotary(revolute,m.id,{},true);
    check(rotary.derived_joints()[0].kind==DerivedJointKind::Revolute&&!rotary.limits(0).lower&&!rotary.limits(0).upper,"Free axis rotation was not continuous revolute");
    ComponentPlacementReference angle{MateKind::PlaneAngle,f.ref(1,"origin:plane:xz"),f.ref(0,"origin:plane:xz")};angle.lower_limit=-25;angle.upper_limit=40;p.placement_references.push_back(angle);
    AssemblySession bounded(f.doc);PreparedSpatialMotion limited(bounded,m.id,{},true);
    check(std::abs(*limited.limits(0).lower+25*std::numbers::pi/180)<1e-12&&std::abs(*limited.limits(0).upper-40*std::numbers::pi/180)<1e-12,"Automatic limits changed units or values");
    p.placement_references.pop_back();p.placement_references.pop_back();
    AssemblySession cylinder(f.doc);PreparedSpatialMotion cylindrical(cylinder,m.id,{},true);
    check(cylindrical.derived_joints()[0].kind==DerivedJointKind::Cylindrical,"Two free axis coordinates were silently reduced to one");
    persistence(cylinder,cylindrical,MechanismJointKind::Cylindrical);
    std::cout<<"Automatic native: spherical point coincidence, independent ball equations, 20 attached-point drags, atomic unreachable target, continuous rotation without angle, angular bounds and cylindrical DOF passed\n";
}
void automatic_robot(const std::filesystem::path& path) {
    const auto doc=AssemblyDocument::load(path);AssemblySession s(doc);const auto native=s.document().serialized();
    const auto calculations=kernel::body_calculation_count.load();const auto started=std::chrono::steady_clock::now();
    auto mobility=doc;for(auto& part:mobility.components)std::erase_if(part.placement_references,[](const auto& r){return r.mate_type==MateKind::PlaneAngle&&!r.offset_locked;});
    for(const auto& part:mobility.components) {
        std::cout<<part.name<<" dof="<<mobility.component_constraint_state(part.occurrence_id).remaining_dof<<std::endl;
        for(std::size_t n=0;n<part.placement_references.size();++n) {
            const auto& r=part.placement_references[n];std::cout<<" row="<<r.id<<" kind="<<int(r.mate_type);
            if(r.mate_type==MateKind::AxisCoincident)std::cout<<" rotates="<<bool(mobility.component_axis_rotation(part.occurrence_id,n,.5));
            std::cout<<std::endl;
        }
    }
    PreparedSpatialMotion motion(s,doc.mechanisms.front().id,{},true);
    std::cout<<"Automatic GP10 preparation ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count()<<std::endl;
    for(const auto& j:motion.derived_joints())std::cout<<"derived "<<j.id<<" occurrence="<<j.occurrence_id<<" kind="<<int(j.kind)<<std::endl;
    check(motion.derived_joints().size()==4,"GP10 did not infer four joints from native rows");
    for(const auto& j:motion.derived_joints())check(j.kind==DerivedJointKind::Revolute,"Unexpected GP10 joint type");
    const auto& end=motion.derived_joints().back();const auto child=end.child;
    const auto& joint=motion.definition().joints[end.control_joint];
    const auto center=motion.definition().bodies[joint.parent].construction.point(joint.point);
    const auto local=motion.definition().bodies[child].construction.inverse().point(center);
    std::vector<double> elapsed;
    for(int repeat=0;repeat<30;++repeat) {
        const auto saved=motion.capture_pose();
        for(std::size_t i=0;i<3;++i) {
            const auto idx=motion.derived_joints()[i].control_joint;
            check(motion.move_joint(s,idx,motion.coordinate(idx)+.003*std::sin(repeat*.2+i)).valid(),"GP10 reference target FK failed");
        }
        const auto target=motion.body_poses()[child].point(local);
        check(motion.restore_pose(s,saved),"Cannot restore GP10 target seed");
        const auto begin=std::chrono::steady_clock::now();const auto result=motion.move_point(s,child,local,target);
        elapsed.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count());
        if(!result.valid())std::cerr<<"IK failed repeat="<<repeat<<" residual="<<result.motion.position_error<<" iterations="<<result.motion.iterations<<std::endl;
        check(result.valid(),"GP10 center IK failed");near(motion.body_poses()[child].point(local),target);
        for(const auto& j:motion.definition().joints) {
            const auto original=motion.definition().bodies[j.parent].construction.point(j.point);
            const auto childlocal=motion.definition().bodies[j.child].construction.inverse().point(original);
            near(motion.body_poses()[j.child].point(childlocal),motion.body_poses()[j.parent].point(j.point));
        }
    }
    motion.reset();check(native==s.document().serialized()&&!s.can_undo()&&calculations==kernel::body_calculation_count.load(),"Automatic robot motion changed source or calculated material");
    std::ranges::sort(elapsed);std::cout<<"GP10: 30 exact center IK targets, joint incidence, native identity and zero material calculations; solver p50_ms="<<elapsed[elapsed.size()/2]<<" max_ms="<<elapsed.back()<<std::endl;
}
