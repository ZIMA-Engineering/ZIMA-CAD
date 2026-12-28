// Native Part geometry coupled to independently controlled spatial coordinates.
// The box fixture isolates the deformation equations; trimmed coil fixtures are
// covered separately by body_flexibility_tests.
std::unique_ptr<document::DocumentSession> flexible_source(bool angular) {
    auto part=document::PartDocument::create_default();
    document::BodyFlexibilityDefinition def;def.name="Coupled native flexibility";
    def.body_id=part.body_history.create_body("Flexible body");
    auto feature=test::rectangular_feature(part,{100,2,4});
    const auto id=feature.id;part.history.push_back(feature);part.insert_history_entry(document::PartHistoryKind::Feature,id);
    const auto point=[&](kernel::Vec3 at) {
        auto p=document::PartDocument::create_construction(document::ConstructionKind::Point);p.origin=at;
        part.constructions.push_back(p);part.insert_history_entry(document::PartHistoryKind::Construction,p.id);part.resolve_constructions();
        for(const auto& v:part.construction_viewer_mesh().original_references.points)
            if(v.reference.owner_id==p.container_origin.id)return v.reference;
        throw std::runtime_error("Flexible coupling fixture point missing");
    };
    def.fixed_point=point({-50,0,0});def.moving_point=point({50,0,0});def.nominal_length=100;
    def.regions={{id,{},mechanisms::FlexibilityRole::Deforming}};
    def.kind=angular?mechanisms::FlexibilityKind::LeafSpring:mechanisms::FlexibilityKind::HelicalSpring;
    def.lower=angular?-30:-4;def.upper=angular?60:7;
    if(angular)for(const auto& r:part.origin_viewer_mesh().original_references.triangle_references)
        if(r.semantic_key=="origin:plane:xy"){def.bend_plane=r;break;}
    part.flexibility={def};kernel::OcctKernel engine;auto calculated=engine.evaluate_history(part.kernel_operations());
    check(!calculated.empty()&&calculated.back().calculation_errors.empty(),"Flexible coupling fixture did not calculate");
    return std::make_unique<document::DocumentSession>(part,std::move(calculated));
}
void flexible_spatial_motion() {
    {
        auto part=document::PartDocument::create_default();
        document::BodyFlexibilityDefinition hose;hose.name="Hose";
        hose.body_id=part.body_history.create_body("Hose");
        auto feature=test_support::sweep_fixture(document::FeatureKind::Sweep3D);
        part.history.push_back(feature);part.insert_history_entry(document::PartHistoryKind::Feature,feature.id);
        part.resolve_constructions();
        document::bind_hose_sweep(part,hose,feature.id);hose.nominal_length=20;hose.minimum_bend_radius=10;
        part.flexibility={hose};kernel::OcctKernel engine;
        document::DocumentSession source(part,engine.evaluate_history(part.kernel_operations()));
        Fixture fixture;auto& m=fixture.doc.mechanisms[0];
        auto& support=fixture.doc.components[3];support.source_document_id=part.document_id;
        m.joints[3].references=MechanismReferencePair{fixture.ref(4,"origin:point"),fixture.ref(3,"origin:point")};
        m.flexibility.push_back({support.occurrence_id,hose.id,hose.input_id,m.joints[2].id,-1});
        std::array<FlexibleMotionSource,1> bindings{{{m.flexibility[0],&source}}};
        AssemblySession session(fixture.doc);
        PreparedSpatialMotion motion(session,m.id,bindings);
        check(motion.limits(2).lower==0&&!motion.move_joint(session,2,-1).valid(),"Mechanism passed taut hose");
        check(motion.move_joint(session,2,.5).valid(),"Hose blocked valid motion");
        auto accepted=motion.poses();const auto& cable=*motion.flexible_occurrences()[0].motion;
        const auto mesh=cable.mesh().vertices;
        check(!motion.move_joint(session,2,4).valid()&&motion.poses()==accepted&&cable.coordinate()==-.5&&
              cable.mesh().vertices==mesh,"Bend radius did not restore both poses");
        // Grounded, translated and rotated hose Part. Both fittings belong
        // to other occurrences, on opposite sides of the bearing and slide.
        Fixture arm;
        auto& mechanism=arm.doc.mechanisms[0];
        auto carrier=AssemblyDocument::create_part_occurrence("Cable",part.document_id,{},source.calculated_boundaries().back());
        carrier.placement=arm.doc.components[0].placement;
        carrier.placement.rotation_y=90;
        carrier.grounded=true;
        arm.doc.components.push_back(carrier);
        mechanism.components.push_back({carrier.occurrence_id,true,false});
        MechanismFlexibilityBinding pair{carrier.occurrence_id,hose.id,hose.input_id,{}};
        pair.hose_ends=MechanismHoseEnds{arm.doc.components[1].occurrence_id,arm.doc.components[3].occurrence_id};
        mechanism.flexibility={pair};arm.doc.synchronize_history();
        const auto native=arm.doc.serialized();
        check(AssemblyDocument::from_serialized(native).mechanisms[0].flexibility==mechanism.flexibility,"Lost fitting references");
        for(int i=0;i<5;++i) {
            auto broken=native;
            auto& row=broken.at("mechanisms")[0]["flexibility"][0];
            if(!i)row["first_occurrence"]="absent";
            if(i==1)row["joint_id"]=mechanism.joints[1].id;
            if(i==2)row["version"]=3;
            if(i==3)row.erase("last_occurrence");
            if(i==4)row["ratio"]=1;
            bool rejected=false;
            try {static_cast<void>(AssemblyDocument::from_serialized(broken));}catch(const std::exception&){rejected=true;}
            check(rejected,"Invalid spatial hose record loaded");
        }
        AssemblySession moving(arm.doc);
        const auto calls=kernel::body_calculation_count.load();
        std::array<FlexibleMotionSource,1> ends{{{pair,&source}}};
        PreparedSpatialMotion drive(moving,mechanism.id,ends);
        const auto& route=*drive.flexible_occurrences()[0].motion;
        const auto rest=route.mesh().vertices;
        const auto& bodies=drive.definition().bodies;
        const auto base=bodies[5].construction;
        const auto verify=[&] {
            const auto delta=[&](std::size_t i){return base.inverse()*drive.body_poses()[i]*bodies[i].construction.inverse()*base;};
            const auto last=delta(3);
            near(route.moving_attachment().translation,last.point({0,0,20}));
            near(route.moving_attachment().direction({1,0,0}),last.direction({0,0,1}));
            unsigned first_count=0,last_count=0;
            for(std::size_t k=0;k<rest.size();++k) {
                if(std::abs(rest[k].z)<1e-8){near(route.mesh().vertices[k],delta(1).point(rest[k]));++first_count;}
                if(std::abs(rest[k].z-20)<1e-8){near(route.mesh().vertices[k],last.point(rest[k]));++last_count;}
            }
            check(first_count&&last_count,"Missing cap vertices");
        };
        check(drive.move_joint(moving,0,.7).valid(),"Common rotation rejected");verify();
        const auto rotated=drive.capture_pose();
        check(drive.move_joint(moving,2,-.01).valid(),"Compression rejected");verify();
        check(drive.move_joint(moving,1,.0001).valid(),"Moving and turning carrier rejected");verify();
        const auto bent=route.mesh().vertices;
        const auto pose=drive.poses();
        check(!drive.move_joint(moving,2,2).valid()&&drive.hose_blocked()&&pose==drive.poses()&&route.mesh().vertices==bent,
            "Taut spatial cable did not roll back the entire mechanism");
        check(drive.restore_pose(moving,rotated),"Failed to restore common rotation");verify();
        drive.reset();
        check(route.mesh().vertices==rest&&moving.document().serialized()==native&&!moving.can_undo()&&
              kernel::body_calculation_count.load()==calls,"Motion changed a document or recalculated a solid");
    }
    auto leaf=flexible_source(true),spring=flexible_source(false);
    const auto leaf_native=leaf->document().serialized(),spring_native=spring->document().serialized();
    Fixture f;auto& m=f.doc.mechanisms[0];
    for(std::size_t i:{1u,2u})f.doc.components[i].source_document_id=leaf->document().document_id;
    f.doc.components[3].source_document_id=spring->document().document_id;
    m.joints[3].references=MechanismReferencePair{f.ref(4,"origin:point"),f.ref(3,"origin:point")};
    const auto source=[&](std::size_t occurrence,std::size_t joint,double ratio,const document::DocumentSession& part) {
        const auto& d=part.document().flexibility[0];
        MechanismFlexibilityBinding binding{f.doc.components[occurrence].occurrence_id,d.id,d.input_id,m.joints[joint].id,ratio};
        m.flexibility.push_back(binding);return FlexibleMotionSource{binding,&part};
    };
    std::vector<FlexibleMotionSource> sources{source(1,0,2,*leaf),source(2,1,-1,*leaf),source(3,2,-2,*spring)};
    AssemblySession session(f.doc);const auto native=session.document().serialized();
    const auto calculations=kernel::body_calculation_count.load();
    PreparedSpatialMotion motion(session,m.id,sources);
    const auto rad=[](double degrees){return degrees*std::numbers::pi/180.;};
    check(std::abs(*motion.limits(0).lower-rad(-15))<1e-12&&std::abs(*motion.limits(0).upper-rad(30))<1e-12,
        "Positive angular ratio did not map Part limits to radians");
    check(std::abs(*motion.limits(1).lower-rad(-60))<1e-12&&std::abs(*motion.limits(1).upper-rad(30))<1e-12,
        "Negative angular ratio lost signed stops");
    check(*motion.limits(2).lower==-3.5&&*motion.limits(2).upper==2,"Negative linear ratio lost Part stops");
    std::vector<std::vector<kernel::Vec3>> nominal;
    for(const auto& entry:motion.flexible_occurrences())nominal.push_back(entry.motion->mesh().vertices);
    const auto verify=[&] {
        for(std::size_t i=0;i<3;++i) {
            const auto& entry=motion.flexible_occurrences()[i];const auto& d=entry.motion->definition();
            const auto q=motion.coordinate(i)*sources[i].ratio*(i<2?180/std::numbers::pi:1.);
            check(std::abs(entry.motion->coordinate()-q)<1e-9,"Coupled flexibility coordinate equation failed");
            const double k=q*std::numbers::pi/180/d.length;
            const auto& vertices=entry.motion->mesh().vertices;
            check(vertices.size()==nominal[i].size(),"Bounded flexibility rebuilt topology during motion");
            for(std::size_t n=0;n<vertices.size();++n) {
                auto p=d.frame.inverse_point(nominal[i][n]);
                if(i==2)p.x*=1+q/d.length;
                else if(q!=0){const double a=k*p.x;p={std::sin(a)/k-std::sin(a)*p.y,(1-std::cos(a))/k+std::cos(a)*p.y,p.z};}
                near(vertices[n],d.frame.point(p));
            }
        }
    };
    for(int repeat=0;repeat<3;++repeat)for(double q:{-10.,0.,12.,30.}) {
        check(motion.move_joint(session,0,rad(q)).valid(),"Flexible rotary input rejected");
        check(motion.flexible_occurrences()[1].motion->coordinate()==0,"Repeated Part occurrence moved with another input");verify();
    }
    check(motion.move_joint(session,1,rad(-40)).valid()&&motion.move_joint(session,2,1.5).valid(),"Other flexible inputs rejected");verify();
    const auto saved=motion.capture_pose();const auto poses=motion.poses();
    check(!motion.move_joint(session,2,2.01).valid()&&motion.poses()==poses,"Linear overshoot changed accepted rigid pose");verify();
    check(motion.move_joint(session,0,0).valid()&&motion.restore_pose(session,saved)&&motion.poses()==poses,"Flexible checkpoint lost accepted pose");verify();
    motion.reset();for(std::size_t i=0;i<3;++i)check(motion.flexible_occurrences()[i].motion->coordinate()==0&&
        motion.flexible_occurrences()[i].motion->mesh().vertices==nominal[i],"Flexible Reset did not restore exact nominal vertices");
    // Two instances of one leaf share a slide. The negative ratio reverses
    // the second stop. Intersect both ranges in the slide's own units.
    {
        auto linear=f.doc;auto& driver=linear.mechanisms[0];
        driver.flexibility.resize(2);auto inputs=sources;inputs.resize(2);
        for(int i=0;i<2;++i) {
            auto& link=driver.flexibility[i];link.joint_id=m.joints[2].id;link.ratio=i?-2.:3.;
            inputs[i]={link,leaf.get()};
        }
        AssemblySession slides(linear);PreparedSpatialMotion driven(slides,m.id,inputs);
        const double stop=100*(1-std::cos(rad(30)))/rad(30);
        check(std::abs(*driven.limits(2).lower+stop/3)<1e-10&&std::abs(*driven.limits(2).upper-stop/2)<1e-10,
            "Leaf displacements did not limit the shared slide");
        for(double q:{-stop/3,-3.,0.,6.,stop/2}) {
            check(driven.move_joint(slides,2,q).valid(),"Shared leaf stroke rejected");
            for(int i=0;i<2;++i) {
                const auto& body=*driven.flexible_occurrences()[i].motion;
                const auto p=body.definition().frame.inverse_point(body.moving_attachment().translation);
                const double a=rad(body.coordinate());
                near(p,{a==0?100:100*std::sin(a)/a,q*inputs[i].ratio,0});
            }
        }
        const auto pose=driven.capture_pose();const auto end=driven.flexible_occurrences()[1].motion->mesh().vertices;
        check(!driven.move_joint(slides,2,stop/2+.1).valid()&&end==driven.flexible_occurrences()[1].motion->mesh().vertices,
            "Rejected shared stroke changed a leaf");
        driven.reset();
        check(driven.restore_pose(slides,pose)&&end==driven.flexible_occurrences()[1].motion->mesh().vertices,
            "Checkpoint did not restore both linear and bending coordinates");
    }
    // Part stops must propagate through a rotary coupling, including when its
    // input is dragged on the other side. The three-body geometry stays native.
    auto coupled=f.doc;MechanismCoupling c;c.first_joint=m.joints[0].id;c.second_joint=m.joints[1].id;c.value=-2;
    coupled.mechanisms[0].couplings={c};AssemblySession linked(coupled);PreparedSpatialMotion paired(linked,m.id,sources);
    check(std::abs(*paired.limits(0).lower-rad(-15))<1e-12&&std::abs(*paired.limits(0).upper-rad(30))<1e-12,"Part stop intersection failed across coupled joints");
    check(paired.move_joint(linked,1,rad(-60)).valid(),"Driving coupled follower at Part endpoint failed");
    check(std::abs(paired.flexible_occurrences()[0].motion->coordinate()-60)<1e-9&&
        std::abs(paired.flexible_occurrences()[1].motion->coordinate()-60)<1e-9,"Coupled Part inputs changed sign");
    const auto coupled_pose=paired.poses();check(!paired.move_joint(linked,1,rad(-61)).valid()&&paired.poses()==coupled_pose,"Follower escaped Part stop");
    // A nonzero adopted construction angle is the zero of the Part input.
    // Rotate the complete moving branch so its native bearing pairs still agree.
    auto phased=f.doc;
    for(std::size_t i=1;i<phased.components.size();++i)phased.components[i].placement.rotation_z=30;
    ComponentPlacementReference phase_axis{MateKind::AxisCoincident,f.ref(1,"hinge-z"),f.ref(0,"hinge-z")};
    phased.components[1].placement_references={phase_axis};
    phased.mechanisms[0].joints[0].references.reset();
    phased.mechanisms[0].joints[0].placement_reference=PlacementReferenceBinding{phased.components[1].occurrence_id,phase_axis.id};
    ComponentPlacementReference phase_row{MateKind::PlaneAngle,f.ref(1,"origin:plane:xz"),f.ref(0,"origin:plane:xz")};
    const auto phase_degrees=phased.measure_placement_reference(phase_row);
    check(phase_degrees&&std::abs(std::abs(*phase_degrees)-30)<1e-10,"Adopted flexible phase fixture lost its exact angle");
    phase_row.offset=*phase_degrees;phased.components[1].placement_references.push_back(phase_row);
    phased.mechanisms[0].joints[0].coordinate_reference=PlacementReferenceBinding{phased.components[1].occurrence_id,phase_row.id};
    AssemblySession phase_session(phased);PreparedSpatialMotion phase_motion(phase_session,m.id,sources);
    const auto phase=rad(*phase_degrees);
    check(phase_motion.flexible_occurrences()[0].motion->coordinate()==0&&
        std::abs(*phase_motion.limits(0).lower-(phase+rad(-15)))<1e-12&&
        std::abs(*phase_motion.limits(0).upper-(phase+rad(30)))<1e-12,"Part limits were not relative to the adopted construction angle");
    check(phase_motion.move_joint(phase_session,0,phase+rad(12)).valid()&&
        std::abs(phase_motion.flexible_occurrences()[0].motion->coordinate()-24)<1e-9,"Part deformation included the construction angle");
    phase_motion.reset();check(phase_motion.coordinate(0)==phase&&phase_motion.flexible_occurrences()[0].motion->mesh().vertices==nominal[0],"Nonzero phase Reset lost exact nominal geometry");
    // Invalid source identities, quantities and duplicate Body ownership fail
    // before motion without touching either native document.
    const auto reject_source=[&](std::vector<FlexibleMotionSource> invalid) {
        bool rejected=false;try{PreparedSpatialMotion bad(session,m.id,invalid);}catch(const MotionPreparationError&){rejected=true;}
        check(rejected,"Invalid flexible binding was accepted");
    };
    auto invalid=sources;invalid[0].input_id="lost-input";reject_source(invalid);
    invalid=sources;invalid[0].joint_id=m.joints[2].id;reject_source(invalid);
    invalid=sources;invalid[0].ratio=0;reject_source(invalid);
    invalid=sources;invalid[0].source=spring.get();reject_source(invalid);
    invalid=sources;invalid.push_back(sources[0]);reject_source(invalid);
    check(session.document().serialized()==native&&leaf->document().serialized()==leaf_native&&spring->document().serialized()==spring_native&&
        !session.can_undo()&&!leaf->can_undo()&&!spring->can_undo()&&calculations==kernel::body_calculation_count.load(),
        "Flexible motion changed source documents or invoked material calculation");
    const auto folder=std::filesystem::current_path()/"build/verification/spatial-native-storage-1208";
    const auto file=folder/(f.doc.document_id+"-flexible.asmz");f.doc.save(file);
    auto reopened=AssemblyDocument::load(file,{},false);
    check(reopened.serialized()==native&&reopened.mechanisms[0].flexibility==m.flexibility,"Flexible native save/reopen lost association identities");
    // Occurrence geometry belongs to its native source, not to the Assembly
    // envelope. Hydrate this synthetic bearing packet from the fixture owner.
    for(std::size_t i=0;i<reopened.components.size();++i)reopened.components[i].calculated_source=f.doc.components[i].calculated_source;
    AssemblySession reopened_session(reopened);PreparedSpatialMotion reopened_motion(reopened_session,m.id,sources);
    check(reopened_motion.move_joint(reopened_session,1,rad(12)).valid(),"Reopened flexible association could not prepare");
    auto unavailable=reopened;unavailable.components[1].source_missing=true;
    AssemblySession missing_session(unavailable);bool missing=false;
    try{PreparedSpatialMotion rejected(missing_session,m.id,sources);}catch(const MotionPreparationError& e){missing=e.issue==MotionPreparationIssue::MissingComponent;}
    check(missing&&missing_session.document().mechanisms[0].flexibility==m.flexibility&&
        missing_session.document().components[1].placement==reopened.components[1].placement,"Missing member discarded flexible binding or last placement");
    auto changed=reopened;changed.mechanisms[0].flexibility[0].ratio=-2;reopened_session.commit(changed);
    check(reopened_session.undo()&&reopened_session.document().mechanisms[0].flexibility==m.flexibility&&
        reopened_session.redo()&&reopened_session.document().mechanisms[0].flexibility[0].ratio==-2,"Flexible association Undo/Redo lost definition");
    bool missing_sources=false;try{PreparedSpatialMotion rejected(session,m.id);}catch(const MotionPreparationError& e){missing_sources=e.issue==MotionPreparationIssue::MissingReference;}
    check(missing_sources,"Preparing motion silently ignored authored flexibility");
    auto edited=leaf->document();edited.flexibility[0].name="Changed";leaf->commit_metadata(edited);
    const auto before=motion.poses();check(motion.move_joint(session,0,.1).source_changed&&motion.poses()==before,"Changed Part source retained stale preparation");
    check(leaf->undo()&&!motion.source_current(session),"Part Undo revived stale flexibility preparation");
    // An unbounded deformation can still become geometrically impossible. A
    // failure after an earlier occurrence has moved must restore both of them.
    auto unbounded=spring->document();unbounded.flexibility[0].lower.reset();unbounded.flexibility[0].upper.reset();spring->commit_metadata(unbounded);
    auto atomic_sources=sources;atomic_sources[0].joint_id=m.joints[0].id;atomic_sources[2].ratio=100;
    auto atomic_document=f.doc;atomic_document.mechanisms[0].flexibility[2].ratio=100;
    // The screw's rotary and sliding supports share the same fixed carrier
    // and exact axis; the earlier articulated slider fixture does not.
    atomic_document.mechanisms[0].joints[2].references=MechanismReferencePair{f.ref(3,"hinge-z"),f.ref(0,"hinge-z")};
    MechanismCoupling screw;screw.kind=MechanismCouplingKind::Screw;screw.first_joint=m.joints[0].id;screw.second_joint=m.joints[2].id;screw.value=360;
    atomic_document.mechanisms[0].couplings={screw};
    AssemblySession atomic_session(atomic_document);PreparedSpatialMotion atomic(atomic_session,m.id,atomic_sources);
    check(atomic.move_joint(atomic_session,0,rad(.1)).valid(),"Atomic rollback fixture rejected valid state");
    const auto accepted=atomic.poses();const auto accepted_mesh=atomic.flexible_occurrences()[2].motion->mesh().vertices;
    const auto first_mesh=atomic.flexible_occurrences()[0].motion->mesh().vertices;
    check(!atomic.move_joint(atomic_session,0,rad(-2)).valid()&&atomic.poses()==accepted&&std::abs(atomic.coordinate(2)-.1)<1e-12&&
        atomic.flexible_occurrences()[0].motion->mesh().vertices==first_mesh&&
        atomic.flexible_occurrences()[2].motion->mesh().vertices==accepted_mesh,"Invalid flexible fold did not restore the accepted mechanism state");
    std::cout<<"Flexible spatial inputs: repeated Part isolation, exact native vertex equations, positive/negative ratios, rotary/linear stops, coupled follower, Reset/checkpoint, invalid binding/source, native reopen/Undo/Redo and atomic rollback passed\n";
}
