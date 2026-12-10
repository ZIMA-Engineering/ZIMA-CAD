#include "mechanics_copy_selection_ui_verification.inc"
int verify_derived_copy_save(QApplication& application, zima::app::AssemblyWorkspaceWindow& window,
    const std::filesystem::path& directory) {
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PATTERN_EXCLUSIONS_ONLY"))
        return zima::app::verify_pattern_exclusion_ui(application,directory);
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_COPY_MECHANICS_FILE"))
        return verify_mechanics_copy_selection(application,window,directory);
    using namespace zima;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    auto part=document::PartDocument::create_default();document::BodyHistoryGraph graph;
    const auto body=graph.create_body("First");auto first=test::rectangular_feature(part,{8,6,4});
    graph.insert({document::PartHistoryKind::Feature,first.id});
    auto cut=test::rectangular_feature(part,{2,1,4});cut.placement.x=2;cut.combine_mode=document::CombineMode::Subtract;
    graph.insert({document::PartHistoryKind::Feature,cut.id});
    static_cast<void>(graph.create_body("Later"));auto later=test::rectangular_feature(part,{8,6,4});later.placement.x=80;
    graph.insert({document::PartHistoryKind::Feature,later.id});graph.activate(body);
    part.history={first,cut,later};part.set_body_history(graph);
    kernel::OcctKernel kernel;const auto path=directory/"copy-save.prtz";
    part.save(path,kernel.evaluate_history(part.kernel_operations()));
    window.resize(1200,960);window.show();
    check(window.open_document_path(QString::fromStdString(path.string())),"Cannot open copy-save fixture");flush();
    auto* tree=window.findChild<QTreeWidget*>("documentTree");
    auto* save=window.findChild<QAction*>("saveDocumentAction");
    const auto row=[&](const std::string& id){for(QTreeWidgetItemIterator it(tree);*it;++it)
        if((*it)->data(0,Qt::UserRole).toString().toStdString()==id&&(*it)->data(0,Qt::UserRole+3)=="part-container")return *it;
        return static_cast<QTreeWidgetItem*>(nullptr);};
    const auto insertion_visible=[&]{for(QTreeWidgetItemIterator it(tree);*it;++it)
        if((*it)->data(0,Qt::UserRole+3)=="part-insert-here")return true;return false;};
    const auto start=[&](bool pattern){check(row(first.id),"Copy source row missing");tree->setCurrentItem(row(first.id));flush();
        window.findChild<QAction*>(pattern?"patternAction":"mirrorAction")->trigger();flush();
        auto* dialog=dynamic_cast<app::DerivedCopyDialog*>(window.findChild<QDialog*>(pattern?"patternDialog":"mirrorDialog"));
        check(dialog&&dialog->derived_copy.source_ids==std::vector<std::string>{first.id},"Copy source was not prefilled");return dialog;};
    auto* mirror=start(false);const auto mirror_id=mirror->pending.id;
    auto* source_table=mirror->findChild<QTableWidget*>("mirrorReferences");
    auto* plane_yz=mirror->findChild<QToolButton*>("copyReferencePresetYZ");
    auto* plane_table=mirror->findChild<QTableWidget*>("copyReferenceView");
    check(source_table&&source_table->rowCount()>=3&&
        source_table->verticalHeaderItem(0)&&
        source_table->verticalHeaderItem(0)->text()=="1",
        "Mirror source table does not start at row 1 or expose three entries");
    check(plane_yz&&plane_table&&plane_table!=source_table&&
        plane_table->columnCount()==2,
        "Mirror plane input is still coupled to its source table");
    auto* plane_xy=mirror->findChild<QToolButton*>("copyReferencePresetXY");
    check(plane_xy&&plane_xy->isChecked()&&
        mirror->derived_copy.reference.semantic_key=="origin:plane:xy",
        "New Mirror did not select its own XY plane");
    auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());
    check(view,"Mirror view is missing");
    const auto select_source=[&](app::DerivedCopyDialog* dialog,int row) {
        auto* table=dialog->findChild<QTableWidget*>("mirrorReferences");
        const QPointF point=table->visualItemRect(table->item(row,1)).center();
        auto camera=view->camera_state();camera[0]+=7.;camera[4]*=.73;
        view->set_camera_state(camera);flush();
        const auto before=view->camera_state();
        const auto state=window.execute_console_command("documents").data;
        for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,point,QPointF(table->viewport()->mapToGlobal(point.toPoint())),
                Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(table->viewport(),&event);
        }
        flush();
        check(view->camera_state()==before,"Source entry reframed the Mirror camera");
        check(window.execute_console_command("documents").data==state,"Source entry changed the document");
        return before;
    };
    static_cast<void>(select_source(mirror,0));
    mirror->arm(app::DerivedCopyDialog::first_source_field+1);
    mirror->set_source(cut.id,QStringLiteral("Cut"));flush();
    check(mirror->derived_copy.source_ids==
        std::vector<std::string>{first.id,cut.id},
        "Mirror did not retain two ordered source rows");
    plane_yz->click();flush();
    check(mirror->derived_copy.source_ids==
        std::vector<std::string>{first.id,cut.id},
        "Selecting a Mirror plane changed its independent sources");
    auto* eye=source_table->cellWidget(1,2)->findChild<QToolButton*>();check(view&&eye&&eye->isEnabled(),"Mirror second-source inspection unavailable");
    const auto draft_state=window.execute_console_command("documents").data;eye->click();flush();
    check(mirror->inspected(app::DerivedCopyDialog::first_source_field+1),"Mirror source eye did not retain inspection state");
    check(!view->container_inspection_wire().empty(),"Mirror source eye omitted authored wire");
    check(window.execute_console_command("documents").data==draft_state,"Mirror source eye modified its document");
    eye->click();flush();check(view->container_inspection_wire().empty(),"Mirror source eye did not clear its own inspection");
    mirror->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    check(row(mirror_id)&&insertion_visible(),"Mirror OK failed to restore Insert Here without regeneration");
    window.show_tree_item_properties(row(mirror_id));flush();
    mirror=dynamic_cast<app::DerivedCopyDialog*>(window.findChild<QDialog*>("mirrorDialog"));
    check(mirror->findChild<QToolButton*>("copyReferencePresetYZ")->isChecked(),
        "Editing Mirror replaced the stored YZ plane with the creation default");
    const auto edit_camera=select_source(mirror,0);
    mirror->reject();flush();
    check(view->camera_state()==edit_camera,"Mirror Cancel changed the camera");
    check(insertion_visible(),"Mirror Cancel failed to restore Insert Here without regeneration");
    window.findChild<QAction*>("undoAction")->trigger();flush();check(!row(mirror_id),"Mirror Undo failed");
    check(insertion_visible(),"Mirror Undo lost Insert Here");
    auto* pattern=start(true);const auto pattern_id=pattern->pending.id;
    pattern->arm(app::DerivedCopyDialog::first_source_field+1);
    pattern->set_source(cut.id,QStringLiteral("Cut"));flush();
    check(pattern->derived_copy.source_ids==
        std::vector<std::string>{first.id,cut.id},
        "Pattern did not retain two ordered source rows");
    pattern->findChild<QComboBox*>("patternMode")->setCurrentIndex(1);
    pattern->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    check(row(pattern_id)&&insertion_visible(),"Pattern OK failed to restore Insert Here without regeneration");check(save&&save->isEnabled(),"Save is disabled after copy commit");
    save->trigger();flush();
    const auto stored=document::PartDocument::load(path);const auto* feature=stored.find_container(pattern_id);
    check(feature&&feature->derived_copy.source_ids==
        std::vector<std::string>{first.id,cut.id},
        "Saved Part is missing the committed multi-source circular Pattern");
    std::cout<<"Derived copy save after Undo and branching passed\n";return 0;
}
