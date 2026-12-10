// Real Tree removal, including confirmation, activity and the completed View.
int verify_component_removal_ui(QApplication& application,AssemblyWorkspaceWindow& window,viewer::MeshView& view,const workspace::Workspace& live) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto file=QFileInfo(qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE"));
    check(QDir::fromNativeSeparators(file.canonicalFilePath()).contains("/build/verification/",Qt::CaseInsensitive),
        "Removal verification requires a private native fixture");
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        application.processEvents();view.repaint();view.makeCurrent();view.context()->functions()->glFinish();view.doneCurrent();};
    const auto command=[&](const char* name){const auto result=window.execute_console_command(name);
        if(!result.ok)throw std::runtime_error(result.message);return result.data;};
    auto* tree=window.findChild<QTreeWidget*>("documentTree");
    auto* activity=ui::OperationActivity::find(&window);
    check(tree&&activity,"Removal Tree or activity missing");
    const auto original=command("component.list").at("items");
    check(original.size()>1,"Removal fixture needs at least two components");
    const auto* owner=live.open_assembly(live.active_document_id());check(owner,"Removal fixture owner missing");
    QTreeWidgetItem* row{};QString path;
    for(QTreeWidgetItemIterator it(tree);*it&&!row;++it) {
        const auto candidate=(*it)->data(0,Qt::UserRole+1).toString();
        if((*it)->data(0,Qt::UserRole+3)!="part-occurrence"||candidate.isEmpty())continue;
        const auto ids=assembly::InstancePath::decode(candidate.toStdString()).occurrence_ids;
        if(ids.size()==1&&!workspace::component_removal_dependencies(owner->session.document(),ids.front()).blocked()){row=*it;path=candidate;}
    }
    check(row,"Removal fixture has no removable immediate Part");
    const auto find_row=[&]()->QTreeWidgetItem* {
        for(QTreeWidgetItemIterator it(tree);*it;++it)
            if((*it)->data(0,Qt::UserRole+3)=="part-occurrence"&&(*it)->data(0,Qt::UserRole+1)==path)return *it;
        return nullptr;
    };
    const auto original_triangles=view.mesh().triangles.size();
    const auto start_callback=activity->started,finish_callback=activity->finished;
    bool observing=false,finished_after_view=false;int starts{},finishes{},visible_ticks{};qint64 seconds_seen{};
    activity->started=[&]{if(start_callback)start_callback();if(observing)++starts;};
    activity->finished=[&]{if(finish_callback)finish_callback();if(observing){++finishes;
        finished_after_view=!find_row()&&view.mesh().triangles.size()<original_triangles;}};
    const auto restore=qScopeGuard([&]{activity->started=start_callback;activity->finished=finish_callback;});
    const auto invoke=[&](QMessageBox::StandardButton answer) {
        row=find_row();check(row,"Removal row disappeared before confirmation");
        for(auto* parent=row->parent();parent;parent=parent->parent())parent->setExpanded(true);
        tree->scrollToItem(row);tree->setCurrentItem(row);flush();
        bool menu_seen=false,prompt_seen=false;QString failure;QElapsedTimer elapsed;
        QTimer driver;driver.setInterval(10);
        QObject::connect(&driver,&QTimer::timeout,&window,[&] {
            if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                if(box->standardButtons().testFlag(QMessageBox::Yes)) {
                    prompt_seen=true;elapsed.start();box->button(answer)->click();
                } else {failure=box->text();box->accept();}
            } else if(auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());menu&&!menu_seen) {
                for(auto* action:menu->actions())if(action->objectName()=="removeComponentAction") {
                    menu_seen=true;menu->setActiveAction(action);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                    QApplication::sendEvent(menu,&enter);return;
                }
                menu->close();
            }
            if(activity->active()&&activity->overlay()->isVisible()) {
                ++visible_ticks;seconds_seen=std::max(seconds_seen,activity->overlay()->property("elapsedSeconds").toLongLong());
            }
        });
        const auto calculations=kernel::body_calculation_count.load();
        observing=true;driver.start();tree->customContextMenuRequested(tree->visualItemRect(row).center());
        flush();driver.stop();observing=false;
        check(menu_seen&&prompt_seen,"Removal did not use the real menu and confirmation");
        if(!failure.isEmpty())throw std::runtime_error(failure.toStdString());
        std::cout<<"Component removal GUI answer="<<(answer==QMessageBox::Yes?"yes":"no")
            <<" complete_ms="<<elapsed.nsecsElapsed()/1e6<<" activity_starts="<<starts<<" activity_finishes="<<finishes
            <<" visible_ticks="<<visible_ticks<<" elapsed_seconds_seen="<<seconds_seen
            <<" body_calculations="<<kernel::body_calculation_count.load()-calculations<<std::endl;
    };
    const auto original_documents=command("documents");
    invoke(QMessageBox::No);
    check(starts==0&&finishes==0&&command("component.list").at("items")==original&&command("documents")==original_documents,
        "Declining removal started work or changed the document");
    invoke(QMessageBox::Yes);
    const auto removed=command("component.list").at("items");
    check(removed.size()+1==original.size()&&!find_row()&&view.mesh().triangles.size()<original_triangles,
        "Removal did not update the component list, Tree and View");
    if(!qEnvironmentVariableIsSet("ZIMA_VERIFY_COMPONENT_REMOVAL_BASELINE"))
        check(starts==1&&finishes==1&&finished_after_view&&!activity->active()&&!activity->overlay()->isVisible(),
            "Removal activity did not cover the complete operation and retire");
    command("undo");flush();check(command("component.list").at("items")==original&&find_row()&&view.mesh().triangles.size()==original_triangles,
        "Removal did not Undo in one step");
    command("redo");flush();check(command("component.list").at("items")==removed&&!find_row(),"Removal Redo changed identity");
    command("save");command("close");flush();
    check(window.open_document_path(file.absoluteFilePath()),"Removed Assembly did not reopen");flush();
    check(command("component.list").at("items")==removed,"Reopen lost the removal");
    command("close");flush();
    std::cout<<"Component removal: real Tree, No/Yes, full-operation activity, Undo/Redo and native reopen passed\n";
    return 0;
}
