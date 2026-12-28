void verify_component_browser_workspace(QApplication& application) {
    using namespace zima;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    QTemporaryDir directory;check(directory.isValid(),"Cannot isolate component browser workspace");
    auto part=document::PartDocument::create_default();
    auto sketch=sketcher::Sketch::create_default();static_cast<void>(sketch.add_rectangle(0,0,10,20));
    auto feature=document::PartDocument::create_extrusion_container(sketch.id);
    sketch.owner_container_id=feature.id;feature.extrusion.height=30;
    part.sketches.push_back(sketch);part.history.push_back(feature);
    auto source=directory.filePath("source.prtz");
    kernel::OcctKernel kernel;part.save(std::filesystem::u8path(source.toStdString()),kernel.evaluate_history(part.kernel_operations()));
    const auto bytes=[&]{QFile file(source);check(file.open(QIODevice::ReadOnly),"Cannot inspect browser source");return file.readAll();};
    const auto original=bytes();
    const auto storage=directory.filePath("library");
    check(QDir().mkpath(storage),"Cannot create library folder");
    auto external=part;external.document_id=document::PartDocument::create_default().document_id;
    const auto input=storage+"/bar.prtz";
    document::FamilyTable family;
    family.columns={"Length"};
    family.bindings["Length"]={"dimension",feature.id,"parameter:length_forward"};
    family.instances={{"Short",{{"Length","15"}},document::PartDocument::create_default().document_id},
                      {"Long",{{"Length","40.5"}},document::PartDocument::create_default().document_id}};
    external.family_table=document::serialize_family_table(family);
    external.save(std::filesystem::u8path(input.toStdString()),kernel.evaluate_history(external.kernel_operations()));
    QSettings cfg(directory.filePath("config.ini"),QSettings::IniFormat);
    cfg.setValue("FileManager/Sources",QStringLiteral(R"([{"id":"customer","name":"Customer","path":"%1","enabled":true,"readOnly":false,"partLibrary":true}])").arg(storage));cfg.sync();
    app::AssemblyWorkspaceWindow window(directory.path(),directory.path());window.resize(1500,1000);window.show();flush();
    const auto command=[&](const QString& text){const auto result=window.execute_console_command(text);if(!result.ok)throw std::runtime_error(text.toStdString()+": "+result.message);flush();};
    command("new assembly picker-first");command("save");
    auto* tabs=window.findChild<QTabBar*>("documentTabs");check(tabs,"Browser target tabs missing");
    const auto first=tabs->tabData(tabs->currentIndex()).toString();
    command("new assembly picker-second");command("save");
    const auto second=tabs->tabData(tabs->currentIndex()).toString();
    const auto count=[&](const char* name){
        const auto path=std::filesystem::u8path(directory.filePath(QString::fromLatin1(name)+".asmz").toStdString());
        return assembly::AssemblyDocument::load(path,{},false).components.size();
    };
    const auto click_file=[&](QTreeWidget* table){
        QTreeWidgetItem* item{};for(int i=0;i<table->topLevelItemCount();++i)
            if(table->topLevelItem(i)->data(0,Qt::UserRole).toString()==source)item=table->topLevelItem(i);
        check(item&&!item->isHidden(),"Picker source file not visible");table->scrollToItem(item);flush();
        const auto point=table->visualItemRect(item).center();
        QMouseEvent press(QEvent::MouseButtonPress,point,table->viewport()->mapToGlobal(point),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease,point,table->viewport()->mapToGlobal(point),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(table->viewport(),&press);QApplication::sendEvent(table->viewport(),&release);flush();return point;
    };
    const auto placement=[&]{
        app::ComponentPropertiesDialog* found{};
        for(auto* candidate:window.findChildren<QWidget*>())if(auto* dialog=dynamic_cast<app::ComponentPropertiesDialog*>(candidate);dialog&&dialog->isVisible())found=dialog;
        check(found,"Chosen file did not enter ordinary component placement");return found;
    };
    const auto open_picker=[&]{
        const auto tab_count=tabs->count();
        auto* action=window.findChild<QAction*>("insertComponentFromFileAction");check(action&&action->isEnabled(),"Component file action unavailable");
        action->trigger();flush();
        auto* picker=dynamic_cast<app::ComponentFileDialog*>(window.findChild<QDialog*>("componentFileDialog"));
        check(picker&&picker->isVisible()&&tabs->count()==tab_count,"Component chooser opened a tab or no internal window");
        picker->browser()->navigate(QFileInfo(source).absolutePath());
        picker->browser()->findChild<QTabWidget*>("fileManagerViews")->setCurrentIndex(1);flush();
        click_file(picker->findChild<QTreeWidget*>("fileManagerFiles"));return picker;
    };
    auto* picker=open_picker();
    check(window.grab().save(QDir::current().filePath("Projects/test/component-browser.png")),"Component browser capture failed");
    picker->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    command("save");check(count("picker-second")==0,"Browser Cancel inserted a component");
    picker=open_picker();picker->buttons()->button(QDialogButtonBox::Ok)->click();flush();placement()->reject();flush();
    command("save");check(count("picker-second")==0,"Placement Cancel retained browser insertion");
    picker=open_picker();picker->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    placement()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
    command("save");check(count("picker-second")==1&&count("picker-first")==0,"Picker inserted into the wrong Assembly");
    command("undo");command("save");check(count("picker-second")==0,"Component browser insertion was not one Undo step");
    command("redo");command("save");check(count("picker-second")==1,"Component browser insertion Redo failed");
    window.findChild<QAction*>("newFileManagerTabAction")->trigger();flush();
    auto* stack=window.findChild<QStackedWidget*>("fileManagerStack");
    auto* manager=dynamic_cast<app::FileManagerTab*>(stack->currentWidget());check(manager,"Context insertion File Manager missing");
    manager->navigate(directory.path());manager->findChild<QTabWidget*>("fileManagerViews")->setCurrentIndex(1);flush();
    auto* table=manager->findChild<QTreeWidget*>("fileManagerFiles");const auto point=click_file(table);
    bool menu_seen=false,target_order=false;
    QTimer::singleShot(0,&window,[&]{
        auto* menu=window.findChild<QMenu*>("fileManagerComponentMenu");if(!menu)return;
        auto* targets=menu->findChild<QMenu*>("fileManagerInsertAssemblyMenu");if(!targets){menu->close();return;}
        menu_seen=true;target_order=targets->actions().size()==2&&targets->actions().front()->data().toString()==second;
        QAction* chosen{};for(auto* action:targets->actions())if(action->data().toString()==first)chosen=action;
        menu->close();if(chosen)chosen->trigger();
    });
    QContextMenuEvent context(QContextMenuEvent::Mouse,point,table->viewport()->mapToGlobal(point));
    QApplication::sendEvent(table->viewport(),&context);flush();
    check(menu_seen&&target_order&&tabs->tabData(tabs->currentIndex()).toString()==first,
        "File Manager context insertion lost explicit target choice or last-active ordering");
    placement()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
    command("save");check(count("picker-first")==1&&count("picker-second")==1,"Context insertion changed the wrong Assembly");
    // Both entry points must retain the immediate owner when a subassembly is
    // active, while the top-level Assembly stays displayed.
    auto nested=assembly::AssemblyDocument::create_default();nested.name="Nested target";
    const auto nested_file=std::filesystem::u8path(directory.filePath("picker-nested.asmz").toStdString());
    nested.save(nested_file);
    auto root=assembly::AssemblyDocument::create_default();root.name="Nested browser root";
    const auto root_file=std::filesystem::u8path(directory.filePath("picker-root.asmz").toStdString());
    auto occurrence=assembly::AssemblyDocument::create_assembly_occurrence("Active group",nested.document_id,nested_file,nested);
    occurrence.placement={100,20,30,0,0,90};root.components.push_back(occurrence);root.save(root_file);
    check(window.open_document_path(QString::fromStdString(root_file.string())),"Cannot open nested browser target");flush();
    const auto root_tab=tabs->tabData(tabs->currentIndex()).toString();
    check(window.activate_occurrence_for_test(assembly::InstancePath{}.child(occurrence.occurrence_id).encoded()),
        "Cannot activate nested browser target");flush();
    picker=open_picker();picker->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    placement()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();command("save");
    check(count("picker-nested")==1&&count("picker-root")==1&&tabs->tabData(tabs->currentIndex()).toString()==root_tab,
        "Nested picker insertion changed the root owner or display");
    command("undo");command("save");check(count("picker-nested")==0,"Nested insertion Undo targeted the wrong document");
    command("redo");command("save");check(count("picker-nested")==1,"Nested insertion Redo failed");
    for(bool choose_nested:{true,false}) {
        window.findChild<QAction*>("newFileManagerTabAction")->trigger();flush();
        manager=dynamic_cast<app::FileManagerTab*>(stack->currentWidget());check(manager,"Nested context File Manager missing");
        manager->navigate(directory.path());manager->findChild<QTabWidget*>("fileManagerViews")->setCurrentIndex(1);flush();
        table=manager->findChild<QTreeWidget*>("fileManagerFiles");const auto nested_point=click_file(table);
        bool target_found=false;
        QTimer::singleShot(0,&window,[&]{
            auto* menu=window.findChild<QMenu*>("fileManagerComponentMenu");if(!menu)return;
            auto* targets=menu->findChild<QMenu*>("fileManagerInsertAssemblyMenu");if(!targets){menu->close();return;}
            auto* active=targets->actions().front();
            if(active->data().toString()!=root_tab||!active->text().contains("Active group")){menu->close();return;}
            QAction* chosen=choose_nested?active:nullptr;
            if(!choose_nested)for(auto* action:targets->actions())
                if(action!=active&&action->data().toString()==root_tab){chosen=action;break;}
            target_found=chosen;menu->close();if(chosen)chosen->trigger();
        });
        QContextMenuEvent nested_context(QContextMenuEvent::Mouse,nested_point,table->viewport()->mapToGlobal(nested_point));
        QApplication::sendEvent(table->viewport(),&nested_context);flush();
        check(target_found&&tabs->tabData(tabs->currentIndex()).toString()==root_tab,"Nested context target or breadcrumb missing");
        placement()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();command("save");
        check(count("picker-nested")==2&&count("picker-root")==std::size_t(choose_nested?1:2),
            "Explicit nested/root target did not determine insertion ownership");
    }
    check(bytes()==original,"Component browser changed its read-only source Part");
    source=input;const auto protected_data=bytes();
    command("new assembly picker-library");command("save");
    const auto insert=[&](const char* choice,bool cancel_variant=false){
        open_picker()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        auto* options=window.findChild<QDialog*>("componentOriginDialog");
        check(options&&options->isVisible(),"Missing origin options");
        if(!choice){options->reject();flush();return;}
        auto* button=options->findChild<QRadioButton*>(choice);
        check(button&&button->isEnabled(),"Missing origin option");
        button->click();
        bool picked=false;
        QTimer pick_timer;
        QObject::connect(&pick_timer,&QTimer::timeout,&window,[&]{
            auto* dialog=window.findChild<QDialog*>("componentFamilyDialog");
            if(!dialog||!dialog->isVisible())return;
            pick_timer.stop();
            auto* filter=dialog->findChild<QLineEdit*>("familyColumnFilter_2");
            auto* grid=dialog->findChild<QTableWidget*>("componentFamilyTable");
            if(filter)filter->setText("40,5");
            picked=filter&&grid&&grid->currentRow()==2&&grid->isRowHidden(1);
            if(!picked||cancel_variant)dialog->reject();
            else dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        pick_timer.start(20);
        options->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        pick_timer.stop();flush();
        check(picked,"Missing filtered Family choice for library insertion");
        if(cancel_variant)return;
        auto* variants=placement()->findChild<QComboBox*>("componentVariant");
        check(variants&&variants->currentIndex()==2,"Placement lost the library variant");
        placement()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        command("save");
    };
    insert(nullptr);
    insert("componentOriginCopy",true);
    insert("componentOriginLink",true);
    check(count("picker-library")==0&&!QFileInfo::exists(directory.filePath("bar.prtz")),"Cancel copied a Part");
    insert("componentOriginLink");insert("componentOriginLink");
    insert("componentOriginCopy");insert("componentOriginReuse");insert("componentOriginCopy");
    const auto loaded=assembly::AssemblyDocument::load(std::filesystem::u8path(directory.filePath("picker-library.asmz").toStdString()),{},false);
    const auto& parts=loaded.components;
    const auto member=external.document_id+":family:"+family.instances.back().id;
    check(parts.size()==5&&parts[0].source_document_id==member&&parts[1].source_document_id==member&&
          parts[2].source_document_id!=member&&parts[2].source_document_id==parts[3].source_document_id&&
          parts[4].source_document_id!=member&&parts[4].source_document_id!=parts[2].source_document_id&&
          QFileInfo::exists(directory.filePath("bar-2.prtz"))&&bytes()==protected_data,"Part links/copies lost identity");
    // A real Part from a protected source must be navigable without committing
    // metadata. Exercise the menu action, the double click and a rejected write.
    command("new part navcheck");command("save");
    tabs->tabCloseRequested(tabs->currentIndex());flush();
    source=storage+"/navcheck.prtz";
    check(QFile::copy(directory.filePath("navcheck.prtz"),source),"Cannot isolate protected navigation fixture");
    const auto protected_bytes=bytes();
    check(window.open_document_path(source),"Cannot open protected Part");flush();
    const auto bodies=[&]{
        const auto result=window.execute_console_command("body.list");
        check(result.ok,"Cannot inspect protected Part");return result.data;
    };
    const auto initial=bodies();
    const auto body_id=initial.at("active_body").get<std::string>();
    check(!body_id.empty()&&!window.execute_console_command("save").ok,"Expected protected Part with active Body");
    const auto verify_scope=[&](const std::string& id){
        const auto current=bodies();
        check(current.at("active_body")==id&&current.at("revision")==initial.at("revision")&&
            !tabs->tabText(tabs->currentIndex()).contains('*')&&bytes()==protected_bytes,
            "Protected navigation changed revision, file or active scope");
    };
    check(app::activate_test_body(application,window,{}),"Protected Part activation unavailable");verify_scope({});
    check(app::activate_test_body(application,window,body_id),"Protected Body activation unavailable");verify_scope(body_id);
    auto* tree=window.findChild<QTreeWidget*>("documentTree");
    tree->itemDoubleClicked(app::model_tree_root(tree),0);flush();verify_scope({});
    check(app::activate_test_body(application,window,body_id),"Protected Body reactivation unavailable");verify_scope(body_id);
    check(!window.execute_console_command("save").ok&&bytes()==protected_bytes,"Navigation unlocked protected Part");
    tabs->tabCloseRequested(tabs->currentIndex());flush();
    command("new part writablecheck");command("save");
    const auto writable=bodies();
    check(app::activate_test_body(application,window,{})&&bodies().at("revision")!=writable.at("revision"),
        "Writable Body activation lost its Undo transaction");
    command("undo");check(bodies().at("active_body")==writable.at("active_body"),"Writable activation Undo failed");
    std::cout<<"Component browser workspace: internal chooser, Cancel, root/nested target tabs, insertion, Undo/Redo and native Save passed\n";
}
