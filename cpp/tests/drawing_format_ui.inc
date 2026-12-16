int verify_drawing_format_switches() {
    using namespace zima;
    auto document=drawing::DrawingDocument::create_default();
    const auto id=document.document_id,sheet_id=document.sheets.front().id;
    workspace::load_drawing_template(document,sheet_id,"config/formats/ZE-DRAWING-FRAME.frmz",false,nullptr,{},"ze-frame-variant-A4");
    workspace::load_drawing_template(document,sheet_id,"config/formats/ZE-TITLE-BLOCK.tblz",true,nullptr,{},"ze-title-block-variant-CS");
    drawing::DrawingView view;view.id="format-view";view.source_document_id="format-source";view.source_path="unavailable-format-source.prtz";view.x=60;view.y=90;
    drawing::ProjectedEdge edge;edge.points={{0,0},{25,0},{25,15}};view.projected_edges={edge};
    document.sheets.front().views={view};
    workspace::Workspace workspace;workspace.add_drawing(document);
    app::DrawingWindow window(&workspace,false);window.resize(1500,1000);
    window.edit_workspace_document(id);window.show();flush();
    const auto original=window.document_for_test().sheets.front();
    auto* combo=window.findChild<QComboBox*>("drawingFormatCombo");require(combo,"Sheet format selector missing");
    auto* canvas=window.findChild<QWidget*>("drawingCanvas");require(canvas,"Drawing canvas missing");
    QTemporaryDir temporary;require(temporary.isValid(),"Format verification directory missing");
    const auto bytes=[&](const drawing::DrawingSheet& sheet,const char* name){
        auto normalized=document;normalized.sheets={sheet};
        auto& value=normalized.sheets.front();
        value.format=original.format;value.frame_lines=original.frame_lines;value.frame_texts=original.frame_texts;
        value.frame_circles=original.frame_circles;value.frame_trimming_marks=original.frame_trimming_marks;value.frame_variant=original.frame_variant;
        const auto path=temporary.filePath(name);normalized.save(std::filesystem::path(path.toStdWString()));
        QFile file(path);require(file.open(QIODevice::ReadOnly),"Format verification file missing");return file.readAll();
    };
    const auto authored=bytes(original,"original.drwz");
    // Exercise the real popup on the shipped start Drawing, including its embedded Family.
    const auto start=drawing::DrawingDocument::load("config/templates/START_DRAWING_cs.drwz");
    const auto& a4=start.sheets.front();
    require(a4.format==drawing::SheetFormat::A4&&a4.width_mm()==210&&a4.height_mm()==297,
        "Expected an A4 portrait start sheet");
    workspace.add_drawing(start);
    window.edit_workspace_document(start.document_id);flush();
    auto* session=workspace.open_drawing(start.document_id);
    const auto before=session->revision();
    const auto open_list=[&](QComboBox* selector){
        auto* scroll=window.findChild<QScrollArea*>("drawingSheetControlsScroll");
        require(scroll&&selector&&selector->isEnabled(),"Sheet selector unavailable");
        scroll->ensureWidgetVisible(selector);flush();
        click(selector,selector->rect().center());
        auto* list=selector->view();
        require(list->isVisible(),"Sheet popup did not open on click");
        const auto bounds=list->window()->frameGeometry();
        const auto* screen=QGuiApplication::screenAt(selector->mapToGlobal(selector->rect().center()));
        require(screen&&screen->availableGeometry().contains(bounds)&&bounds.bottom()<selector->mapToGlobal(QPoint{}).y(),
            "Sheet popup overlaps the selector or extends outside the work area");
        return list;
    };
    const auto choose=[&](QComboBox* selector,const QString& name){
        auto* list=open_list(selector);
        const auto row=selector->model()->index(selector->findText(name),0);
        require(row.isValid(),"Format is absent from the popup");
        // Wait until Qt accepts the next mouse release in this popup.
        QEventLoop loop;QTimer::singleShot(QApplication::doubleClickInterval()+20,&loop,&QEventLoop::quit);loop.exec();
        list->scrollTo(row);flush();
        const auto visible=list->visualRect(row).intersected(list->viewport()->rect());
        require(!visible.isEmpty(),"Requested format is outside the visible popup");
        const auto point=visible.center();
        mouse(list->viewport(),QEvent::MouseMove,point,Qt::NoButton,Qt::NoButton);
        click(list->viewport(),point);
        require(selector->currentText()==name&&!list->isVisible(),"Format click did not commit the chosen item");
    };
    choose(combo,"A3");
    const auto& a3=session->document().sheets.front();
    require(session->revision()==before+1&&a3.format==drawing::SheetFormat::A3&&
            a3.width_mm()==420&&a3.height_mm()==297&&a3.frame_variant=="ze-frame-variant-A3"&&
            !a3.frame_lines.empty()&&bytes(a3,"start-after.drwz")==bytes(a4,"start-before.drwz"),
            "A3 click failed to resize the start sheet or changed its title block");
    const auto rect=window.sheet_rectangle_for_test();
    require(std::abs(rect.width()/rect.height()-420./297.)<1e-10,"The visible sheet did not switch to A3");
    const auto saved=std::filesystem::path(temporary.filePath("clicked.drwz").toStdWString());
    session->document().save(saved);
    const auto restored=drawing::DrawingDocument::load(saved);
    require(restored.sheets.front().format==drawing::SheetFormat::A3&&restored.sheets.front().frame_variant==a3.frame_variant&&
            restored.sheets.front().title_block_definition==a4.title_block_definition,"Saved A3 click did not survive reopening");
    require(session->undo()&&session->document().sheets.front().format==drawing::SheetFormat::A4&&
            session->redo()&&session->document().sheets.front().format==drawing::SheetFormat::A3,
            "Sheet format click did not undo and redo in one operation");
    choose(combo,"A0");
    require(session->document().sheets.front().format==drawing::SheetFormat::A0,"A0 click did not change the format");
    auto* projection=window.findChild<QComboBox*>("drawingProjectionMethodCombo");
    require(projection&&projection->count()==2,"Projection selector missing");
    for(int index:{1,0}) {
        choose(projection,projection->itemText(index));
        require(session->document().sheets.front().projection_method==static_cast<drawing::ProjectionMethod>(index),
            "Projection click did not set the sheet method");
    }
    window.edit_workspace_document(id);flush();
    std::cout<<"A4 to A3 popup click on factory start Drawing: 420 x 297 mm, frame, title, save/reopen, Undo/Redo passed\n";
    for(int from=0;from<5;++from)for(int to=0;to<5;++to) {
        combo->setCurrentIndex(from);flush();
        const auto revision=workspace.open_drawing(id)->revision();
        combo->setCurrentIndex(to);flush();
        const auto& current=window.document_for_test().sheets.front();
        const auto expected=std::string("ze-frame-variant-")+combo->itemText(to).toStdString();
        require(current.format==static_cast<drawing::SheetFormat>(to)&&current.frame_variant==expected&&
            !current.frame_lines.empty(),"Format selector did not immediately update the embedded frame");
        require(bytes(current,"current.drwz")==authored&&
            current.views.front().x==view.x&&current.views.front().y==view.y&&current.views.front().projected_edges.shares_with(original.views.front().projected_edges),
            "Format selector changed title anchor, authored data or calculated view geometry");
        const auto paper=window.sheet_rectangle_for_test();
        require(std::abs(paper.width()/paper.height()-current.width_mm()/current.height_mm())<1e-10,
            "Canvas retained the previous sheet dimensions after changing format");
        require(workspace.open_drawing(id)->revision()==revision+(from!=to),"Format selector created the wrong history count");
        if(from==0)canvas->grab().save(QString("build/drawing-format-%1.png").arg(combo->itemText(to)));
    }
    window.findChild<QAction*>("editDrawingSheetAction")->trigger();flush();
    auto* properties=window.findChild<QComboBox*>("drawingSheetFormat");require(properties,"Sheet Properties format selector missing");
    properties->setCurrentIndex(0);
    QDialog* dialog{};for(auto* d:window.findChildren<QDialog*>())if(d->isVisible())dialog=d;
    require(dialog,"Sheet Properties missing");dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
    require(window.document_for_test().sheets.front().frame_variant=="ze-frame-variant-A4"&&combo->currentIndex()==0,
        "Sheet Properties did not update frame and toolbar together");
    std::cout<<"Drawing format GUI: all 25 selector transitions and Properties update without reloading; title anchor and view geometry preserved\n";
    auto sources=drawing::DrawingDocument::create_default();
    for(int i=0;i<80;++i) {
        auto part=document::PartDocument::create_default();
        part.name="Source-"+std::to_string(i);
        const auto path=part.name+".prtz";
        sources.add_data_source({part.document_id,path,part.name});
        workspace.add_part(std::move(part),{},path);
    }
    workspace.add_drawing(sources);
    window.resize(1150,600);window.edit_workspace_document(sources.document_id);flush();
    auto* source=window.findChild<QComboBox*>("drawingSourceVariant");
    auto* list=open_list(source);
    const auto initial=source->currentIndex();
    const auto revision=workspace.open_drawing(sources.document_id)->revision();
    QKeyEvent end(QEvent::KeyPress,Qt::Key_End,Qt::NoModifier);
    QApplication::sendEvent(list,&end);flush();
    require(list->currentIndex().row()==79&&list->viewport()->rect().contains(list->visualRect(list->currentIndex()).center()),
        "Last source is inaccessible");
    QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
    QApplication::sendEvent(list,&escape);flush();
    require(!list->isVisible()&&source->currentIndex()==initial&&workspace.open_drawing(sources.document_id)->revision()==revision,
        "Cancelling a source popup changed the drawing");
    return 0;
}
