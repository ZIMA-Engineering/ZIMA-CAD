document::HistoryContainer cnc_herringbone_specimen() {
    auto gear=workspace::create_mech_gear();gear.mech_gear.kind=Kind::Herringbone;
    gear.mech_gear.helix_degrees=25;document::assign_gear_parameter(gear,"gear_width",10);return gear;
}
void cnc_herringbone_drafts() {
    namespace cnc=kernel::gearing::cnc_herringbone;
    const auto calls=kernel::body_calculation_count.load();unsigned cases=0;
    for(unsigned teeth:{12u,20u,40u,60u})for(double beta:{-25.,25.}) {
        auto gear=cnc_herringbone_specimen();gear.mech_gear.teeth=teeth;gear.mech_gear.helix_degrees=beta;
        auto part=document::PartDocument::create_default();static_cast<void>(part.body_history.create_body("CNC herringbone draft"));
        const auto before=part.serialized();const auto start=std::chrono::steady_clock::now();
        const auto draft=workspace::resolve_mech_gear_draft(gear,{});const auto wire=workspace::mech_gear_preview_edges(draft);
        const cnc::Envelope oracle(cnc_herringbone_parameters(gear.mech_gear));
        check(!wire.empty(),"CNC herringbone preview is missing");
        for(const auto& edge:wire)for(const auto& q:edge.points){const double r=std::hypot(q.x,q.y);
            check(std::abs(q.z)<=5+1e-8&&r>=oracle.tool.profile.rf-1e-8&&r<=oracle.tool.profile.ra+1e-8,
                "CNC preview is outside the actual blank or root");}
        const auto next=workspace::prepare_mech_gear(part,gear,{});next.validate_mech_gears();
        check(next.find_container(gear.id+":blank")&&!next.find_container(gear.id+":cut")&&!next.find_container(gear.id+":pattern")&&
            next.sketches.size()==part.sketches.size()+1,"Continuous CNC gear retained an ideal-helix cut or orphan Sketch");
        check(document::load_mech_gear(document::serialize_mech_gear(gear.mech_gear))==gear.mech_gear&&part.serialized()==before,
            "CNC draft changed the source or lost native machining settings");
        auto grooved=gear;grooved.mech_gear.herringbone_groove=true;
        const auto split=workspace::prepare_mech_gear(next,grooved,{});split.validate_mech_gears();
        check(split.find_container(gear.id+":cut")&&split.find_container(gear.id+":pattern"),"Groove conversion lost its ordinary generated children");
        const auto continuous=workspace::prepare_mech_gear(split,gear,{});continuous.validate_mech_gears();
        check(continuous.sketches.size()==next.sketches.size()&&!continuous.find_container(gear.id+":cut"),
            "Restoring continuous CNC gear retained obsolete cutting data");
        const auto dims=document::primitive_parameter_dimensions(*next.find_container(gear.id));
        const auto total=std::ranges::find_if(dims.dimensions,[](const auto& d){return d.reference.semantic_key=="parameter:gear_width";});
        check(total!=dims.dimensions.end()&&total->value==10&&std::abs(total->witness_first.z+5)<1e-8&&
            std::abs(total->witness_second.z-5)<1e-8,"CNC width dimension is not symmetric about XY");
        std::cout<<"CNC draft teeth="<<teeth<<" beta="<<beta<<" edges="<<wire.size()<<" complete_ms="
            <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<std::endl;++cases;
    }
    auto gear=cnc_herringbone_specimen();
    for(const auto* key:{"gear_width","side0_length","side1_length"})for(double width:{10.,14.,8.}) {
        document::assign_gear_parameter(gear,key,width);const double half=std::string(key)=="gear_width"?width/2:width;
        check(gear.feature.sides[0].length==half&&gear.feature.sides[1].length==half,"A width edit moved the symmetry plane");
    }
    for(const auto* key:{"gear_width","side0_length","side1_length","gear_herringbone_transition_width","gear_herringbone_relief_width","gear_herringbone_flank_relief"}) {
        auto locked=gear;locked.value_locks.insert(key);const auto before=locked;bool rejected=false;
        try{document::assign_gear_parameter(locked,key,16);}catch(const std::exception&){rejected=true;}
        check(rejected&&locked==before,"CNC gear bypassed a family lock");
    }
    check(kernel::body_calculation_count.load()==calls,"CNC draft or preview invoked OCCT");
    std::cout<<"PASS CNC herringbone drafts="<<cases<<", native machining, XY dimensions, family locks, groove switching and zero OCCT"<<std::endl;
}
void cnc_herringbone_native() {
    auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("CNC herringbone");
    const auto id=part.document_id;workspace::Workspace live;live.add_part(part,{});kernel::OcctKernel engine;
    auto gear=cnc_herringbone_specimen();gear.placement.x=14;gear.placement.y=-7;gear.placement.z=3;
    gear.placement.rotation_offset_x=31;gear.placement.rotation_offset_y=-23;gear.placement.rotation_offset_z=17;
    const auto start=std::chrono::steady_clock::now();
    check(workspace::commit_mech_gear(live,engine,id,gear),"CNC gear creation failed");auto& state=*live.open_part(id);
    const auto original=state.session.document().serialized();const auto placement=state.session.document().find_container(gear.id)->placement;
    auto changed=*state.session.document().find_container(gear.id);changed.mech_gear.helix_degrees=-25;
    document::assign_gear_parameter(changed,"gear_width",12);
    document::assign_gear_parameter(changed,"gear_herringbone_transition_width",9.5);
    document::assign_gear_parameter(changed,"gear_herringbone_relief_width",13);
    document::assign_gear_parameter(changed,"gear_herringbone_flank_relief",.35);
    check(workspace::commit_mech_gear(live,engine,id,changed),"Changed CNC machining did not commit");
    const auto& doc=state.session.document();doc.validate_mech_gears();
    check(doc.reference_errors.empty()&&doc.find_container(gear.id)->placement==placement&&
        state.session.calculated_boundaries().back().calculation_errors.empty(),"CNC machining edit changed placement or failed");
    auto result=state.session.calculated_boundaries().back().body_boundaries.at(body).back();engine.ensure_body_properties(result);
    const auto shape=kernel::read_calculated_body_shape(result);check(BRepCheck_Analyzer(shape).IsValid()&&result.volume>0,"Invalid native CNC gear");
    const auto before=doc.serialized();const auto revision=state.session.revision();const auto calls=kernel::body_calculation_count.load();
    check(!workspace::commit_mech_gear(live,engine,id,*doc.find_container(gear.id))&&state.session.revision()==revision&&
        kernel::body_calculation_count.load()==calls,"Unchanged CNC gear committed or recalculated");
    check(state.session.undo()&&state.session.document().serialized()==original&&state.session.redo()&&state.session.document().serialized()==before,
        "CNC parameter Undo/Redo did not restore the whole native definition");
    const auto file=std::filesystem::path("build/verification/cnc-herringbone-native-1211/native-edited.prtz");
    std::filesystem::create_directories(file.parent_path());state.session.document().save(file,state.session.calculated_boundaries());
    std::vector<kernel::BodyResult> cache;auto reopened=document::PartDocument::load(file,&cache);
    check(kernel::body_calculation_count.load()==calls&&reopened.serialized().at("history")==before.at("history")&&
        !cache.empty()&&cache.back().calculation_errors.empty(),"CNC Save/reopen recalculated or lost its native cache");
    kernel::OcctKernel cold;auto replay=workspace::calculate_part_with_resolved_references(cold,reopened);
    check(!replay.empty()&&replay.back().calculation_errors.empty(),"Native CNC cold regeneration failed");
    auto material=replay.back().body_boundaries.at(body).back();cold.ensure_body_properties(material);near(material.volume,result.volume,result.volume*1e-9);
    const auto refs=[](const auto& mesh){std::set<std::pair<std::string,std::string>> ids;
        for(const auto& r:mesh.triangle_references)ids.insert({r.owner_id,r.semantic_key});
        for(const auto& e:mesh.original_references.edges)ids.insert({e.reference.owner_id,e.reference.semantic_key});return ids;};
    check(refs(material.mesh)==refs(result.mesh),"Native CNC cold regeneration changed reference identities");
    auto invalid=changed;invalid.mech_gear.herringbone_relief_width=1;
    workspace::ModelingConfirmation confirmation;std::uint64_t failure_calls=0;
    for(bool first:{true,false}) {
        workspace::ModelingConfirmationAttempt attempt(confirmation,live,id);bool rejected=false;
        try{static_cast<void>(workspace::commit_mech_gear(live,engine,id,invalid));}catch(const std::exception&){rejected=true;}
        check(rejected==first,"Invalid CNC machining bypassed failed confirmation");
        if(first){check(state.session.document().serialized()==before,"Failed CNC draft changed the document");failure_calls=kernel::body_calculation_count.load();}
        else check(kernel::body_calculation_count.load()==failure_calls,"Acknowledged CNC failure recalculated");
    }
    check(state.session.document().reference_errors.contains(gear.id)&&state.session.undo()&&state.session.document().serialized()==before,
        "Unresolved CNC definition or its Undo failed");
    std::cout<<std::setprecision(17)<<"PASS CNC native creation/edit, placement, unchanged OK, Undo/Redo, Save/reopen, stable references and failed confirmation; volume="
        <<result.volume<<" elapsed="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<std::endl;
}
