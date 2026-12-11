document::HistoryContainer face_milled_specimen(bool bevel,bool wheel) {
    auto gear=workspace::create_mech_gear();auto& g=gear.mech_gear;
    g.kind=bevel?Kind::SpiralBevel:Kind::Hypoid;g.module=bevel?2:2.96179995294723;
    g.teeth=bevel?20:5;g.mating_teeth=bevel?40:96;g.helix_degrees=bevel?35:65;
    g.cutter_depth=1.75;g.cutter_radius=.38;g.face_mill_offset=bevel?0:90;
    g.face_mill_radius=bevel?50:95.25;g.face_mill_point_width=bevel?1.5:2.1;
    if(wheel)document::assign_gear_parameter(gear,"gear_face_milled_wheel",1);
    for(auto& side:gear.feature.sides){side.operation=document::FeatureSideOperation::Extrusion;side.length=2.5;}
    return gear;
}
void face_milled_drafts() {
    const auto calls=kernel::body_calculation_count.load();unsigned cases=0;
    for(bool bevel:{false,true})for(bool wheel:{false,true})for(bool left:{false,true}) {
        auto gear=face_milled_specimen(bevel,wheel);if(left)gear.mech_gear.helix_degrees*=-1;
        auto part=document::PartDocument::create_default();static_cast<void>(part.body_history.create_body("Face-milled draft"));
        const auto start=std::chrono::steady_clock::now();
        const auto draft=workspace::resolve_mech_gear_draft(gear,{});
        const auto preview=workspace::mech_gear_preview_edges(draft);
        check(!preview.empty(),"Face-milled preview is empty");
        const kernel::gearing::FaceMilledGearDomain d(face_milled_parameters(gear.mech_gear),wheel,2.5,2.5);
        for(const auto& edge:preview)for(const auto& q:edge.points){
            const double r=std::hypot(q.x,q.y),z=q.z+d.axis_origin;
            const double s=r*std::sin(d.delta)+z*std::cos(d.delta)-d.radius,h=r*std::cos(d.delta)-z*std::sin(d.delta);
            check(s>=-2.5-1e-7&&s<=2.5+1e-7&&h<=d.envelope.pitch.addendum[wheel]+1e-7&&
                h>=-d.envelope.pitch.dedendum[wheel]-1e-7,"Face-milled preview leaves its authored normal-section blank");
        }
        auto prepared=workspace::prepare_mech_gear(part,gear,{});prepared.validate_mech_gears();
        const auto& child=*prepared.find_container(gear.id+":blank");
        check(child.feature.sides[0].operation==document::FeatureSideOperation::Revolution&&
            !prepared.find_container(gear.id+":cut")&&!prepared.find_container(gear.id+":pattern"),"Face-milled native ownership is inconsistent");
        check(document::load_mech_gear(document::serialize_mech_gear(gear.mech_gear))==gear.mech_gear,"Face-milled parameters did not round-trip");
        const auto pitch=document::gear_pitch_centerline(*prepared.find_container(gear.id));
        near(*pitch.edges.front().measured_length,2*pi*(wheel?d.envelope.pitch.rm2:d.envelope.pitch.rm1),1e-8);
        const auto dims=document::primitive_parameter_dimensions(*prepared.find_container(gear.id));
        for(const auto& dim:dims.dimensions)if(dim.kind==kernel::ViewerDimensionKind::Angular){
            const auto a=kernel::dimension_unit(kernel::dimension_sub(dim.line_first,dim.witness_first));
            const auto b=kernel::dimension_unit(kernel::dimension_sub(dim.line_second,dim.witness_first));
            near(kernel::dimension_dot(a,b),std::cos(dim.value*pi/180),1e-8);
            near(kernel::dimension_dot(a,dim.plane_normal),0,1e-8);near(kernel::dimension_dot(b,dim.plane_normal),0,1e-8);
        }
        std::cout<<"face-milled-draft bevel="<<bevel<<" wheel="<<wheel<<" left="<<left<<" edges="<<preview.size()
            <<" complete_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<std::endl;++cases;
    }
    check(kernel::body_calculation_count.load()==calls,"Face-milled drafts invoked OCCT");
    std::cout<<"PASS face-milled drafts="<<cases<<", normal-section boundaries, dimensions, native ownership, zero OCCT"<<std::endl;
}
void face_milled_native(bool bevel) {
    const auto directory=std::filesystem::path("build/verification/face-milled-native-1211");std::filesystem::create_directories(directory);
    for(bool wheel:{false,true}) {
        auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Face-milled gear");
        const auto id=part.document_id;workspace::Workspace live;live.add_part(part,{});kernel::OcctKernel engine;
        auto gear=face_milled_specimen(bevel,wheel);const auto start=std::chrono::steady_clock::now();
        std::cout<<"begin face-milled native bevel="<<bevel<<" wheel="<<wheel<<std::endl;
        check(workspace::commit_mech_gear(live,engine,id,gear),"Face-milled gear did not commit");
        auto& state=*live.open_part(id);const auto& doc=state.session.document();doc.validate_mech_gears();
        check(doc.reference_errors.empty()&&!state.session.calculated_boundaries().empty()&&
            state.session.calculated_boundaries().back().calculation_errors.empty(),"Native face-milled material failed");
        auto result=state.session.calculated_boundaries().back().body_boundaries.at(body).back();engine.ensure_body_properties(result);
        const auto shape=kernel::read_calculated_body_shape(result);check(BRepCheck_Analyzer(shape).IsValid()&&result.volume>0,"Invalid native face-milled solid");
        const auto file=directory/((bevel?std::string("bevel"):std::string("hypoid"))+(wheel?"-wheel.prtz":"-pinion.prtz"));
        doc.save(file,state.session.calculated_boundaries());
        std::vector<kernel::BodyResult> cache;const auto calls=kernel::body_calculation_count.load();
        auto reopened=document::PartDocument::load(file,&cache);
        check(kernel::body_calculation_count.load()==calls&&reopened.serialized().at("history")==doc.serialized().at("history")&&
            !cache.empty()&&cache.back().calculation_errors.empty(),"Face-milled readback recalculated or lost its native definition/cache");
        const auto revision=state.session.revision();const auto before=doc.serialized();
        check(!workspace::commit_mech_gear(live,engine,id,*doc.find_container(gear.id))&&
            kernel::body_calculation_count.load()==calls&&state.session.revision()==revision,"Unchanged face-milled OK changed model/calculated material");
        check(state.session.undo()&&!state.session.document().find_container(gear.id)&&state.session.redo()&&
            state.session.document().serialized()==before,"Face-milled creation Undo/Redo failed");
        if(bevel&&!wheel) {
            kernel::OcctKernel cold;auto regenerated=workspace::calculate_part_with_resolved_references(cold,reopened);
            check(!regenerated.empty()&&regenerated.back().calculation_errors.empty(),"Cold native face-milled regeneration failed");
            auto replay=regenerated.back().body_boundaries.at(body).back();cold.ensure_body_properties(replay);
            near(replay.volume,result.volume,1e-8*result.volume);
            const auto refs=[](const auto& mesh){std::set<std::pair<std::string,std::string>> ids;
                for(const auto& r:mesh.triangle_references)ids.insert({r.owner_id,r.semantic_key});
                for(const auto& e:mesh.original_references.edges)ids.insert({e.reference.owner_id,e.reference.semantic_key});return ids;};
            check(refs(replay.mesh)==refs(result.mesh),"Native face-milled cold regeneration changed reference identities");
        }
        auto invalid=*state.session.document().find_container(gear.id);invalid.feature.sides[1].length=10000;
        workspace::ModelingConfirmation confirmation;std::uint64_t failure_calls=0;
        for(bool first:{true,false}) {
            workspace::ModelingConfirmationAttempt attempt(confirmation,live,id);bool rejected=false;
            try{static_cast<void>(workspace::commit_mech_gear(live,engine,id,invalid));}catch(const std::exception&){rejected=true;}
            check(rejected==first,"Invalid face-milled domain bypassed failed confirmation");
            if(first){check(state.session.document().serialized()==before,"Failed face-milled draft changed native state");failure_calls=kernel::body_calculation_count.load();}
            else check(kernel::body_calculation_count.load()==failure_calls,"Acknowledged face-milled failure recalculated");
        }
        check(state.session.document().reference_errors.contains(gear.id)&&state.session.undo()&&state.session.document().serialized()==before,
            "Face-milled unresolved definition or its Undo failed");
        std::cout<<std::setprecision(17)<<"PASS face-milled native bevel="<<bevel<<" wheel="<<wheel<<" volume="<<result.volume
            <<" fixture_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<std::endl;
    }
}
void face_milled_pairs() {
    for(bool bevel:{false,true}) {
        const auto parameters=face_milled_parameters(face_milled_specimen(bevel,false).mech_gear);
        const kernel::gearing::HypoidPitch pitch(parameters);std::array<TopoDS_Shape,2> shapes;
        const auto calls=kernel::body_calculation_count.load();
        for(unsigned member=0;member<2;++member) {
            const auto file=std::filesystem::path("build/verification/face-milled-native-1211")/
                ((bevel?std::string("bevel"):std::string("hypoid"))+(member?"-wheel.prtz":"-pinion.prtz"));
            std::vector<kernel::BodyResult> cache;const auto doc=document::PartDocument::load(file,&cache);
            check(!cache.empty()&&cache.back().calculation_errors.empty(),"Native face-milled pair cache unavailable");
            const auto gear=std::ranges::find(doc.history,document::FeatureKind::MechGear,&document::HistoryContainer::feature_kind);
            check(gear!=doc.history.end()&&face_milled_parameters(gear->mech_gear)==parameters&&gear->mech_gear.face_milled_wheel==bool(member),
                "Native pair files do not describe the same generating cutter");
            const auto* body=doc.body_owner_for_object(gear->id);
            shapes[member]=kernel::read_calculated_body_shape(cache.back().body_boundaries.at(body->scope.id).back());
        }
        check(kernel::body_calculation_count.load()==calls,"Pair readback regenerated material");
        const auto placed=[&](unsigned member,double phase){
            const auto& f=pitch.frame[member];const auto& a=pitch.apex[member];
            const double axis_origin=(member?pitch.R2:pitch.R1)*std::cos(member?pitch.delta2:pitch.delta1);
            gp_Trsf world;world.SetValues(f[0][0],f[1][0],f[2][0],a[0]+f[2][0]*axis_origin,
                f[0][1],f[1][1],f[2][1],a[1]+f[2][1]*axis_origin,f[0][2],f[1][2],f[2][2],a[2]+f[2][2]*axis_origin);
            gp_Trsf rotation;rotation.SetRotation(gp_Ax1(gp_Pnt(0,0,0),gp_Dir(0,0,1)),phase);
            return BRepBuilderAPI_Transform(shapes[member],world*rotation,true).Shape();
        };
        const auto overlap=[&](double psi,double error) {
            const auto a=placed(0,pitch.ratio[0]*psi+error),b=placed(1,pitch.ratio[1]*psi);
            BRepAlgoAPI_Common common;NCollection_List<TopoDS_Shape> first,second;first.Append(a);second.Append(b);
            common.SetArguments(first);common.SetTools(second);common.SetNonDestructive(true);common.SetFuzzyValue(1e-7);common.Build();
            check(common.IsDone()&&!common.HasErrors(),"Native face-milled pair intersection failed");
            GProp_GProps mass;BRepGProp::VolumeProperties(common.Shape(),mass);return std::abs(mass.Mass());
        };
        // A small explicit volume budget is stricter than the surface-error
        // times full working-flank area. It is not a zero-clearance guarantee.
        const double budget=1e-4*std::pow(parameters.module,3);double worst=0;
        for(int sample=-8;sample<=8;++sample) {
            const double psi=sample*pi/(8*parameters.wheel_teeth*pitch.ratio[1]);
            const double volume=overlap(psi,0);worst=std::max(worst,volume);
            std::cout<<"face-milled-pair bevel="<<bevel<<" sample="<<sample<<" overlap="<<volume<<std::endl;
            check(volume<budget,"Native conjugate pair exceeds its interference volume budget");
        }
        const double wrong=overlap(0,.03);
        check(wrong>100*budget,"Face-milled pair negative control did not detect wrong tooth phase");
        std::cout<<"PASS face-milled pair bevel="<<bevel<<" maximum_overlap="<<worst<<" budget="<<budget<<" wrong_phase_overlap="<<wrong<<std::endl;
    }
}
