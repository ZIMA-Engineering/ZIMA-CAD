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
    {
        auto document=f.doc;
        auto& link=document.components[1];
        link.placement_references={{MateKind::PointCoincident,f.ref(1,"origin:point"),f.ref(0,"origin:axis:x")}};
        AssemblySession axis_session(document);
        PreparedSpatialMotion line(axis_session,m.id,{},true);
        check(line.definition().joints.size()==4&&line.move_joint(axis_session,0,350.).valid(),"Infinite point-axis motion failed");
        near(line.body_poses()[1].translation,{353,-4,9});
        check(line.move_joint(axis_session,2,.3).valid(),"Point guide suppressed rotation");
        near(line.body_poses()[1].translation,{353,-4,9});
        persistence(axis_session,line,MechanismJointKind::Spherical);
        auto sketch=sketcher::Sketch::create_default();
        const auto segment=sketch.add_segment(0.,-4.,10.,-4.);
        document.insert_sketch(sketch);
        auto& slider=document.components[1];slider.placement.z=0;
        slider.placement_references[0].target_reference={MateReferenceKind::Axis,{},sketch.id,"segment:"+segment};
        AssemblySession rail_session(document);
        PreparedSpatialMotion rail(rail_session,m.id,{},true);
        check(rail.move_joint(rail_session,0,7.).valid(),"Cannot reach sketch segment end");
        near(rail.body_poses()[1].translation,{10,-4,0});
        const auto last=rail.body_poses();
        check(!rail.move_joint(rail_session,0,7.01).valid()&&rail.body_poses()==last,"Travel exceeded finite segment");
        check(rail.move_joint(rail_session,0,-3.).valid(),"Point cannot return from guide stop");
        near(rail.body_poses()[1].translation,{0,-4,0});
        check(rail.move_point(rail_session,1,{},{6,-4,0}).valid(),"Rail grip did not follow the cursor");
        near(rail.body_poses()[1].translation,{6,-4,0});
        const auto prior=rail.body_poses();
        check(!rail.move_point(rail_session,1,{},{12,-4,0}).valid()&&rail.body_poses()==prior,
            "An unreachable grip target changed the slider");
    }
    {
        auto plate=document::PartDocument::create_default();
        auto feature=test::rectangular_feature(plate,{40.,30.,10.});
        static_cast<void>(plate.sketches[0].add_circle(0.,0.,3.));
        plate.history.push_back(feature);
        plate.insert_history_entry(document::PartHistoryKind::Feature,feature.id);
        const auto native=kernel::OcctKernel{}.evaluate_history(plate.kernel_operations());
        auto sample=f.doc;
        auto& fixed=sample.components[0];
        fixed.calculated_source=document::component_source(plate,native);
        fixed.source_document_id=plate.document_id;
        auto& moving=sample.components[1];
        moving.placement.x+=8.;moving.placement.z+=5.;
        moving.placement_references={{MateKind::PointCoincident,f.ref(1,"origin:point"),
            {MateReferenceKind::Face,InstancePath{}.child(fixed.occurrence_id),feature.id,test::profile_key(plate,feature,"z_max")}}};
        const auto calls=kernel::body_calculation_count.load();
        AssemblySession session(sample);
        PreparedSpatialMotion surface(session,m.id,{},true);
        check(surface.definition().joints.size()==5,"Planar guide needs two slides and three rotations");
        const auto start=surface.body_poses();
        near(sample.component_drag_translation(moving.occurrence_id,{-16.,0.,0.}),{-5.,0.,0.});
        check(!surface.move_joint(session,0,16.).valid()&&surface.body_poses()==start,"Jumped across a trimmed hole");
        check(!surface.move_joint(session,0,8.).valid()&&surface.body_poses()==start,"Entered the hole in the plate");
        check(surface.move_joint(session,0,5.).valid(),"Could not reach inner trim");
        near(surface.body_poses()[1].translation,{6.,-4.,14.});
        check(!surface.move_joint(session,1,-16.).valid(),"Went outside the plate");
        check(surface.move_joint(session,1,-10.).valid(),"Could not move inside the face");
        near(surface.body_poses()[1].translation,{6.,6.,14.});
        check(surface.move_point(session,1,{},{8.,7.,14.}).valid(),"Cannot drag the point in the face");
        near(surface.body_poses()[1].translation,{8.,7.,14.});

        auto along=sample;
        auto& pin=along.components[1];
        pin.placement.y-=15.;
        pin.placement_references[0].target_reference={MateReferenceKind::Axis,InstancePath{}.child(fixed.occurrence_id),
            feature.id,test::profile_key(plate,feature,"edge:x_min:y_min:z_max--x_max:y_min:z_max")};
        AssemblySession edge_session(along);
        PreparedSpatialMotion edge(edge_session,m.id,{},true);
        check(edge.move_point(edge_session,1,{},{23.,-19.,14.}).valid(),"Cannot drag to the edge endpoint");
        near(edge.body_poses()[1].translation,{23.,-19.,14.});
        const auto endpoint=edge.body_poses();
        check(!edge.move_point(edge_session,1,{},{24.,-19.,14.}).valid()&&edge.body_poses()==endpoint,
            "The point passed the material edge endpoint");

        auto inverse=f.doc;
        auto& table=inverse.components[1];
        table.calculated_source=fixed.calculated_source;
        table.source_document_id=plate.document_id;
        table.placement.x-=8.;table.placement.z-=5.;
        auto support=moving.placement_references[0].target_reference;
        support.instance_path=InstancePath{}.child(table.occurrence_id);
        table.placement_references={{MateKind::PointCoincident,support,f.ref(0,"origin:point")}};
        AssemblySession inverse_session(inverse);
        PreparedSpatialMotion inverted(inverse_session,m.id,{},true);
        const auto before=inverted.body_poses();
        check(!inverted.move_joint(inverse_session,3,-16.).valid()&&inverted.body_poses()==before,
            "Moving the support crossed the hole");
        check(inverted.move_joint(inverse_session,3,-5.).valid(),"Cannot slide the plate to its inner trim");
        near(inverted.body_poses()[1].translation,{0.,-4.,4.});
        check(inverted.move_joint(inverse_session,2,.4).valid(),"Cannot turn the support under a stationary point");
        near(inverted.body_poses()[1].inverse_point({3.,-4.,9.}),{3.,0.,5.});
        check(calls==kernel::body_calculation_count.load(),"Motion recalculated the plate");
    }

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
