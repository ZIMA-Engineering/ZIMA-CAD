void compound_input_case() {
    kernel::OcctKernel engine;
    auto part=document::PartDocument::create_default();
    const auto body=part.body_history.create_body("Compound input specimen");
    auto sketch=sketcher::Sketch::create_default();
    static_cast<void>(sketch.add_circle(0,0,15));
    auto stock=document::PartDocument::create_feature_container(sketch.id);
    stock.feature.sides[0].length=120;sketch.owner_container_id=stock.id;
    part.history.push_back(stock);part.sketches.push_back(sketch);
    part.insert_history_entry(document::PartHistoryKind::Feature,stock.id);
    auto cache=workspace::calculate_part_with_resolved_references(engine,part);
    workspace::Workspace live;const auto id=part.document_id;live.add_part(part,cache);
    auto& session=live.open_part(id)->session;
    const auto compound_volume=[&](const std::vector<kernel::BodyResult>& boundaries) {
        check(!boundaries.empty()&&boundaries.back().calculation_errors.empty(),"Compound calculation failed");
        GProp_GProps properties;
        BRepGProp::VolumeProperties(kernel::read_calculated_body_shape(boundaries.back().body_outputs.at(body)),properties,1.e-12);
        return properties.Mass();
    };
    const auto input=[&]{return workspace::calculated_operation_input(
        session.document(),session.calculated_boundaries(),{})->mesh.original_references;};
    const auto refs=input();
    kernel::FaceReference cylinder,start,end;
    for(const auto& ref:refs.triangle_references)if(ref.surface&&ref.owner_id==stock.id) {
        if(ref.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder&&!cylinder.valid())cylinder=ref;
        if(ref.surface->kind==kernel::SurfaceGeometry::Kind::Plane) {
            auto& selected=std::abs(ref.surface->origin.z)<1e-7?start:end;
            if(!selected.valid())selected=ref;
        }
    }
    check(cylinder.valid()&&start.valid()&&end.valid(),"Compound input source is incomplete");
    auto spline=workspace::create_mech_spline();spline.placement.z=60;
    document::ConstructionReference axis,plane;
    axis.owner_id=cylinder.owner_id;axis.semantic_key=cylinder.semantic_key;axis.use_axis=true;
    // Keep the spline on the far half, leaving independent material for the
    // downstream tools. Exact cylindrical parameterization may point backwards.
    axis.flip=cylinder.surface->axis.z<0;
    axis.orientation_role=document::placement_position_only_role;
    plane.owner_id=start.owner_id;plane.semantic_key=start.semantic_key;plane.supports_offset=true;
    plane.orientation_role=document::placement_position_only_role;
    plane.offset=*document::measure_placement_reference_value(plane,{axis,plane},refs,{0,0,60});
    spline.placement.references={axis,plane};
    const auto spline_direction=workspace::resolve_mech_spline_draft(spline,refs).section.normal();
    spline.feature.sides[0].length=30;
    document::ExtrusionParameters::EndTarget target;target.reference=spline_direction.z>0?end:start;
    spline.feature.sides[1].operation=document::FeatureSideOperation::None;
    std::cout<<"Compound input: spline confirmation"<<std::endl;
    check(workspace::commit_mech_spline(live,engine,id,spline),"Compound input spline failed");
    spline=*session.document().find_container(spline.id);
    spline.feature.sides[0].extrusion_extent=document::EndCondition::UpTo;
    spline.feature.sides[0].targets={target};
    std::cout<<"Compound input: spline Up To edit"<<std::endl;
    check(workspace::commit_mech_spline(live,engine,id,spline),"Compound input spline Up To failed");
    auto keyway=workspace::create_mech_keyway();keyway.mech_keyway.support=cylinder;
    keyway.mech_keyway.axial_direction=cylinder.surface->axis.z<0?-1:1;
    keyway.mech_keyway.length=15;
    workspace::initialize_mech_keyway_placement(keyway,input(),start);
    auto& axial=keyway.placement.references.at(1);
    axial.offset=*document::measure_placement_reference_value(axial,keyway.placement.references,input(),{15,0,25});
    check(document::resolve_placement(keyway.placement,input()),"Compound input keyway placement failed");
    std::cout<<"Compound input: keyway confirmation"<<std::endl;
    check(workspace::commit_mech_keyway(live,engine,id,keyway),"Keyway after spline did not converge");
    const auto before_volume=compound_volume(session.calculated_boundaries());
    auto groove=document::create_mech_groove();groove.placement.z=10;
    plane.offset=*document::measure_placement_reference_value(plane,{axis,plane},input(),{0,0,10});
    groove.placement.references={axis,plane};
    groove.mech_groove.width=2;groove.mech_groove.depth=1;
    for(double depth:{1.,1.2,.8}) {
        std::cout<<"Compound input: groove depth "<<depth<<std::endl;
        groove.mech_groove.depth=depth;
        check(workspace::commit_mech_groove(live,engine,id,groove),"Groove after compound mechanics did not converge");
        groove=*session.document().find_container(groove.id);
        std::cout<<std::setprecision(17)<<"Compound removed volume: "<<before_volume-compound_volume(session.calculated_boundaries())
            <<", expected "<<removed(groove.mech_groove)<<std::endl;
        near(compound_volume(session.calculated_boundaries()),before_volume-removed(groove.mech_groove),
            "Groove after compound mechanics removed incorrect material");
        check(session.undo()&&session.redo(),"Compound downstream Groove Undo/Redo failed");
    }
    QTemporaryDir directory("build/groove-compound-XXXXXX");check(directory.isValid(),"Compound fixture directory failed");
    const auto file=std::filesystem::path(directory.path().toStdString())/"compound.prtz";
    session.document().save(file,session.calculated_boundaries());
    auto reopened=document::PartDocument::load(file);
    kernel::OcctKernel fresh;
    std::cout<<"Compound input: cold regeneration"<<std::endl;
    const auto cold=workspace::calculate_part_with_resolved_references(fresh,reopened);
    near(compound_volume(cold),before_volume-removed(groove.mech_groove),"Compound downstream cold replay changed material");
    check(reopened.find_container(groove.id)->placement==groove.placement,
        "Compound downstream cold replay changed the selected references or frame");
    material_probes(cold.back(),body,*reopened.find_container(groove.id));
}
