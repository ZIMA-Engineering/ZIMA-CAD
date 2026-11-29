// Shared Body cursor regression: compound parents are not material operations.
namespace {
void spline_history_cursor(const std::filesystem::path& file) {
    std::vector<kernel::BodyResult> cache;
    auto part=document::PartDocument::load(file,&cache);
    const auto parent=std::ranges::find(part.history,document::FeatureKind::MechSpline,
        &document::HistoryContainer::feature_kind);
    check(parent!=part.history.end(),"History fixture has no spline");
    const auto* body=part.body_owner_for_object(parent->id);
    check(body&&!cache.empty(),"History fixture has no calculated Body");
    const auto body_id=body->scope.id;
    const auto first=static_cast<std::size_t>(std::ranges::find(body->entries,parent->id,
        &document::PartHistoryEntry::id)-body->entries.begin());
    const auto end=body->entries.size();
    check(first<end,"History fixture has no compound history row");
    const auto volume=cache.back().body_boundaries.at(body_id).back().volume;
    const auto errors=cache.back().calculation_errors;
    const auto reference_errors=part.reference_errors;
    const auto identities=[](const kernel::ViewerReferenceGeometry& refs) {
        std::multiset<std::string> result;
        const auto add=[&](const auto& ref){result.insert(ref.owner_id+"|"+ref.semantic_key+"|"+ref.instance_path);};
        for(const auto& face:refs.triangle_references)add(face);
        for(const auto& edge:refs.edges)add(edge.reference);
        for(const auto& point:refs.points)add(point.reference);
        for(const auto& axis:refs.axes)add(axis.reference);
        return result;
    };
    const auto original_ids=identities(cache.back().mesh.original_references);
    const auto* cut=part.find_container(parent->id+":cut");
    check(cut,"History fixture has no spline cutter");
    const auto axis_key="segment:"+cut->feature.axis_segment_id;
    const auto tool_sketch=cut->feature.sketch_id;
    const auto has_axis=[&](const kernel::ViewerMesh& mesh) {
        return std::ranges::any_of(mesh.edges,[&](const auto& edge) {
            return edge.reference.owner_id==tool_sketch&&edge.reference.semantic_key==axis_key;
        });
    };
    const auto authored=part.serialized();
    auto shown=part;shown.find_container(cut->id)->feature.rotation_axis_visible=true;
    check(has_axis(shown.construction_viewer_mesh()),"Visible tool-axis control lost its authored support");
    check(!has_axis(shown.construction_viewer_mesh({},100.,false,{cut->id})),
        "Excluded downstream tool leaked its construction axis");
    shown.find_container(cut->id)->feature.rotation_axis_visible=false;
    check(!has_axis(shown.construction_viewer_mesh()),"Hidden tool axis retained its Sketch wire");
    check(part.serialized()==authored,"Tool-axis display changed the source document");
    workspace::Workspace live;const auto id=part.document_id;live.add_part(part,cache);
    auto& state=*live.open_part(id);kernel::OcctKernel engine;
    static_cast<void>(workspace::activate_part_body(live,id,body_id));
    for(int pass=0;pass<3;++pass)for(const auto cursor:{first,end}) {
        static_cast<void>(workspace::set_body_history_cursor(live,engine,id,cursor,body_id));
        check(state.session.document().body_history.find(body_id)->cursor==cursor,
            "Compound Body cursor did not move");
        check(state.session.calculated_boundaries().back().calculation_errors==errors,
            "Moving the compound cursor discarded calculation errors");
        check(state.session.document().reference_errors==reference_errors,
            "Moving the compound cursor discarded unresolved definitions");
        check(identities(state.session.calculated_boundaries().back().mesh.original_references)==original_ids,
            "Moving the compound cursor changed original topology identities");
        near(state.session.calculated_boundaries().back().body_boundaries.at(body_id).back().volume,volume,1.e-6);
        check(!state.session.body_context_mesh().triangles.empty(),
            "Compound cursor lost the displayed Body");
        if(pass==0) {
            const auto before=kernel::body_calculation_count.load();
            const auto revision=state.session.revision();
            check(!workspace::set_body_history_cursor(live,engine,id,cursor,body_id).changed,
                "Unchanged compound cursor created a transaction");
            check(state.session.revision()==revision&&kernel::body_calculation_count.load()==before,
                "Unchanged compound cursor calculated or committed");
        }
    }
    check(state.session.undo()&&state.session.document().body_history.find(body_id)->cursor==first,
        "Compound cursor Undo failed");
    check(state.session.redo()&&state.session.document().body_history.find(body_id)->cursor==end,
        "Compound cursor Redo failed");
    const auto output=std::filesystem::path("build/spline-history-20261129")/
        (file.stem().string()+"-cursor-verified.prtz");
    std::filesystem::create_directories(output.parent_path());
    state.session.document().save(output,state.session.calculated_boundaries());
    cache.clear();part=document::PartDocument::load(output,&cache);
    check(part.body_history.find(body_id)->cursor==end,"Reopen lost compound cursor");
    check(identities(cache.back().mesh.original_references)==original_ids,"Reopen changed original topology identities");
    workspace::Workspace reopened;reopened.add_part(part,cache);
    static_cast<void>(workspace::set_body_history_cursor(reopened,engine,id,first,body_id));
    static_cast<void>(workspace::set_body_history_cursor(reopened,engine,id,end,body_id));
    std::cout<<"Compound Body cursor, unchanged action, Undo/Redo and reopen passed: "
        <<file.filename().string()<<'\n';
}

void spline_unresolved_history_cursor(const std::filesystem::path& file) {
    std::vector<kernel::BodyResult> cache;
    auto part=document::PartDocument::load(file,&cache);
    auto parent=*std::ranges::find(part.history,document::FeatureKind::MechSpline,
        &document::HistoryContainer::feature_kind);
    workspace::Workspace live;const auto id=part.document_id;live.add_part(part,cache);
    kernel::OcctKernel engine;
    parent.mech_spline.catalogue="missing-test-catalogue";
    parent.mech_spline.row="missing";
    workspace::ModelingConfirmation confirmation;
    for(bool first:{true,false}) {
        workspace::ModelingConfirmationAttempt attempt(confirmation,live,id);
        bool rejected{};
        try {static_cast<void>(workspace::commit_mech_spline(live,engine,id,parent));}
        catch(const std::exception&){rejected=true;}
        check(rejected==first,"Unresolved cursor fixture failed its confirmation contract");
    }
    const auto& session=live.open_part(id)->session;
    check(session.document().reference_errors.contains(parent.id),"Cursor fixture is not unresolved");
    const auto output=std::filesystem::path("build/spline-history-20261129/unresolved-spline.prtz");
    session.document().save(output,session.calculated_boundaries());
    spline_history_cursor(output);
}
}
