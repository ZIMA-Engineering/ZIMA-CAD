// Opt-in native-GPU measurement using an unchanged calculated Assembly copy.
// Every edit belongs to the private Drawing; the source is never saved.
int profile_large_assembly_drawing(const QString& input) {
    using namespace zima;
    using Clock=std::chrono::steady_clock;
    auto tick=Clock::now();
    const auto mark=[&](const char* label) {
        const auto now=Clock::now();
        std::cout<<"large drawing "<<label<<" "
            <<std::chrono::duration<double,std::milli>(now-tick).count()<<" ms\n"<<std::flush;
        tick=now;
    };
    const auto path=std::filesystem::path(input.toStdWString());
    auto assembly=assembly::AssemblyDocument::load(path);
    const auto source_id=assembly.document_id;
    mark("source identity setup");
    workspace::Workspace workspace;
    if(qEnvironmentVariableIsSet("ZIMA_DRAWING_PROFILE_OPEN_SOURCE")) {
        workspace.add_assembly(std::move(assembly),path);
        workspace.refresh_source_geometry();
        mark("open source setup");
    }
    assembly={};
    auto document=drawing::DrawingDocument::create_default();
    document.source_document_id=source_id;document.source_path=path;
    document.sheets.front().default_scale=.05;
    workspace.add_drawing(document);workspace.activate(document.document_id);
    workspace.display_top_level(document.document_id);
    app::DrawingWindow window(&workspace,false);
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.edit_workspace_document(document.document_id);
    window.resize(1600,1000);window.show();flush();
    auto* canvas=window.findChild<QWidget*>("drawingCanvas");
    auto* surface=window.findChild<QOpenGLWidget*>("drawingGpuSurface");
    require(canvas&&surface&&surface->isValid(),"Large Drawing requires the native GPU canvas");
    const auto action=[&](const char* name) {
        auto* value=window.findChild<QAction*>(name);require(value,"Drawing action missing");return value;
    };
    mark("empty drawing ready");
    action("insertDrawingViewAction")->trigger();flush();
    mark("insert action to placement");
    const auto center=window.sheet_rectangle_for_test().center();
    mouse(canvas,QEvent::MouseMove,center,Qt::NoButton,Qt::NoButton);
    mark("placement move");
    surface->grabFramebuffer().save("build/large-drawing-placement.png");
    tick=Clock::now();click(canvas,center);flush();
    mark("placement click to properties");
    QPointer<QDialog> dialog=window.findChild<QDialog*>("drawingViewProperties");
    require(dialog&&dialog->isVisible(),"Large Drawing creation Properties missing");
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
    mark("new view OK");
    require(!dialog||!dialog->isVisible(),"Large Drawing insertion did not finish");
    require(window.document_for_test().sheets.front().views.size()==1,"Large Drawing insertion count differs");
    const auto original=window.document_for_test().sheets.front().views.front();
    require(original.output_source&&!original.projected_edges.empty()&&!original.projected_triangles.empty(),
        "Large Drawing has no calculated interactive geometry");
    std::cout<<"large drawing geometry edges "<<original.projected_edges.size()
        <<" triangles "<<original.projected_triangles.size()<<" source triangles "
        <<original.output_source->triangles.size()/3<<"\n"<<std::flush;
    auto* state=workspace.open_drawing(document.document_id);
    const auto revision=state->revision();
    surface->grabFramebuffer().save("build/large-drawing-before.png");
    tick=Clock::now();
    for(int i=0;i<12;++i) {
        const auto point=window.sheet_rectangle_for_test().center();
        QWheelEvent wheel(point,QPointF(canvas->mapToGlobal(point.toPoint())),{},
            QPoint(0,i<6?120:-120),Qt::NoButton,Qt::NoModifier,Qt::ScrollUpdate,false);
        QApplication::sendEvent(canvas,&wheel);flush();
        mark(i<6?"zoom in":"zoom out");
    }
    surface->grabFramebuffer().save("build/large-drawing-after.png");
    const auto* after=window.document_for_test().find_view(original.id);
    require(state->revision()==revision&&after&&after->projected_edges==original.projected_edges&&
        std::ranges::equal(after->projected_triangles,original.projected_triangles,[](const auto& a,const auto& b) {
            return a.points==b.points&&a.vertex_depths==b.vertex_depths&&a.source==b.source&&a.light==b.light&&a.depth==b.depth;
        })&&after->output_source==original.output_source&&after->measurement_geometry==original.measurement_geometry,
        "Zoom modified geometry, references, measurements or history");
    tick=Clock::now();
    window.select_view(original.id);action("editDrawingViewAction")->trigger();flush();
    mark("existing properties");
    dialog=window.findChild<QDialog*>("drawingViewProperties");require(dialog,"Existing Properties missing");
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
    mark("unchanged OK");
    require(state->revision()==revision,"Unchanged Properties created history");
    if(qEnvironmentVariableIsSet("ZIMA_DRAWING_PROFILE_COMPARE_FRESH")) {
        auto expected=original;
        workspace::DrawingProjection fresh(nullptr,{});
        fresh.project(expected,{.interactive=true});
        require(original.projected_edges==expected.projected_edges&&
            std::ranges::equal(original.projected_triangles,expected.projected_triangles,[](const auto& a,const auto& b) {
                return a.points==b.points&&a.vertex_depths==b.vertex_depths&&a.source==b.source&&a.light==b.light&&a.depth==b.depth;
            }),"Native source cache changed the large Drawing projection or reference identities");
        require(original.measurement_geometry&&expected.measurement_geometry&&
            *original.measurement_geometry==*expected.measurement_geometry&&original.model_annotations==expected.model_annotations,
            "Native source cache changed large Drawing measurements or annotations");
        require(std::ranges::equal(state->document().sheets.front().bom_rows,fresh.source(expected).bom,[](const auto& a,const auto& b) {
            const auto fields=[](const auto& row){return std::tie(row.item_number,row.quantity,row.name,row.designation,
                row.material,row.file_stem,row.parameters,row.parameter_values,row.parameter_aliases,row.mass_unit,
                row.source_document_id,row.source_path,row.occurrence_paths);};return fields(a)==fields(b);
        }),"Native source cache changed the large Drawing BOM");
        std::cout<<"large drawing fresh-source geometry, references, measurements, annotations and BOM match\n"<<std::flush;
    }
    if(const auto baseline_path=qEnvironmentVariable("ZIMA_DRAWING_PROFILE_BASELINE");!baseline_path.isEmpty()) {
        const auto baseline=drawing::DrawingDocument::load(std::filesystem::path(baseline_path.toStdWString()));
        const auto& expected=baseline.sheets.front().views.front();
        require(original.projected_edges==expected.projected_edges&&
            std::ranges::equal(original.projected_triangles,expected.projected_triangles,[](const auto& a,const auto& b) {
                return a.points==b.points&&a.vertex_depths==b.vertex_depths&&a.source==b.source&&a.light==b.light&&a.depth==b.depth;
            }),"Optimized large Drawing differs from baseline projection or reference identities");
        require(original.measurement_geometry&&expected.measurement_geometry&&
            *original.measurement_geometry==*expected.measurement_geometry,
            "Optimized large Drawing differs from baseline measurement geometry");
        require(original.model_annotations==expected.model_annotations&&
            std::ranges::equal(state->document().sheets.front().bom_rows,baseline.sheets.front().bom_rows,[](const auto& a,const auto& b) {
                const auto fields=[](const auto& row){return std::tie(row.item_number,row.quantity,row.name,row.designation,
                    row.material,row.file_stem,row.parameters,row.parameter_values,row.parameter_aliases,row.mass_unit,
                    row.source_document_id,row.source_path,row.occurrence_paths);};
                return fields(a)==fields(b);
            }),
            "Optimized large Drawing differs from baseline annotations or BOM");
        std::cout<<"large drawing baseline geometry, reference identities, measurements, annotations and BOM match\n"<<std::flush;
    }
    if(qEnvironmentVariableIsSet("ZIMA_DRAWING_PROFILE_SAVE"))
        window.document_for_test().save(std::filesystem::path("build/large-drawing.drwz"));
    std::cout<<"large drawing interaction and unchanged geometry passed\n"<<std::flush;
    return 0;
}
