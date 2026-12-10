void periodic_input_case() {
    auto part=document::PartDocument::create_default();
    const auto body=part.body_history.create_body("Periodic cylinder");
    auto profile=sketcher::Sketch::create_default();static_cast<void>(profile.add_circle(0,0,20));
    auto stock=document::PartDocument::create_feature_container(profile.id);
    stock.feature.sides[0].length=100;stock.feature.symmetric=true;
    stock.placement.rotation_x=stock.placement.absolute_rotation_x=stock.placement.rotation_offset_x=-90;
    profile.owner_container_id=stock.id;part.history.push_back(stock);part.sketches.push_back(profile);
    part.insert_history_entry(document::PartHistoryKind::Feature,stock.id);
    auto shoulder_profile=sketcher::Sketch::create_default();static_cast<void>(shoulder_profile.add_circle(0,0,19));
    auto shoulder=document::PartDocument::create_feature_container(shoulder_profile.id);
    shoulder.feature.sides[0].length=80;shoulder.placement=stock.placement;shoulder.placement.y=100;
    shoulder_profile.owner_container_id=shoulder.id;part.history.push_back(shoulder);part.sketches.push_back(shoulder_profile);
    part.insert_history_entry(document::PartHistoryKind::Feature,shoulder.id);
    kernel::OcctKernel source;auto input=workspace::calculate_part_with_resolved_references(source,part);
    {
        workspace::Workspace live;live.add_part(part,input);auto& session=live.open_part(part.document_id)->session;
        const auto& refs=workspace::calculated_operation_input(part,input,{})->mesh.original_references;
        kernel::FaceReference cylinder,cap;
        for(const auto& ref:refs.triangle_references)if(ref.surface) {
            if(ref.owner_id==stock.id&&ref.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder&&ref.surface->axis.y<0)cylinder=ref;
            if(ref.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&ref.surface->origin.y<-90)cap=ref;
        }
        check(cylinder.valid()&&cap.valid(),"Periodic fixture faces unavailable");
        auto keyway=workspace::create_mech_keyway();keyway.mech_keyway.support=cylinder;
        keyway.mech_keyway.length=45;keyway.mech_keyway.axial_direction=-1;
        workspace::initialize_mech_keyway_placement(keyway,refs,cap);
        auto& axial=keyway.placement.references.at(1);
        axial.offset=*document::measure_placement_reference_value(axial,keyway.placement.references,refs,{0,0,20});
        check(workspace::commit_mech_keyway(live,source,part.document_id,keyway),"Periodic fixture keyway failed");
        part=session.document();input=session.calculated_boundaries();
    }
    const double initial_volume=volume(input,body);
    const auto refs=workspace::calculated_operation_input(part,input,{})->mesh.original_references;
    kernel::FaceReference cylinder,cap;
    for(const auto& ref:refs.triangle_references)if(ref.surface) {
        if(ref.owner_id==stock.id&&ref.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder&&ref.surface->axis.y<0)cylinder=ref;
        if(ref.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&ref.surface->origin.y<-90)cap=ref;
    }
    auto groove=document::create_mech_groove();groove.placement.y=64;
    document::ConstructionReference axis,plane;
    axis.owner_id=cylinder.owner_id;axis.semantic_key=cylinder.semantic_key;axis.use_axis=true;
    axis.orientation_role=document::placement_position_only_role;
    plane.owner_id=cap.owner_id;plane.semantic_key=cap.semantic_key;plane.supports_offset=true;
    plane.orientation_role=document::placement_position_only_role;
    plane.offset=*document::measure_placement_reference_value(plane,{axis,plane},refs,{0,64,0});
    groove.placement.references={axis,plane};groove.mech_groove.width=2;groove.mech_groove.depth=1;
    workspace::Workspace live;live.add_part(part,input);kernel::OcctKernel restored;
    check(workspace::commit_mech_groove(live,restored,part.document_id,groove),"Periodic groove failed");
    const auto result=live.open_part(part.document_id)->session.calculated_boundaries();
    part=live.open_part(part.document_id)->session.document();
    std::cout<<"periodic initial="<<std::setprecision(17)<<initial_volume<<" result="<<volume(result,body)<<" removed="<<initial_volume-volume(result,body)<<std::endl;
    kernel::OcctKernel cold;const auto replay=workspace::calculate_part_with_resolved_references(cold,part);
    std::cout<<"periodic cold="<<volume(replay,body)<<std::endl;
    near(volume(result,body),initial_volume-std::numbers::pi*(400-361)*2,"Periodic restored cylinder cut lost remote material");
    near(volume(replay,body),volume(result,body),"Cold periodic groove differs from restored input");
    QTemporaryDir directory;check(directory.isValid(),"Periodic fixture directory unavailable");
    const auto path=std::filesystem::path(directory.path().toStdString())/"periodic.prtz";
    part.save(path,result);std::vector<kernel::BodyResult> saved;
    auto reopened=document::PartDocument::load(path,&saved);
    near(volume(saved,body),volume(result,body),"Periodic save/reopen changed material");
    workspace::Workspace reopened_workspace;reopened_workspace.add_part(reopened,saved);
    auto& session=reopened_workspace.open_part(reopened.document_id)->session;
    kernel::OcctKernel restarted;
    const auto original_refs=session.document().find_container(groove.id)->placement.references;
    for(double depth:{.8,1.2,1.}) {
        auto changed=*session.document().find_container(groove.id);changed.mech_groove.depth=depth;
        check(workspace::commit_mech_groove(reopened_workspace,restarted,reopened.document_id,changed),"Periodic groove edit did not commit");
        changed=*session.document().find_container(groove.id);
        near(volume(session.calculated_boundaries(),body),initial_volume-removed(changed.mech_groove),"Periodic groove edit lost remote shaft material");
        check(changed.placement.references==original_refs,"Periodic groove changed source references");
        material_probes(session.calculated_boundaries().back(),body,changed);
        const auto shape=kernel::read_calculated_body_shape(session.calculated_boundaries().back().body_outputs.at(body));
        Bnd_Box bounds;BRepBndLib::AddOptimal(shape,bounds,false,false);
        double x,y,z,xx,yy,zz;bounds.Get(x,y,z,xx,yy,zz);
        near(y,-100,"Periodic groove removed the opposite shaft end");near(yy,180,"Periodic groove changed the shoulder end");
        check(session.undo()&&session.redo(),"Periodic groove Undo/Redo failed");
        near(volume(session.calculated_boundaries(),body),initial_volume-removed(changed.mech_groove),"Periodic Redo changed material");
    }
    std::cout<<"Periodic cylinder serialization, groove edits, persistence and Undo/Redo passed\n";
}
