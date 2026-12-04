int verify_drawing_box_selection() {
    using namespace zima;
    workspace::Workspace live;
    auto part=document::PartDocument::create_default();live.add_part(part);
    auto document=drawing::DrawingDocument::create_default();auto& sheet=document.sheets.front();
    drawing::DrawingView view;view.id="box-view";view.source_document_id=part.document_id;
    view.camera={{1,0,0},{0,1,0},{0,0,1}};view.x=130;view.y=90;
    drawing::ProjectedEdge edge;edge.points={{-20,-15},{20,-15},{20,15},{-20,15},{-20,-15}};
    view.projected_edges={edge};
    view.measurement_geometry=drawing::share_measurement_geometry({{},
        {{{"box-owner","left",{}},{-20,0,0}},{{"box-owner","right",{}},{20,0,0}}}});
    for(int i=0;i<2;++i) {
        drawing::ModelAnnotation item;item.source={part.document_id,"box-owner","axis-"+std::to_string(i),{}};
        item.kind=i?drawing::ModelAnnotationKind::Construction:drawing::ModelAnnotationKind::Axis;
        item.visible=true;item.curves={{{-15.,50.+i*15},{15.,50.+i*15}}};
        view.model_annotations.push_back(item);
    }
    auto second_view=view;second_view.id="box-other-view";second_view.x=45;second_view.y=40;second_view.model_annotations.clear();
    sheet.views={view,second_view};
    auto dimension=drawing::make_drawing_dimension(view.id);dimension.id="box-dimension";
    dimension.attachments={{drawing::DimensionAttachmentKind::Point,view.measurement_geometry->points[0].source},
        {drawing::DimensionAttachmentKind::Point,view.measurement_geometry->points[1].source}};
    drawing::place_drawing_dimension(view,dimension,0,{0,-30});sheet.dimensions={dimension};
    for(int i=0;i<2;++i) {
        drawing::DrawingText text;text.id="box-text-"+std::to_string(i);
        text.presentation.text="Box selection "+std::to_string(i);text.presentation.position={240.,150.-i*25};sheet.texts.push_back(text);
    }
    const auto definition=symbols::projection_method();symbols::Placement symbol;
    symbol.symbol.id="box-symbol";symbol.symbol.definition=definition.serialized();symbol.symbol.variant=definition.default_variant;
    symbol.frame.origin={230,65,0};sheet.symbol_annotations={symbol};
    live.add_drawing(document);
    app::DrawingWindow window(&live,false);window.resize(1300,900);window.show();window.edit_workspace_document(document.document_id);flush();
    auto* canvas=window.findChild<QWidget*>("drawingCanvas");require(canvas,"Missing rectangle selection canvas");canvas->grab();flush();
    const auto calculations=kernel::body_calculation_count.load();
    const auto revision=[&]{return live.open_drawing(document.document_id)->revision();};
    const auto count=[&]{return canvas->property("drawingSelectionCount").toInt();};
    const auto press=[&](QPointF p,Qt::KeyboardModifiers modifiers=Qt::NoModifier) {
        QMouseEvent event(QEvent::MouseButtonPress,p,QPointF(canvas->mapToGlobal(p.toPoint())),Qt::LeftButton,Qt::LeftButton,modifiers);
        QApplication::sendEvent(canvas,&event);flush();
    };
    const auto box=[&](QPointF a,QPointF b,Qt::KeyboardModifiers modifiers=Qt::NoModifier) {
        press(a,modifiers);mouse(canvas,QEvent::MouseMove,b,Qt::NoButton,Qt::LeftButton);
        mouse(canvas,QEvent::MouseButtonRelease,b,Qt::LeftButton,Qt::NoButton);
    };
    const auto all=[&](bool reverse=false) {
        const QPointF a(2,2),b(canvas->width()-3,canvas->height()-3);box(reverse?b:a,reverse?a:b);
    };
    const auto step=[&](workspace::HistoryDirection direction) {
        require(workspace::step_document_history(live,document.document_id,direction),"Drawing box operation lost Undo/Redo");
        window.edit_workspace_document(document.document_id);flush();canvas->grab();
    };
    const auto verify=[&](bool deleted) {
        const auto& current=window.document_for_test().sheets.front();
        require(current.views.size()==2&&current.views[0].id==view.id&&current.views[0].x==view.x&&current.views[0].y==view.y&&
            current.views[1].id==second_view.id&&current.views[1].x==second_view.x&&current.views[1].y==second_view.y,
            "Rectangle selection deleted or moved a View");
        require(current.texts.size()==(deleted?0:2)&&current.dimensions.size()==(deleted?0:1)&&current.symbol_annotations.size()==(deleted?0:1),
            "Mixed rectangle Delete did not cover texts, dimension and symbol");
        require(current.views[0].model_annotations.size()==2&&std::ranges::all_of(current.views[0].model_annotations,[&](const auto& a){return a.visible!=deleted;}),
            "Rectangle Delete lost source annotation identity or visibility");
    };
    QKeyEvent remove(QEvent::KeyPress,Qt::Key_Delete,Qt::NoModifier),escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
    const auto initial_revision=revision();
    for(bool reverse:{false,true}) {
        all(reverse);require(count()==6,"Rectangle did not select exactly six annotations, excluding both Views");
        require(revision()==initial_revision,"Rectangle selection created an Undo transaction");verify(false);
    }
    // A small containing window excludes a crossing axis, while the reverse
    // direction includes the exact prepared stroke which it intersects.
    click(canvas,{2,2});const auto bounds=window.sheet_rectangle_for_test();const auto zoom=bounds.height()/sheet.height_mm();
    const QPointF axis(bounds.right()-view.x*zoom,bounds.bottom()-(view.y+50)*zoom);
    box(axis-QPointF(6,7),axis+QPointF(6,7));require(count()==0,"Containing rectangle selected only part of an axis");
    box(axis+QPointF(6,7),axis-QPointF(6,7));require(count()==1,"Crossing rectangle missed the axis");
    const auto text=*window.title_field_center_for_test("text:"+sheet.texts.front().id);
    press(text,Qt::ControlModifier);mouse(canvas,QEvent::MouseButtonRelease,text,Qt::LeftButton,Qt::NoButton);require(count()==2,"Ctrl did not retain the box-selected axis");
    const auto before_cancel=revision();press({2,2});mouse(canvas,QEvent::MouseMove,{canvas->width()-3.,canvas->height()-3.},Qt::NoButton,Qt::LeftButton);
    QApplication::sendEvent(canvas,&escape);mouse(canvas,QEvent::MouseButtonRelease,{2,2},Qt::LeftButton,Qt::NoButton);
    require(count()==2&&revision()==before_cancel,"Escape did not preserve the previous selection");
    click(canvas,*window.view_rectangle_center_for_test(view.id));require(count()==1,"A View was not individually selectable");
    press(text,Qt::ControlModifier);mouse(canvas,QEvent::MouseButtonRelease,text,Qt::LeftButton,Qt::NoButton);require(count()==1,"Ctrl mixed View with an annotation");
    all();QApplication::sendEvent(canvas,&remove);flush();verify(true);
    step(workspace::HistoryDirection::Undo);verify(false);
    step(workspace::HistoryDirection::Redo);verify(true);
    step(workspace::HistoryDirection::Undo);verify(false);
    QTemporaryDir temporary;require(temporary.isValid(),"Missing box selection persistence directory");
    const auto file=std::filesystem::path(temporary.path().toStdWString())/"box-selection.drwz";
    window.document_for_test().save(file);const auto reopened=drawing::DrawingDocument::load(file);
    require(reopened.sheets.front().dimensions==sheet.dimensions&&reopened.sheets.front().symbol_annotations==sheet.symbol_annotations&&
        reopened.sheets.front().views.front().model_annotations==sheet.views.front().model_annotations,
        "Box selection Undo lost annotation persistence");
    window.navigate_view({.02,.01},.1);flush();canvas->grab();all(true);require(count()==6,"Pan/zoom invalidated annotation box picking");
    require(live.open_part(part.document_id)->session.revision()==0,"Box selection modified the source Part");
    require(kernel::body_calculation_count.load()==calculations,"Annotation selection or editing calculated model geometry");
    std::cout<<"Drawing rectangle: containing/crossing, six mixed annotations, individual Views, Ctrl, Escape, Delete, Undo/Redo, save/reopen and pan/zoom passed\n";
    return 0;
}
