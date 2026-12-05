// A supplied private unfolded-box fixture exercises the actual shared dialog.
void verify_drawing_sheet_axes_ui(QApplication& application,AssemblyWorkspaceWindow& window,
        const std::filesystem::path& directory) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto file=std::filesystem::path(qEnvironmentVariable("ZIMA_VERIFY_SHEET_AXES_FILE").toStdWString());
    std::vector<kernel::BodyResult> bodies;
    const auto part=document::PartDocument::load(file,&bodies);
    check(!bodies.empty(),"Sheet axes fixture has no calculated geometry");
    auto sheet=drawing::DrawingDocument::create_default();sheet.source_document_id=part.document_id;sheet.source_path=file;
    auto top=drawing::DrawingDocument::create_view(part.document_id,file,bodies.back().mesh,drawing::ViewOrientation::Top);
    top.x=140;top.y=160;top.scale=.8;sheet.sheets.front().views={top};
    const auto drawing_file=directory/"sheet-middle-axes-ui.drwz";sheet.save(drawing_file);
    check(window.open_document_path(QString::fromStdWString(drawing_file.wstring())),"Sheet Drawing could not open");flush();
    auto* drawing_window=dynamic_cast<DrawingWindow*>(window.findChild<QWidget*>("drawingWorkspace"));
    check(drawing_window,"Sheet Drawing workspace missing");
    const auto action=[&](const char* name){auto* a=window.findChild<QAction*>(name);check(a&&a->isEnabled(),"Sheet Drawing action unavailable");a->trigger();flush();};
    action("regenerateDrawingViewAction");drawing_window->select_view(top.id);flush();
    const auto visible=[&]{return std::ranges::count_if(drawing_window->document_for_test().find_view(top.id)->model_annotations,
        [](const auto& item){return item.visible&&item.kind==drawing::ModelAnnotationKind::Axis;});};
    check(visible()==0,"Sheet axes begin visible unexpectedly");
    const auto calculations=kernel::body_calculation_count.load();
    const auto select_axes=[&](bool erase) {
        drawing_window->select_view(top.id);flush();
        action("drawingShowEraseAction");
        auto* dialog=window.findChild<QDialog*>("drawingShowEraseDialog");check(dialog&&dialog->isVisible(),"Sheet Show/Erase missing");
        for(const auto* name:{"showEraseDimensions","showEraseConstruction","showEraseSymbols"}) {
            auto* control=dialog->findChild<QCheckBox*>(name);check(control,"Sheet Show/Erase filter missing");control->setChecked(false);
        }
        if(erase)dialog->findChild<QPushButton*>("showEraseErase")->click();
        flush();auto* rows=dialog->findChild<QTreeWidget*>("showEraseItems");
        std::cout<<"Sheet Show/Erase erase="<<erase<<" rows="<<(rows?rows->topLevelItemCount():-1)<<std::endl;
        if(rows)for(int i=0;i<rows->topLevelItemCount();++i)std::cout<<rows->topLevelItem(i)->toolTip(0).toStdString()<<std::endl;
        check(rows&&rows->topLevelItemCount()==4,"Show/Erase must offer exactly four Bend centerlines");
        for(int i=0;i<rows->topLevelItemCount();++i) {
            auto* item=rows->topLevelItem(i);
            check(item->toolTip(0).contains(" / sheet-bend-line:from:"),"Show/Erase offered a Bend boundary axis");
            rows->scrollToItem(item);flush();
            const auto rect=rows->visualItemRect(item);const QPointF point(rect.left()+9,rect.center().y());
            for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,point,QPointF(rows->viewport()->mapToGlobal(point.toPoint())),Qt::LeftButton,
                    type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(rows->viewport(),&event);
            }
            flush();check(item->checkState(0)==Qt::Checked,"Mouse did not select a Bend centerline");
        }
        return dialog;
    };
    auto* dialog=select_axes(false);dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
    check(visible()==0,"Show/Erase Cancel committed axes");
    dialog=select_axes(false);dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
    check(visible()==4,"Show/Erase OK omitted a middle Bend axis");
    action("undoAction");check(visible()==0,"Sheet axes Undo failed");
    action("redoAction");check(visible()==4,"Sheet axes Redo failed");
    action("saveDocumentAction");
    const auto expected=drawing_window->document_for_test().find_view(top.id)->model_annotations;
    check(drawing::DrawingDocument::load(drawing_file).find_view(top.id)->model_annotations==expected,"Sheet axes native persistence changed identities");
    drawing_window->fit_sheet();flush();window.grab().save(QString::fromStdWString((directory/"sheet-middle-axes-ui.png").wstring()));
    dialog=select_axes(true);dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
    check(visible()==0,"Show/Erase did not hide the Bend centerlines");
    action("undoAction");check(visible()==4,"Erase Undo did not restore axes");
    check(kernel::body_calculation_count.load()==calculations,"Sheet Show/Erase calculated material");
    std::cout<<"Sheet middle axes: actual four row mouse selections, Show/Erase, Cancel, Undo/Redo and native persistence passed\n";
}
