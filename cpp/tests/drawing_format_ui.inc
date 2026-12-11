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
    return 0;
}
