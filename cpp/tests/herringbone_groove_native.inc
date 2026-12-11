void herringbone_groove_native() {
    for(double beta:{25.,-25.})for(double gap:{2.,4.}) {
        auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Grooved gear");
        const auto id=part.document_id;workspace::Workspace live;live.add_part(part,{});kernel::OcctKernel engine;
        auto gear=workspace::create_mech_gear();gear.mech_gear.kind=Kind::Herringbone;gear.mech_gear.helix_degrees=beta;
        document::assign_gear_parameter(gear,"gear_width",10);
        gear.mech_gear.kind=Kind::External; // Constant helical section gives the independent volume per unit width.
        const auto start=std::chrono::steady_clock::now();
        check(workspace::commit_mech_gear(live,engine,id,gear),"Reference helical gear did not commit");
        auto& state=*live.open_part(id);auto baseline=state.session.calculated_boundaries().back().body_boundaries.at(body).back();
        engine.ensure_body_properties(baseline);gear=*state.session.document().find_container(gear.id);
        gear.mech_gear.kind=Kind::Herringbone;
        document::assign_gear_parameter(gear,"gear_herringbone_groove",1);
        document::assign_gear_parameter(gear,"gear_herringbone_groove_width",gap);
        document::assign_gear_parameter(gear,"gear_herringbone_groove_depth",.5);
        if(gap==4){gear.placement.x=14;gear.placement.y=-7;gear.placement.z=3;
            gear.placement.rotation_x=31;gear.placement.rotation_y=-23;gear.placement.rotation_z=17;}
        const auto calls=kernel::body_calculation_count.load();
        const auto draft=workspace::resolve_mech_gear_draft(gear,{});const auto preview=workspace::mech_gear_preview_edges(draft);
        check(!preview.empty()&&kernel::body_calculation_count.load()==calls,"Groove preview calculated material");
        const auto& p=draft.parent.placement;const auto frame=kernel::annotation_frame({p.x,p.y,p.z},{p.rotation_x,p.rotation_y,p.rotation_z});
        for(const auto& edge:preview)for(const auto& point:edge.points) {
            const auto v=kernel::dimension_sub(point,frame.origin);const double z=kernel::dimension_dot(v,frame.axes[2]);
            check(std::abs(z)>=gap/2-1e-8,"Tooth preview crosses the central groove");
        }
        check(workspace::commit_mech_gear(live,engine,id,gear),"Grooved gear did not commit");
        const auto& doc=state.session.document();doc.validate_mech_gears();
        check(doc.reference_errors.empty()&&state.session.calculated_boundaries().back().calculation_errors.empty(),"Groove material failed");
        auto result=state.session.calculated_boundaries().back().body_boundaries.at(body).back();engine.ensure_body_properties(result);
        const auto shape=kernel::read_calculated_body_shape(result);check(BRepCheck_Analyzer(shape).IsValid(),"Invalid grooved solid");
        unsigned solids=0;for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())++solids;
        check(solids==1,"Groove separated the gear core");
        const Profile profile(gear.mech_gear);const double radius=profile.rf-.5;
        const double expected=baseline.volume*(10-gap)/10+pi*radius*radius*gap;
        near(result.volume,expected,expected*2e-6);
        // Inspect the exact midpoint section through points in the persisted placed frame.
        for(double r:{radius-.1,radius+.1})for(double angle:{0.,.4,1.7,3.8}) {
            auto q=kernel::dimension_add(frame.origin,kernel::dimension_add(kernel::dimension_scale(frame.axes[0],r*std::cos(angle)),
                kernel::dimension_scale(frame.axes[1],r*std::sin(angle))));
            BRepClass3d_SolidClassifier classifier(shape,gp_Pnt(q.x,q.y,q.z),1e-7);
            check(classifier.State()==(r<radius?TopAbs_IN:TopAbs_OUT),"Groove midpoint material differs from its authored core");
        }
        const auto file=std::filesystem::path("build/verification/herringbone-groove-native-1211")/
            (std::to_string(int(beta))+"-"+std::to_string(int(gap))+".prtz");
        std::filesystem::create_directories(file.parent_path());doc.save(file,state.session.calculated_boundaries());
        std::vector<kernel::BodyResult> cached;const auto before_load=kernel::body_calculation_count.load();auto reopened=document::PartDocument::load(file,&cached);
        check(reopened.find_container(gear.id)->mech_gear==gear.mech_gear&&!cached.empty()&&
            kernel::body_calculation_count.load()==before_load,"Groove definition/cache did not round-trip");
        const auto revision=state.session.revision();check(!workspace::commit_mech_gear(live,engine,id,*doc.find_container(gear.id))&&
            kernel::body_calculation_count.load()==before_load&&state.session.revision()==revision,"Unchanged groove OK regenerated");
        check(state.session.undo()&&!state.session.document().find_container(gear.id)->mech_gear.herringbone_groove&&
            state.session.redo()&&state.session.document().find_container(gear.id)->mech_gear.herringbone_groove,"Groove Undo/Redo failed");
        if(beta==25&&gap==2) {
            kernel::OcctKernel cold;auto replay=workspace::calculate_part_with_resolved_references(cold,reopened);
            check(!replay.empty()&&replay.back().calculation_errors.empty(),"Groove cold regeneration failed");
            auto material=replay.back().body_boundaries.at(body).back();cold.ensure_body_properties(material);near(material.volume,result.volume,result.volume*1e-8);
            const auto identities=[](const auto& mesh){std::set<std::pair<std::string,std::string>> ids;
                for(const auto& r:mesh.triangle_references)ids.insert({r.owner_id,r.semantic_key});
                for(const auto& e:mesh.original_references.edges)ids.insert({e.reference.owner_id,e.reference.semantic_key});return ids;};
            check(identities(material.mesh)==identities(result.mesh),"Groove cold regeneration changed reference identities");
        }
        auto invalid=gear;invalid.mech_gear.herringbone_groove_width=10;
        bool rejected=false;try{static_cast<void>(workspace::prepare_mech_gear(state.session.document(),invalid,{}));}catch(const std::exception&){rejected=true;}
        check(rejected&&state.session.document().find_container(gear.id)->mech_gear==gear.mech_gear,"Impossible groove altered the document");
        std::cout<<"PASS central groove beta="<<beta<<" gap="<<gap<<" volume="<<result.volume<<" expected="<<expected
            <<" fixture_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<std::endl;
    }
}
