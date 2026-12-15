void verify_drawing_clearance_context(bool assembly_source) {
    using namespace zima;using namespace drawing;
    QTemporaryDir temporary;require(temporary.isValid(),"Clearance directory missing");
    const auto directory=std::filesystem::path(temporary.path().toStdString());
    kernel::OcctKernel kernel;auto part=document::PartDocument::create_default();
    part.history={test::rectangular_feature(part,{20,10,6})};
    auto calculated=kernel.evaluate_history(part.kernel_operations());
    const auto source=directory/"source.prtz";part.save(source,calculated);
    workspace::Workspace live;live.add_part(part,calculated,source);
    auto doc=DrawingDocument::create_default();
    auto view=DrawingDocument::create_view(part.document_id,source,calculated.back().mesh);
    if(assembly_source) {
        auto nested=assembly::AssemblyDocument::create_default();
        for(int i=0;i<2;++i) {
            auto component=assembly::AssemblyDocument::create_part_occurrence("Repeated Part",part.document_id,source,calculated.back());
            component.placement.x=80*i;nested.components.push_back(std::move(component));
        }
        const auto nested_path=directory/"nested.asmz";nested.save(nested_path);
        auto root=assembly::AssemblyDocument::create_default();
        root.components.push_back(assembly::AssemblyDocument::create_assembly_occurrence("Nested",nested.document_id,nested_path,nested));
        const auto root_path=directory/"root.asmz";root.save(root_path);
        live.add_assembly(nested,nested_path);live.add_assembly(root,root_path);
        view.source_document_id=root.document_id;view.source_path=root_path;
    }
    view.camera={{1,0,0},{0,1,0},{0,0,1}};view.scale=2;view.x=105;view.y=148;
    workspace::DrawingProjection projection(&live,directory/"clearance.drwz");
    projection.project(view,{.interactive=true});
    auto first=view.measurement_geometry->points.front(),last=first;
    for(const auto& p:view.measurement_geometry->points) {
        if(p.position.x<first.position.x|| (p.position.x==first.position.x&&p.position.y<first.position.y))first=p;
    }
    last=first;
    for(const auto& p:view.measurement_geometry->points)
        if(p.source.instance_path==first.source.instance_path&&
                (p.position.x>last.position.x|| (p.position.x==last.position.x&&p.position.y<last.position.y)))last=p;
    auto dimension=make_drawing_dimension(view.id);dimension.direction=DimensionDirection::Horizontal;
    dimension.attachments={{DimensionAttachmentKind::Point,first.source},{DimensionAttachmentKind::Point,last.source}};
    place_drawing_dimension(view,dimension,0,{0,7.5});
    doc.sheets.front().views={view};doc.sheets.front().dimensions={dimension};
    const auto path=directory/"clearance.drwz";live.add_drawing(doc,path);
    app::DrawingWindow window(&live,false);window.resize(1300,900);window.edit_workspace_document(doc.document_id);window.show();flush();
    auto* canvas=window.findChild<QWidget*>("drawingCanvas");require(canvas,"Clearance canvas missing");
    double gap=5,saved_size=20;
    for(const double size:{30.,14.,40.}) {
        auto changed=part;test::resize_rectangular_feature(changed,changed.history.front(),{size,size/2,6});
        auto* source_state=live.open_part(part.document_id);
        source_state->session.commit(changed,kernel.evaluate_history(changed.kernel_operations()));
        const auto source_revision=source_state->session.revision();auto* state=live.open_drawing(doc.document_id);
        const auto before=state->document().sheets.front().dimensions;
        const auto calculations=kernel::body_calculation_count.load();
        window.findChild<QAction*>("regenerateDrawingViewAction")->trigger();flush();
        require(kernel::body_calculation_count.load()==calculations,"GUI drawing refresh recalculated source material");
        const auto& current=window.document_for_test();const auto& value=current.sheets.front().dimensions.front();
        const auto result=evaluate_drawing_dimension(*current.find_view(view.id),value);
        require(result.state==MeasurementState::Resolved&&std::abs(result.presentations.front().value-size)<1e-8,"GUI regeneration lost resized dimension");
        require(value.attachments==dimension.attachments,"GUI regeneration rebound the dimension to another occurrence");
        require(std::abs((result.presentations.front().line_first.y-size/4)*view.scale-gap)<1e-8,"GUI regeneration lost paper clearance");
        require(source_state->session.revision()==source_revision,"Drawing regeneration changed its Part");
        const auto after=state->document().sheets.front().dimensions;
        require(state->undo()&&state->document().sheets.front().dimensions==before,"Clearance regeneration Undo lost layout");
        require(state->redo()&&state->document().sheets.front().dimensions==after,"Clearance regeneration Redo lost layout");
        window.edit_workspace_document(doc.document_id);flush();
        const auto grip=window.annotation_handle_for_test(dimension.id,0,true);require(grip.has_value(),"Resized dimension grip missing");
        pick(canvas,*grip);const QPointF delta(10,-8);
        mouse(canvas,QEvent::MouseButtonPress,*grip,Qt::LeftButton,Qt::LeftButton);
        mouse(canvas,QEvent::MouseMove,*grip+delta,Qt::NoButton,Qt::LeftButton);
        mouse(canvas,QEvent::MouseButtonRelease,*grip+delta,Qt::LeftButton,Qt::NoButton);
        const auto moved=window.annotation_handle_for_test(dimension.id,0,true);
        require(moved&&QLineF(*moved,*grip).length()>3,"Resized dimension cannot be dragged");
        const auto& updated=window.document_for_test();const auto shown=evaluate_drawing_dimension(*updated.find_view(view.id),updated.sheets.front().dimensions.front());
        gap=(shown.presentations.front().line_first.y-size/4)*view.scale;
        updated.save(path);
        // A linked view reopens the disk source, even if a newer edit is live.
        const auto disk=DrawingDocument::load(path);
        const auto& disk_dimension=disk.sheets.front().dimensions.front();
        const auto disk_result=evaluate_drawing_dimension(*disk.find_view(view.id),disk_dimension);
        require(disk_dimension.attachments==dimension.attachments&&disk_result.state==MeasurementState::Resolved&&
            std::abs(disk_result.presentations.front().value-saved_size)<1e-8&&
            std::abs((disk_result.presentations.front().line_first.y-saved_size/4)*view.scale-gap)<1e-8,
            "Linked drawing lost the saved source size, reference identity or paper clearance");
        changed.save(source,source_state->session.calculated_boundaries());saved_size=size;
        const auto reopened=DrawingDocument::load(path);
        require(reopened.sheets.front().dimensions==updated.sheets.front().dimensions,"Clearance layout did not survive reopen");
        const auto loaded=evaluate_drawing_dimension(*reopened.find_view(view.id),reopened.sheets.front().dimensions.front());
        require(loaded.state==MeasurementState::Resolved&&std::abs(loaded.presentations.front().value-size)<1e-8&&
            std::abs((loaded.presentations.front().line_first.y-size/4)*view.scale-gap)<1e-8,"Reopened geometry lost resized dimension or paper clearance");
    }
    std::cout<<"Drawing clearance GUI ("<<(assembly_source?"nested Assembly":"Part")<<"): three source resizes, regenerate, exact paper offsets, drags, Undo/Redo and reopen passed\n";
}
int verify_drawing_clearance_ui() {
    verify_drawing_clearance_context(false);
    verify_drawing_clearance_context(true);
    return 0;
}
