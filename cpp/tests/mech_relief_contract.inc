void verify_relief(kernel::OcctKernel& engine,const document::PartDocument& part,
    const std::vector<kernel::BodyResult>& cache,const std::string& body,document::HistoryContainer value,
    const kernel::ViewerReferenceGeometry& refs) {
    const auto calls=kernel::body_calculation_count.load();
    value=document::resolve_mech_groove_draft(value,refs);
    const auto& p=value.mech_groove;
    check(!document::mech_groove_preview_edges(value).empty(),"Missing relief preview");
    check(calls==kernel::body_calculation_count.load(),"Relief preview calculated material");
    workspace::Workspace live;live.add_part(part,cache);
    const auto id=part.document_id;
    check(workspace::commit_mech_groove(live,engine,id,value),"Relief did not commit");
    auto& session=live.open_part(id)->session;
    const auto removed=volume(cache,body)-volume(session.calculated_boundaries(),body);
    check(removed>1.e-6,"Relief did not remove material");
    auto shape=kernel::read_calculated_body_shape(session.calculated_boundaries().back().body_outputs.at(body));
    check(BRepCheck_Analyzer(shape).IsValid(),"Invalid relief solid");
    const bool straight=p.profile==document::GrooveProfile::ReliefE;
    if(straight) {
        const double a=27.5*std::numbers::pi/180;
        // Cutter area minus the common triangular opening between the flanks.
        const double area=p.width*p.depth+std::numbers::pi*p.radius*p.radius/2-p.radius*p.radius/std::tan(a);
        near(removed,area*p.length,"Incorrect dovetail removal");
    }
    const auto saved=session.document().serialized();
    check(session.undo()&&!session.document().find_container(value.id),"Relief creation Undo failed");
    check(session.redo()&&session.document().serialized()==saved,"Relief creation Redo failed");
    auto edit=*session.document().find_container(value.id);
    const auto before=kernel::body_calculation_count.load();
    check(!workspace::commit_mech_groove(live,engine,id,edit)&&before==kernel::body_calculation_count.load(),"Unchanged relief recalculated");
    if(straight)edit.mech_groove.length*=.75;
    else edit.mech_groove.reverse=!p.reverse;
    check(workspace::commit_mech_groove(live,engine,id,edit),"Relief edit failed");
    const auto after=session.document().serialized();
    check(session.undo()&&session.document().serialized()==saved,"Relief edit Undo failed");
    check(session.redo()&&session.document().serialized()==after,"Relief edit Redo failed");
    QTemporaryDir dir;check(dir.isValid(),"Relief test directory unavailable");
    const auto path=std::filesystem::path(dir.path().toStdString())/"relief.prtz";
    session.document().save(path,session.calculated_boundaries());
    std::vector<kernel::BodyResult> loaded_cache;
    auto loaded=document::PartDocument::load(path,&loaded_cache);
    check(loaded.find_container(value.id)->mech_groove==session.document().find_container(value.id)->mech_groove,"Relief parameters lost");
    kernel::OcctKernel fresh;
    const auto cold=workspace::calculate_part_with_resolved_references(fresh,loaded);
    near(volume(cold,body),volume(loaded_cache,body),"Relief cold regeneration changed material");
    near(volume(cache,body)-volume(cold,body),removed*(straight?.75:1.),"Relief direction or length changed removal");
    const auto frame=loaded.find_container(value.id)->placement;
    loaded.find_container(value.id)->placement.references.front().semantic_key="missing-support";
    static_cast<void>(workspace::calculate_part_with_resolved_references(fresh,loaded));
    check(loaded.reference_errors.contains(value.id),"Missing relief reference was accepted");
    const auto& retained=loaded.find_container(value.id)->placement;
    near(retained.x,frame.x,"Lost support moved the relief in X");
    near(retained.y,frame.y,"Lost support moved the relief in Y");
    near(retained.z,frame.z,"Lost support moved the relief in Z");
}

void straight_relief_case() {
    kernel::OcctKernel engine;
    auto part=document::PartDocument::create_default();
    const auto body=part.body_history.create_body("Dovetail");
    auto sketch=sketcher::Sketch::create_default();
    const double xy[][2]={{-10,-10},{20,-10},{20,0},{0,0},{10,10*std::tan(55*std::numbers::pi/180)},
        {10,22},{-10,22},{-10,-10}};
    for(int i=0;i<7;++i)static_cast<void>(sketch.add_segment(xy[i][0],xy[i][1],xy[i+1][0],xy[i+1][1]));
    auto source=document::PartDocument::create_feature_container(sketch.id);
    source.feature.sides[0].length=40;sketch.owner_container_id=source.id;
    workspace::Workspace initial;initial.add_part(part,{});
    workspace::commit_profile(initial,engine,part.document_id,source,workspace::ProfileEditMode::Create,sketch);
    auto& session=initial.open_part(part.document_id)->session;
    part=session.document();
    auto cache=session.calculated_boundaries();
    const auto* input=workspace::calculated_operation_input(part,cache,{});
    check(input,"Dovetail input missing");
    const auto& refs=input->mesh.original_references;
    auto value=document::create_mech_groove();
    auto& supports=value.placement.references;
    std::vector<document::ConstructionReference> ends;
    std::set<std::string> seen;
    // Only the two actual cap faces are selectable. Original references
    // also contain construction caps of the inactive zero-length side.
    for(const auto& face:input->mesh.triangle_references) {
        if(!face.surface||face.surface->kind!=kernel::SurfaceGeometry::Kind::Plane||!seen.insert(face.semantic_key).second)continue;
        const auto axis=face.surface->axis,o=face.surface->origin;
        document::ConstructionReference ref;
        ref.owner_id=face.owner_id;ref.semantic_key=face.semantic_key;ref.supports_offset=true;
        ref.orientation_role=document::placement_position_only_role;
        if(std::abs(axis.z)>.99)ends.push_back(ref);
        else if(std::abs(axis.x*o.x+axis.y*o.y)<1.e-7)supports.push_back(ref);
    }
    check(supports.size()==2&&ends.size()==2,"Wrong dovetail flank count");
    value.placement.z=20;supports.emplace_back();
    const auto profile=document::GrooveProfile::ReliefE;
    for(const auto& end:ends)for(const auto& size:document::relief_sizes(profile))for(const bool reverse:{false,true}) {
        supports.back()=end;
        supports.back().offset=document::measure_placement_reference_value(end,supports,refs,{0,0,20}).value();
        value.mech_groove.set_relief(profile,size);
        value.mech_groove.reverse=reverse;value.mech_groove.length=10;
        verify_relief(engine,part,cache,body,value,refs);
    }
    std::swap(supports[1],supports[2]);
    bool rejected=false;
    try{static_cast<void>(document::resolve_mech_groove_draft(value,refs));}
    catch(const std::invalid_argument&){rejected=true;}
    check(rejected,"A right angle was accepted as a dovetail");
    std::cout<<"Straight relief cases passed\n";
}
