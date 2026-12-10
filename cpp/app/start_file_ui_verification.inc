// Included in the New Document GUI matrix after its ordinary creation checks.
if(language=="cs") {
    for(const auto* kind:{"Part","Assembly","Drawing"}) {
        window.findChild<QAction*>("globalSettingsAction")->trigger();flush();
        auto* options=window.findChild<QDialog*>("globalSettingsDialog");check(options,"Start-file settings did not open");
        auto* tabs=options->findChild<QTabWidget*>("globalSettingsSections");
        tabs->setCurrentWidget(options->findChild<QWidget*>(QString("global")+kind+"Settings"));flush();
        const QString extension=QString(kind)=="Part"?"prtz":QString(kind)=="Assembly"?"asmz":"drwz";
        const auto path=directory.filePath(QString("custom-start-")+kind+"."+extension);
        QTimer picker;QObject::connect(&picker,&QTimer::timeout,&window,[&] {
            if(auto* file=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
                picker.stop();file->selectFile(path);QMetaObject::invokeMethod(file,"accept",Qt::QueuedConnection);
            }
        });
        picker.start(10);options->findChild<QPushButton*>(QString("create")+kind+"Template")->click();picker.stop();flush();
        check(!window.findChild<QDialog*>("globalSettingsDialog")&&QFileInfo::exists(path),"Create start file failed to save and open");
        check(!QFileInfo::exists(path+".1"),"Start-file creation made a numbered backup");
        window.findChild<QAction*>("globalSettingsAction")->trigger();flush();
        options=window.findChild<QDialog*>("globalSettingsDialog");
        auto* field=options->findChild<QComboBox*>(QString("global")+kind+"Template");check(field,"Start-file field is missing");
        picker.start(10);options->findChild<QPushButton*>(QString("browse")+kind+"Template")->click();picker.stop();flush();
        const auto stored=field->currentText();field->setCurrentText("missing."+extension);
        options->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(window.findChild<QDialog*>("globalSettingsDialog")==options,"Missing start file was accepted");
        field->setCurrentText(stored);
        options->findChild<QPushButton*>(QString("open")+kind+"Template")->click();flush();
        check(!window.findChild<QDialog*>("globalSettingsDialog"),"Open start file failed");
        create(QString(kind).toLower(),QString("from-custom-")+kind);
        if(QString(kind)=="Part")check(window.findChild<QAction*>("featurePrototypeAction")->isEnabled(),"Custom Start Part did not activate its Body");
    }
    kernel::OcctKernel engine;auto source=document::PartDocument::create_default();source.name="View defaults";
    auto block=test::rectangular_feature(source,{24,16,9});source.history={block};
    document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Body"));
    graph.insert({document::PartHistoryKind::Feature,block.id});source.set_body_history(graph);
    const auto source_path=std::filesystem::u8path(directory.filePath("view-defaults.prtz").toStdString());
    source.save(source_path,engine.evaluate_history(source.kernel_operations()));
    auto drawing=drawing::DrawingDocument::create_default();drawing.source_document_id=source.document_id;drawing.source_path=source_path;
    const auto drawing_path=std::filesystem::u8path(directory.filePath("view-defaults.drwz").toStdString());drawing.save(drawing_path);
    check(window.open_document_path(QString::fromStdString(document::path_to_utf8(drawing_path))),"Cannot open first-view fixture");flush();
    auto* dw=dynamic_cast<app::DrawingWindow*>(window.findChild<QWidget*>("drawingWorkspace"));check(dw,"Drawing workspace is missing");
    auto* canvas=dw->findChild<QWidget*>("drawingCanvas");check(canvas,"Drawing canvas is missing");
    const QStringList orientations{"front","back","left","right","top","bottom","isometric"};
    for(int index=0;index<orientations.size();++index) {
        window.findChild<QAction*>("globalSettingsAction")->trigger();flush();
        auto* options=window.findChild<QDialog*>("globalSettingsDialog");
        auto* orientation=options->findChild<QComboBox*>("globalDrawingViewOrientation");orientation->setCurrentIndex(index);
        options->findChild<QComboBox*>("globalDrawingViewStyle")->setCurrentIndex(index%4);
        options->findChild<QComboBox*>("globalDrawingTangentEdges")->setCurrentIndex(index%3);
        const bool properties=index%2==0;
        options->findChild<QCheckBox*>("globalDrawingPropertiesAfterPlacement")->setChecked(properties);
        options->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        const auto count=dw->document_for_test().sheets.front().views.size();
        const auto calculations=kernel::body_calculation_count.load();
        auto* insert=window.findChild<QAction*>("insertDrawingViewAction");check(insert&&insert->isEnabled(),"Insert view is disabled");
        insert->trigger();flush();
        check(dw->document_for_test().sheets.front().views.size()==count,"Placement inserted a view before confirmation");
        QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(canvas,&escape);flush();
        check(dw->document_for_test().sheets.front().views.size()==count,"Placement Escape changed the drawing");
        insert->trigger();flush();
        const auto point=dw->sheet_rectangle_for_test().center();
        QMouseEvent press(QEvent::MouseButtonPress,point,QPointF(canvas->mapToGlobal(point.toPoint())),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease,point,QPointF(canvas->mapToGlobal(point.toPoint())),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(canvas,&press);QApplication::sendEvent(canvas,&release);flush();
        auto* editor=window.findChild<QDialog*>("drawingViewProperties");
        check(bool(editor)==properties,"View placement ignored the Properties preference");
        if(editor) {
            check(editor->findChild<QComboBox*>("drawingViewOrientation")->currentIndex()==index&&
                editor->findChild<QComboBox*>("drawingViewDisplay")->currentIndex()==index%4&&
                editor->findChild<QComboBox*>("drawingTangentEdgeStyle")->currentIndex()==index%3,"Placement preview lost initial view preferences");
            editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        }
        check(dw->document_for_test().sheets.front().views.size()==count+1,"First view did not commit");
        const auto& view=dw->document_for_test().sheets.front().views.back();
        const auto camera=drawing::standard_camera(static_cast<drawing::ViewOrientation>(index));
        check(int(view.orientation)==index&&int(view.display_style)==index%4&&int(view.tangent_edge_style)==index%3&&
            view.camera.horizontal==camera.horizontal&&view.camera.vertical==camera.vertical&&view.camera.depth==camera.depth,
            "Committed first view differs from its selected camera/display defaults");
        check(kernel::body_calculation_count.load()==calculations,"Inserting a Drawing view recalculated a model Body");
        window.findChild<QAction*>("undoAction")->trigger();flush();
        check(dw->document_for_test().sheets.front().views.size()==count,"First-view Undo failed");
        window.findChild<QAction*>("redoAction")->trigger();flush();
        check(dw->document_for_test().sheets.front().views.size()==count+1,"First-view Redo failed");
    }
    window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
    check(drawing::DrawingDocument::load(drawing_path).sheets.front().views.size()==7,"View defaults did not survive native save/reopen");
    const auto project_b=directory.filePath("project-b"),global_only=directory.filePath("without-config");
    check(QDir().mkpath(project_b)&&QDir().mkpath(global_only),"Cannot create project settings fixtures");
    {QSettings project(project_b+"/config.ini",QSettings::IniFormat);
        project.setValue("Drawing/ViewOrientation","back");project.setValue("Drawing/TangentEdges","thin");
        project.setValue("Drawing/PropertiesAfterPlacement",true);
        project.setValue("Browser/HomePage","https://example.invalid/project-b");project.sync();}
    for(const auto& target:{project_b,global_only,directory.path()}) {
        QTimer picker;QObject::connect(&picker,&QTimer::timeout,&window,[&] {
            if(auto* file=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
                picker.stop();file->setDirectory(target);file->selectFile(target);QMetaObject::invokeMethod(file,"accept",Qt::QueuedConnection);
            }
        });
        picker.start(10);window.findChild<QAction*>("workingDirectoryAction")->trigger();picker.stop();flush();
        const auto expected=app::ApplicationSettings::load(target);
        window.findChild<QAction*>("globalSettingsAction")->trigger();flush();
        auto* options=window.findChild<QDialog*>("globalSettingsDialog");
        check(options->findChild<QComboBox*>("globalDrawingViewOrientation")->currentData()==expected.drawing_view_orientation&&
            options->findChild<QComboBox*>("globalDrawingTangentEdges")->currentData()==expected.drawing_tangent_edges,
            "Working-directory change retained another project's view defaults");
        options->reject();flush();
        window.findChild<QAction*>("insertDrawingViewAction")->trigger();flush();
        const auto point=dw->sheet_rectangle_for_test().center();
        QMouseEvent press(QEvent::MouseButtonPress,point,QPointF(canvas->mapToGlobal(point.toPoint())),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease,point,QPointF(canvas->mapToGlobal(point.toPoint())),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(canvas,&press);QApplication::sendEvent(canvas,&release);flush();
        auto* editor=window.findChild<QDialog*>("drawingViewProperties");
        if(expected.drawing_view_properties_after_placement) {
            check(editor&&editor->findChild<QComboBox*>("drawingViewOrientation")->currentIndex()==orientations.indexOf(expected.drawing_view_orientation),
                "View insertion ignored the current project's config or global fallback");
            editor->reject();flush();
        } else {
            check(!editor&&int(dw->document_for_test().sheets.front().views.back().orientation)==orientations.indexOf(expected.drawing_view_orientation),
                "Direct placement ignored the current project's config");
            window.findChild<QAction*>("undoAction")->trigger();flush();
        }
    }
}
