void verify_surface_network_ui(QApplication& application,AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    auto part=document::PartDocument::create_default();document::BodyHistoryGraph graph;
    const auto body=graph.create_body("Network UI");part.set_body_history(graph);
    const auto path=directory/"surface-network-ui.prtz";part.save(path);
    check(window.open_document_path(QString::fromStdString(path.string())),"Cannot open guide network document");flush();
    check(window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",body}}}}.dump())).ok,"Cannot activate network Body");flush();
    const auto editor=[&]{return dynamic_cast<GeneralSurfaceDialog*>(window.findChild<QWidget*>("generalSurfaceDialog"));};
    const auto revision=[&]{return window.execute_console_command("documents").data;};
    const auto original=revision();const auto calls=kernel::body_calculation_count.load();
    window.findChild<QAction*>("generalSurfaceAction")->trigger();flush();auto* parent=editor();check(parent,"Network editor missing");
    const auto id=parent->pending.id;
    auto* perimeter=parent->findChild<QTableWidget*>("generalSurfaceBoundaries");
    auto* guides=parent->findChild<QTableWidget*>("generalSurfaceGuides");
    check(perimeter&&guides&&perimeter->rowCount()==5&&guides->rowCount()==1,"Network tables are not separate");
    const std::array<std::array<double,4>,4> lines{{{-50,-40,50,-40},{50,-40,50,40},{50,40,-50,40},{-50,40,-50,-40}}};
    for(unsigned i=0;i<4;++i) {
        auto sketch=sketcher::Sketch::from_serialized(parent->pending.general_surface.boundaries[i].sketch_serialized);
        static_cast<void>(sketch.add_segment(lines[i][0],lines[i][1],lines[i][2],lines[i][3]));parent->set_sketch(i,sketch);
    }
    guides->cellClicked(0,3);flush();
    auto* child=dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("generalSurfaceSketchProperties"));
    check(child&&parent->pending.general_surface.boundaries.size()==5&&parent->pending.general_surface.boundaries.back().guide,
        "Guide Sketch did not use the owned Sketch editor");
    child->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    auto& definition=parent->pending.general_surface.boundaries[4];
    auto sketch=sketcher::Sketch::from_serialized(definition.sketch_serialized);
    static_cast<void>(sketch.add_bspline({{-50,0},{0,-16},{50,0}},2));
    definition.sketch_feature->placement.rotation_x=definition.sketch_feature->placement.absolute_rotation_x=90;
    parent->set_sketch(4,sketch);
    qobject_cast<QComboBox*>(guides->cellWidget(1,2))->setCurrentIndex(1);guides->cellClicked(1,3);flush();
    auto* curve=dynamic_cast<ConstructionPropertiesDialog*>(window.findChild<QWidget*>("constructionPropertiesDialog"));
    // The ordinary owned Curve editor retains the same native class and fields.
    if(!curve)for(auto* candidate:window.findChildren<QWidget*>())if(auto* found=dynamic_cast<ConstructionPropertiesDialog*>(candidate);found&&found->isVisible())curve=found;
    check(curve&&parent->pending.general_surface.boundaries.back().guide&&parent->pending.general_surface.boundaries.back().curve,
        "Guide 3D Curve did not use the owned Curve editor");
    curve->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    auto& owned=*parent->pending.general_surface.boundaries[5].curve;owned.curve_type=document::Curve3DType::InterpolatingSpline;
    for(const auto p:{kernel::Vec3{0,-40,0},kernel::Vec3{0,0,-8},kernel::Vec3{0,40,0}}){auto point=document::create_owned_point(owned.id);point.origin=p;owned.curve_points.push_back(point);}
    parent->refresh();parent->changed();flush();
    const auto guides_before=parent->pending.general_surface;
    guides->cellWidget(0,0)->findChild<QCheckBox*>()->click();flush();
    parent->findChild<QPushButton*>("generalSurfaceMoveDown")->click();flush();
    check(parent->pending.general_surface.boundaries[4].curve&&parent->pending.general_surface.boundaries[5].sketch_feature&&
        guides->cellWidget(1,0)->findChild<QCheckBox*>()->isChecked(),"Guide reordering lost selected identity");
    parent->findChild<QPushButton*>("generalSurfaceMoveUp")->click();flush();
    check(parent->pending.general_surface==guides_before,"Guide reordering changed owned definitions");
    guides->cellWidget(0,4)->findChild<QToolButton*>()->click();flush();
    check(parent->inspected_boundaries().size()==1&&guides->cellWidget(0,0)->findChild<QCheckBox*>()->isChecked(),
        "Guide inspection changed ordering selection");
    guides->cellWidget(0,4)->findChild<QToolButton*>()->click();flush();
    const auto fixed_height=guides->rowHeight(0);parent->resize(parent->width()+80,parent->height()+80);flush();
    check(guides->rowHeight(0)==fixed_height&&perimeter->rowHeight(0)==fixed_height,"Network resize stretched row heights");
    check(revision()==original&&kernel::body_calculation_count.load()==calls,"Guide editing calculated or committed pending geometry");
    parent->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Valid guide network did not close on OK");
    auto* save=window.findChild<QAction*>("saveDocumentAction");save->trigger();flush();
    std::vector<kernel::BodyResult> cache;auto saved=document::PartDocument::load(path,&cache);
    check(saved.find_container(id)&&cache.back().calculation_errors.empty(),"Saved guide network is unresolved");
    const auto stored=saved.find_container(id)->general_surface;
    check(stored.boundaries.size()==6&&stored.boundaries[4].guide&&stored.boundaries[5].guide,"Native file lost guide roles");
    const auto reopen=[&] {
        auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* item{};
        for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==id&&(*it)->data(0,Qt::UserRole+3)=="part-container"){item=*it;break;}
        check(item,"Network Tree row missing");window.show_tree_item_properties(item);flush();check(editor(),"Network Properties missing");return editor();
    };
    auto* dialog=reopen();auto count=kernel::body_calculation_count.load();const auto before=revision();
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    check(!editor()&&revision()==before&&kernel::body_calculation_count.load()==count,"Unchanged network OK calculated or created Undo");
    dialog=reopen();dialog->pending.general_surface.boundaries[5].curve->curve_points[1].origin.z=-12;
    dialog->refresh();dialog->changed();dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    check(revision()==before&&kernel::body_calculation_count.load()==count,"Guide Cancel changed saved state");
    dialog=reopen();dialog->pending.general_surface.boundaries[5].curve->curve_points[1].origin.z=-12;
    dialog->refresh();dialog->changed();dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    check(editor()&&revision()==before,"First incompatible guide OK committed or closed");count=kernel::body_calculation_count.load();
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    check(!editor()&&kernel::body_calculation_count.load()==count,"Second failed network OK recalculated");
    window.findChild<QAction*>("undoAction")->trigger();flush();save->trigger();flush();
    check(document::PartDocument::load(path).find_container(id)->general_surface==stored,"Failed guide definition Undo did not restore network");
    std::cout<<"PASS guide network GUI: two tables, owned editors, ordering, inspection, resizing, private draft, OK, Cancel, native roles and two-step failure.\n";
}
