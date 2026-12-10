int verify_reference_repair(QApplication& application,
        zima::app::AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    using namespace zima;
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto click=[&](QWidget* target,QPoint position) {
        const QPointF local(position),global(target->mapToGlobal(position));
        QMouseEvent press(QEvent::MouseButtonPress,local,global,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease,local,global,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(target,&press);QApplication::sendEvent(target,&release);flush();
    };
    const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
        const auto result=window.execute_console_command(QString::fromStdString(commands::Json{
            {"command",command},{"arguments",std::move(args)}}.dump()));
        if(!result.ok)throw std::runtime_error(std::string(command)+": "+result.message);
        flush();return result.data;
    };
    window.resize(1280,900);window.show();flush();
    auto document=document::PartDocument::create_default();document.name="repair-guide";
    auto first=test::rectangular_feature(document,{20,15,12});first.name="First missing support";
    auto second=test::rectangular_feature(document,{24,18,8});second.name="Second missing support";
    first.placement.reference_valid=false;second.placement.reference_valid=false;
    first.placement.references={document::ConstructionReference{{},"missing-first-support","origin:point"}};
    second.placement.references={document::ConstructionReference{{},"missing-second-support","origin:point"}};
    document.history={first,second};
    kernel::OcctKernel kernel;
    document.save(directory/"repair-guide.prtz",kernel.evaluate_history(document.kernel_operations()));
    check(window.open_document_path(QString::fromStdString((directory/"repair-guide.prtz").string())),"Repair guide fixture did not open");
    flush();
    auto* tree=window.findChild<QTreeWidget*>("documentTree");
    auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));
    auto* action=window.findChild<QAction*>("repairReferencesAction");
    check(tree&&view&&action,"Repair guide entry points missing");
    const auto packet=[&] {
        kernel::BodyResult value;value.mesh=view->mesh();
        // Full publication and a retained annotation suffix can order datums
        // differently. Compare every datum field by persistent identity, not
        // its temporary array index; geometry and frame checks remain exact.
        const auto order=[](auto& values) {
            std::stable_sort(values.begin(),values.end(),[](const auto& a,const auto& b) {
                const auto key=[](const auto& r){return std::tie(r.instance_path,r.owner_id,r.semantic_key);};
                return key(a.reference)<key(b.reference);
            });
        };
        order(value.mesh.points);order(value.mesh.axes);
        order(value.mesh.original_references.points);order(value.mesh.original_references.axes);
        return document::serialize_body_result(value,false);
    };
    const auto guide=[&]() -> app::ReferenceRepairDialog* {
        for(auto* candidate:window.findChildren<QDialog*>())
            if(auto* value=dynamic_cast<app::ReferenceRepairDialog*>(candidate);value&&value->isVisible())return value;
        return nullptr;
    };
    const auto await_guide=[&] {
        QElapsedTimer wait;wait.start();
        while(!guide()&&wait.elapsed()<3000) {
            flush();QThread::msleep(1);
        }
    };
    const auto editor=[&]() -> app::PrimitivePropertiesDialog* {
        for(auto* candidate:window.findChildren<QDialog*>())
            if(auto* value=dynamic_cast<app::PrimitivePropertiesDialog*>(candidate);value&&value->isVisible())return value;
        return nullptr;
    };
    const auto docs=run("documents"),initial=packet();
    const auto calls=kernel::body_calculation_count.load();
    QElapsedTimer opened;opened.start();action->trigger();flush();
    if(!guide())for(QTreeWidgetItemIterator it(tree);*it;++it)
        if(!(*it)->data(0,app::reference_object_role).toString().isEmpty())
            std::cerr<<"Repair row "<<(*it)->text(0).toStdString()<<" issue="
                <<(*it)->data(0,app::reference_issue_role).toString().toStdString()<<'\n';
    check(guide(),"Repair guide did not open");
    std::cout<<"Repair guide opening ms="<<opened.nsecsElapsed()/1e6<<'\n';
    check(guide()->grab().save(QString::fromStdString((directory/"reference-repair.png").string())),"Repair guide capture failed");
    auto* list=guide()->findChild<QListWidget*>("referenceRepairItems");
    check(list&&list->count()==2&&list->item(0)->data(Qt::UserRole).toString().toStdString()==first.id,
        "Repair guide duplicates owned rows or changes history order");
    guide()->findChild<QPushButton*>("referenceRepairSkip")->click();flush();
    check(list->currentRow()==1&&tree->currentItem()->data(0,Qt::UserRole).toString().toStdString()==second.id,
        "Repair guide Skip did not select the next history item");
    check(run("documents")==docs&&packet()==initial&&kernel::body_calculation_count.load()==calls,
        "Repair navigation modified or calculated the document");
    // The shared middle-button confirmation must close this navigation window,
    // without treating the skipped feature as repaired.
    {
        const QPointF pixel(view->width()/2.,view->height()/2.);
        QMouseEvent event(QEvent::MouseButtonDblClick,pixel,QPointF(view->mapToGlobal(pixel.toPoint())),
            Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
        QApplication::sendEvent(view,&event);flush();
    }
    check(!guide()&&run("documents")==docs&&packet()==initial,"Repair guide MMB confirmation committed a skipped issue");
    action->trigger();flush();check(guide(),"Repair guide could not be resumed");
    guide()->findChild<QPushButton*>("referenceRepairEdit")->click();flush();
    check(editor()&&!guide(),"Repair guide did not hand off to ordinary Properties");
    editor()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    check(guide()&&guide()->findChild<QListWidget*>("referenceRepairItems")->count()==2,
        "Cancelled repair lost issues or failed to restore the guide");
    check(run("documents")==docs&&packet()==initial,"Cancelled repair changed its input");
    guide()->findChild<QPushButton*>("referenceRepairEdit")->click();flush();
    check(editor(),"Owned Sketch repair Properties missing");
    auto* open_sketch=editor()->findChild<QPushButton*>("featureSketchButton");
    if(!open_sketch)open_sketch=editor()->findChild<QPushButton*>("primitiveOwnSketchButton");
    check(open_sketch,"Owned Sketch repair entry missing");open_sketch->click();flush();
    QEventLoop sketch_wait;QTimer::singleShot(150,&sketch_wait,&QEventLoop::quit);sketch_wait.exec();flush();
    check(!guide()&&!editor(),"Repair guide interrupted its owned Sketch editor");
    auto* cancel_sketch=window.findChild<QAction*>("cancelSketchAction");
    check(cancel_sketch&&cancel_sketch->isEnabled(),"Owned repair Sketch is not active");
    cancel_sketch->trigger();flush();
    check(editor()&&!guide(),"Owned Sketch Cancel did not restore ordinary Properties");
    editor()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();await_guide();
    check(guide()&&run("documents")==docs&&packet()==initial,"Owned Sketch round trip changed the repair input");
    guide()->findChild<QPushButton*>("referenceRepairEdit")->click();flush();
    check(editor(),"Repair editor could not reopen");
    auto* placement=editor()->findChild<QTableWidget*>("primitiveReferenceTable");
    check(placement,"Repair placement table missing");
    auto* clear_support=placement->cellWidget(0,0)->findChild<QPushButton*>();
    check(clear_support,"Missing support clear action missing");clear_support->click();flush();
    click(placement->viewport(),placement->visualItemRect(placement->item(0,1)).center());
    QTreeWidgetItem* origin{};
    for(QTreeWidgetItemIterator it(tree);*it;++it)
        if((*it)->data(0,Qt::UserRole).toString().toStdString()==document.document_id+":origin") {origin=*it;break;}
    check(origin,"Repair source Origin missing");
    for(auto* ancestor=origin->parent();ancestor;ancestor=ancestor->parent())ancestor->setExpanded(true);
    tree->scrollToItem(origin);flush();
    click(tree->viewport(),tree->visualItemRect(origin).center());
    check(std::ranges::none_of(editor()->pending_value().placement.references,[](const auto& reference) {
        return reference.owner_id=="missing-first-support";
    }),"Tree click did not replace the missing support");
    check(editor()->pending_value().placement.reference_valid,"Repair replacement did not resolve the reference");
    check(editor()->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),"Repair OK unexpectedly disabled");
    editor()->buttons()->button(QDialogButtonBox::Ok)->click();flush();await_guide();
    if(guide())std::cout<<"Repair remaining issues="<<guide()->findChild<QListWidget*>("referenceRepairItems")->count()<<'\n';
    check(guide()&&guide()->findChild<QListWidget*>("referenceRepairItems")->count()==1,
        "Completed repair did not remove the resolved item");
    check(guide()->findChild<QListWidget*>("referenceRepairItems")->item(0)->data(Qt::UserRole).toString().toStdString()==second.id,
        "Repair guide removed a skipped definition");
    guide()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    check(!guide()&&run("documents")!=docs,"Closing guide discarded a completed repair");
    run("save");
    const auto saved=document::PartDocument::load(directory/"repair-guide.prtz");
    check(saved.find_container(first.id)->placement.reference_valid&&!saved.find_container(second.id)->placement.reference_valid,
        "Native reopening lost repaired/skipped reference states");
    run("undo");action->trigger();flush();
    check(guide()&&guide()->findChild<QListWidget*>("referenceRepairItems")->count()==2,"Repair Undo lost the unresolved definition");
    guide()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    run("redo");action->trigger();flush();
    check(guide()&&guide()->findChild<QListWidget*>("referenceRepairItems")->count()==1,"Repair Redo did not restore the replacement");
    guide()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    auto assembly=assembly::AssemblyDocument::create_default();assembly.name="assembly-repair-guide";
    auto point=assembly::AssemblyDocument::create_construction(document::ConstructionKind::Point);
    point.name="Missing Assembly point";point.origin={13,-7,4};point.reference_valid=false;
    point.definition=document::ConstructionDefinition::PointReference;
    point.references.push_back({{},"removed-support","point"});
    auto axis=assembly::AssemblyDocument::create_construction(document::ConstructionKind::Axis);
    axis.name="Missing Assembly axis";axis.origin={25,6,-3};axis.reference_valid=false;
    axis.references.push_back({{},"removed-support","point"});
    assembly.constructions={point,axis};
    assembly.save(directory/"assembly-repair-guide.asmz");
    action->trigger();flush();const QPointer<app::ReferenceRepairDialog> previous_guide=guide();
    check(previous_guide,"Context-change fixture did not reopen its guide");
    check(window.open_document_path(QString::fromStdString((directory/"assembly-repair-guide.asmz").string())),
        "Assembly repair fixture did not open");flush();
    check(!previous_guide||!previous_guide->isVisible(),"Old repair guide survived opening a different document");
    const auto assembly_docs=run("documents"),assembly_packet=packet();
    const auto assembly_calls=kernel::body_calculation_count.load();
    action->trigger();flush();
    check(guide()&&guide()->findChild<QListWidget*>("referenceRepairItems")->count()==2,"Assembly guide lost its reference failures");
    guide()->findChild<QPushButton*>("referenceRepairEdit")->click();flush();
    app::ConstructionPropertiesDialog* construction{};
    for(auto* candidate:window.findChildren<QDialog*>())
        if(auto* value=dynamic_cast<app::ConstructionPropertiesDialog*>(candidate);value&&value->isVisible())construction=value;
    check(construction&&!guide(),"Assembly guide did not reuse Construction Properties");
    construction->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
    check(guide()&&guide()->findChild<QListWidget*>("referenceRepairItems")->count()==2,"Assembly Cancel discarded unresolved references");
    guide()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    const auto assembly_after_docs=run("documents"),assembly_after_packet=packet();
    if(assembly_after_docs!=assembly_docs||assembly_after_packet!=assembly_packet||
            kernel::body_calculation_count.load()!=assembly_calls) {
        std::cerr<<"Assembly repair document diff="<<commands::Json::diff(assembly_docs,assembly_after_docs).dump()<<'\n'
            <<"Assembly repair packet diff="<<commands::Json::diff(assembly_packet,assembly_after_packet).dump()<<'\n'
            <<"Assembly repair kernel calls before="<<assembly_calls<<" after="<<kernel::body_calculation_count.load()<<'\n';
    }
    check(assembly_after_docs==assembly_docs&&assembly_after_packet==assembly_packet&&kernel::body_calculation_count.load()==assembly_calls,
        "Assembly guide navigation or Cancel changed its native state");
    QTimer messages;
    QObject::connect(&messages,&QTimer::timeout,&window,[&] {
        for(auto* message:window.findChildren<QMessageBox*>())if(message->isVisible())message->accept();
    });
    messages.start(100);
    window.findChild<QAction*>("regenerateAssemblyAction")->trigger();flush();messages.stop();
    check(guide()&&guide()->findChild<QListWidget*>("referenceRepairItems")->count()==2,"Explicit Assembly regeneration did not offer unresolved reference repair");
    guide()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    run("save");
    const auto restored=assembly::AssemblyDocument::load(directory/"assembly-repair-guide.asmz");
    check(restored.find_construction(point.id)->origin==point.origin &&
        restored.find_construction(axis.id)->origin==axis.origin &&
        !restored.find_construction(point.id)->reference_valid,
        "Skipped Assembly repair lost its last valid frame or unresolved state");
    auto multibody=document::PartDocument::create_default();
    const auto body_id=multibody.body_history.create_body("Repair Body");
    auto feature=test::rectangular_feature(multibody,{11,17,6});
    feature.name="Repair Body child";
    multibody.insert_history_entry(document::PartHistoryKind::Feature,feature.id);
    multibody.history.push_back(feature);
    const auto valid_body=kernel.evaluate_history(multibody.kernel_operations());
    auto broken_body=*multibody.body_history.find(body_id);
    broken_body.scope.placement.reference_valid=false;
    broken_body.scope.placement.references={document::ConstructionReference{{},"missing-body-support","origin:point"}};
    multibody.body_history.update_body(broken_body);
    multibody.find_container(feature.id)->placement.reference_valid=false;
    multibody.find_container(feature.id)->placement.references={document::ConstructionReference{{},"missing-feature-support","origin:point"}};
    static_cast<void>(multibody.body_history.create_body("Other active Body"));
    multibody.save(directory/"multibody-repair.prtz",valid_body);
    check(window.open_document_path(QString::fromStdString((directory/"multibody-repair.prtz").string())),
        "Multibody repair fixture did not open");flush();action->trigger();flush();
    check(guide(),"Body repair guide missing");
    list=guide()->findChild<QListWidget*>("referenceRepairItems");
    check(list->count()==2&&list->item(0)->data(Qt::UserRole).toString().toStdString()==body_id&&
        list->item(1)->data(Qt::UserRole).toString().toStdString()==feature.id,
        "Body and child failures were merged or reordered");
    list->setCurrentRow(1);guide()->findChild<QPushButton*>("referenceRepairEdit")->click();flush();
    check(editor(),"Repair did not activate the child's owning Body");
    editor()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    check(guide()&&guide()->findChild<QListWidget*>("referenceRepairItems")->count()==2,
        "Body activation or Cancel lost a repair item");
    guide()->findChild<QListWidget*>("referenceRepairItems")->setCurrentRow(0);
    guide()->findChild<QPushButton*>("referenceRepairEdit")->click();flush();
    app::BodyPropertiesDialog* body_editor{};
    for(auto* candidate:window.findChildren<QDialog*>())
        if(auto* value=dynamic_cast<app::BodyPropertiesDialog*>(candidate);value&&value->isVisible())body_editor=value;
    check(body_editor&&!guide(),"Body repair did not open ordinary Body Properties");
    body_editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
    check(guide()&&guide()->findChild<QListWidget*>("referenceRepairItems")->count()==2,"Body Properties Cancel lost the guide");
    guide()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();run("save");
    const auto reopened_body=document::PartDocument::load(directory/"multibody-repair.prtz");
    check(reopened_body.body_history.active_body_id()==body_id&&
        reopened_body.body_history.find(body_id)->scope.placement==broken_body.scope.placement&&
        !reopened_body.find_container(feature.id)->placement.reference_valid,
        "Body repair navigation changed the last frame or child reference");
    auto source=document::PartDocument::create_default();source.name="Relocated source";
    static_cast<void>(source.body_history.create_body("Source Body"));
    auto source_feature=test::rectangular_feature(source,{9,7,5});source.history={source_feature};
    source.insert_history_entry(document::PartHistoryKind::Feature,source_feature.id);
    const auto source_geometry=kernel.evaluate_history(source.kernel_operations());
    const auto relocated=directory/"relocated-repair-source.prtz";
    source.save(relocated,source_geometry);
    auto missing=assembly::AssemblyDocument::create_default();missing.name="Source repair";
    auto occurrence=assembly::AssemblyDocument::create_part_occurrence("Relocated source",source.document_id,
        directory/"absent-repair-source.prtz",source_geometry.back());
    occurrence.placement.x=37;occurrence.placement.y=-11;occurrence.placement.rotation_z=23;
    missing.components={occurrence};const auto missing_file=directory/"source-repair.asmz";missing.save(missing_file);
    check(window.open_document_path(QString::fromStdString(missing_file.string())),"Missing-source repair Assembly did not open");flush();
    const auto missing_docs=run("documents"),missing_packet=packet();
    action->trigger();flush();
    check(guide()&&guide()->findChild<QListWidget*>("referenceRepairItems")->count()==1,"Missing source file did not enter the repair guide");
    const auto component_editor=[&]() -> app::ComponentPropertiesDialog* {
        for(auto* candidate:window.findChildren<QDialog*>())
            if(auto* value=dynamic_cast<app::ComponentPropertiesDialog*>(candidate);value&&value->isVisible())return value;
        return nullptr;
    };
    // Missing-source Properties already asks for the source before opening its
    // editor. Reuse that lifecycle: picker Cancel changes nothing; accepting a
    // source commits relinking, then ordinary Properties edits the repaired item.
    const auto pick_source=[&](bool accept_source) {
        bool picked=false;QTimer choose;choose.setInterval(20);
        QObject::connect(&choose,&QTimer::timeout,&window,[&] {
            if(auto* picker=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
                choose.stop();picked=true;
                if(accept_source) {
                    picker->selectFile(QString::fromStdString(relocated.string()));
                    QMetaObject::invokeMethod(picker,"accept",Qt::DirectConnection);
                } else picker->reject();
            }
        });
        choose.start();guide()->findChild<QPushButton*>("referenceRepairEdit")->click();flush();choose.stop();
        check(picked,"Source repair did not use the ordinary missing-source picker");
    };
    pick_source(false);await_guide();
    check(guide()&&!component_editor()&&run("documents")==missing_docs&&packet()==missing_packet,
        "Missing-source picker Cancel changed the occurrence");
    check(!guide()->findChild<QLabel*>("propertiesSubmitError")->isVisible(),
        "Missing-source picker Cancel was incorrectly reported as a failed repair");
    pick_source(true);
    check(component_editor()&&!guide(),"Relinked source did not open Component Properties");
    component_editor()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();await_guide();
    check(guide()&&guide()->findChild<QListWidget*>("referenceRepairItems")->count()==0,"Relinking did not clear the source repair issue");
    guide()->buttons()->button(QDialogButtonBox::Ok)->click();flush();run("save");
    const auto relinked=assembly::AssemblyDocument::load(missing_file);
    check(!relinked.components.front().source_missing&&relinked.components.front().source_document_id==source.document_id&&
        relinked.components.front().placement==occurrence.placement&&
        relinked.components.front().placement_references==occurrence.placement_references,
        "Relinking changed the occurrence frame or lost its native source");
    run("undo");run("save");
    const auto undone_source=assembly::AssemblyDocument::load(missing_file);
    check(undone_source.components.front().source_missing&&
        undone_source.components.front().source_path.filename()=="absent-repair-source.prtz"&&
        undone_source.components.front().placement==occurrence.placement,
        "Source repair Undo did not restore the original native source path and frame");
    // The source is now open and authoritative in this workspace. Undo restores
    // its stored path, but must not claim that available geometry is missing.
    action->trigger();flush();check(!guide(),"Open authoritative source was reported unavailable after Undo");
    run("redo");run("save");
    const auto redone_source=assembly::AssemblyDocument::load(missing_file);
    check(!redone_source.components.front().source_missing&&
        redone_source.components.front().source_path.filename()==relocated.filename()&&
        redone_source.components.front().placement==occurrence.placement,
        "Source repair Redo did not restore the repaired native source path and frame");
    action->trigger();flush();
    check(!guide(),"Source repair Redo retained a stale missing-file issue");
    auto outer=assembly::AssemblyDocument::create_default();outer.name="Nested repair scope";
    const auto nested_file=directory/"assembly-repair-guide.asmz";
    auto left=assembly::AssemblyDocument::create_assembly_occurrence("Left",restored.document_id,nested_file,restored);
    auto right=assembly::AssemblyDocument::create_assembly_occurrence("Right",restored.document_id,nested_file,restored);
    right.placement.x=100;outer.components={left,right};
    auto root_issue=assembly::AssemblyDocument::create_construction(document::ConstructionKind::Point);
    root_issue.name="Outer missing support";root_issue.reference_valid=false;
    root_issue.definition=document::ConstructionDefinition::PointReference;
    root_issue.references.push_back({{},"missing-outer-support","point"});outer.constructions={root_issue};
    const auto outer_file=directory/"nested-repair-guide.asmz";outer.save(outer_file);
    check(window.open_document_path(QString::fromStdString(outer_file.string())),"Nested repair fixture did not open");flush();
    action->trigger();flush();
    check(guide()&&guide()->findChild<QListWidget*>("referenceRepairItems")->count()==1&&
        guide()->findChild<QListWidget*>("referenceRepairItems")->item(0)->data(Qt::UserRole).toString().toStdString()==root_issue.id,
        "Root guide included failures owned by a passive subassembly");
    guide()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    const auto left_path=assembly::InstancePath{{left.occurrence_id}}.encoded();
    const auto right_path=assembly::InstancePath{{right.occurrence_id}}.encoded();
    run("component.activate",{{"instance_path",left_path}});
    const auto nested_docs=run("documents"),nested_packet=packet();
    const auto nested_calls=kernel::body_calculation_count.load();
    action->trigger();flush();
    check(guide()&&guide()->findChild<QListWidget*>("referenceRepairItems")->count()==2&&
        tree->currentItem()->data(0,Qt::UserRole+1).toString().toStdString()==left_path,
        "Nested guide did not isolate the exact active occurrence");
    guide()->findChild<QPushButton*>("referenceRepairEdit")->click();flush();
    construction=nullptr;
    for(auto* candidate:window.findChildren<QDialog*>())
        if(auto* value=dynamic_cast<app::ConstructionPropertiesDialog*>(candidate);value&&value->isVisible())construction=value;
    check(construction&&!guide(),"Nested guide did not open the active source's editor");
    construction->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();await_guide();
    if(packet()!=nested_packet||run("documents")!=nested_docs)
        std::cerr<<"Nested repair document diff="<<commands::Json::diff(nested_docs,run("documents")).dump()<<'\n'
            <<"Nested repair packet diff="<<commands::Json::diff(nested_packet,packet()).dump()<<'\n';
    check(guide()&&run("documents")==nested_docs&&packet()==nested_packet&&
        kernel::body_calculation_count.load()==nested_calls,"Nested repair Cancel changed source or passive context");
    const QPointer<app::ReferenceRepairDialog> left_guide=guide();
    const auto blocked_activation=window.execute_console_command(QString::fromStdString(commands::Json{
        {"command","component.activate"},{"arguments",{{"instance_path",right_path}}}}.dump()));
    check(!blocked_activation.ok&&left_guide&&left_guide->isVisible(),
        "Component activation bypassed the ordinary open-editor guard");
    guide()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    run("component.activate",{{"instance_path",right_path}});
    check(!left_guide||!left_guide->isVisible(),"Repair guide survived switching to another occurrence of the same source");
    action->trigger();flush();
    check(guide()&&guide()->findChild<QListWidget*>("referenceRepairItems")->count()==2&&
        tree->currentItem()->data(0,Qt::UserRole+1).toString().toStdString()==right_path,
        "Reopened repair guide selected the previous occurrence");
    guide()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    std::cout<<"Reference repair guide: Part/Assembly history, deduplication, Skip, MMB, Cancel, exact navigation, ordinary repair, native reopen, Undo/Redo, context change and explicit regeneration passed\n";
    return 0;
}
