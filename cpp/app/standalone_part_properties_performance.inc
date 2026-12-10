// Included in the navigation verification's anonymous namespace.
template<class RenderFrame> void verify_standalone_part_properties(QApplication& application,
        AssemblyWorkspaceWindow& window,viewer::MeshView& view,const RenderFrame& render_frame) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    check(QDir::fromNativeSeparators(QFileInfo(qEnvironmentVariable(
        "ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE")).canonicalFilePath()).contains(
            "/build/verification/",Qt::CaseInsensitive),"Part timing requires a private fixture");
    auto* progress=window.findChild<QProgressBar*>("fileOperationProgress");
    check(progress&&QRegularExpression(QString::fromUtf8(" — [0-9]+ [sс]$")).match(progress->format()).hasMatch(),
        "Completed loading did not show elapsed seconds in the status progress bar");
    std::cout<<"Operation progress completed format="<<progress->format().toStdString()<<std::endl;
    const auto flush=[&] {
        application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        application.processEvents();static_cast<void>(render_frame());
    };
    const auto run=[&](const char* command,commands::Json arguments=commands::Json::object()) {
        const auto result=window.execute_console_command(QString::fromStdString(
            commands::Json{{"command",command},{"arguments",std::move(arguments)}}.dump()));
        if(!result.ok)throw std::runtime_error(std::string("Part timing command failed: ")+command+": "+result.message);
        return result.data;
    };
    std::map<std::string,std::size_t> faces;
    for(const auto& face:view.mesh().triangle_references)
        if(!face.instance_path.empty())++faces[face.instance_path];
    check(!faces.empty(),"Part timing has no material occurrence");
    const auto requested=qEnvironmentVariable("ZIMA_VERIFY_STANDALONE_PART_PATH").toStdString();
    const auto path=requested.empty()?std::ranges::min_element(faces,{},
        [](const auto& item){return item.second;})->first:requested;
    check(window.open_component_source(path),"Cannot open standalone source for timing");flush();
    auto* tree=window.findChild<QTreeWidget*>("documentTree");check(tree,"Part timing Tree missing");
    std::string body;
    for(QTreeWidgetItemIterator it(tree);*it;++it)
        if((*it)->data(0,Qt::UserRole+3)=="part-body") {body=(*it)->data(0,Qt::UserRole).toString().toStdString();break;}
    check(!body.empty(),"Part timing Body missing");
    run("body.activate",{{"body",body}});flush();
    const auto sketch_id=run("sketch.create",{{"name","Standalone properties timing"},{"plane","XY"}})
        .at("sketch").template get<std::string>();flush();
    const auto before=run("documents");
    const auto camera=view.camera_state();
    const auto packet=[&] {kernel::BodyResult value;value.mesh=view.mesh();return document::serialize_body_result(value,false);};
    const auto baseline_mesh=packet();
    const auto measure=[&](const char* label,auto operation) {
        QThreadPool::globalInstance()->waitForDone();
        const auto calculations=kernel::body_calculation_count.load();
        const auto refreshes=view.property("sourceRefreshCount").toULongLong();
        const auto publications=view.base_mesh_revision();
        QElapsedTimer timer;timer.start();operation();flush();
        std::cout<<"Standalone Part Properties "<<label<<" ms="<<timer.nsecsElapsed()/1e6
            <<" source_refreshes="<<view.property("sourceRefreshCount").toULongLong()-refreshes
            <<" publications="<<view.base_mesh_revision()-publications<<std::endl;
        check(kernel::body_calculation_count.load()==calculations,"Part Properties calculated material");
    };
    const auto editor=[&] {
        SketchPropertiesDialog* result=nullptr;
        for(auto* candidate:window.findChildren<QDialog*>())if(candidate->isVisible())
            if(auto* sketch=dynamic_cast<SketchPropertiesDialog*>(candidate)) {
                check(!result,"Multiple Sketch Properties windows");result=sketch;
            }
        return result;
    };
    for(int repeat=0;repeat<2;++repeat)for(const auto finish:{QDialogButtonBox::Cancel,QDialogButtonBox::Ok}) {
        QTreeWidgetItem* row=nullptr;
        for(QTreeWidgetItemIterator it(tree);*it;++it)
            if((*it)->data(0,Qt::UserRole).toString().toStdString()==sketch_id&&
                    (*it)->data(0,Qt::UserRole+3)=="part-sketch") {row=*it;break;}
        check(row,"Standalone Sketch row missing");
        measure("open",[&]{window.show_tree_item_properties(row);});
        auto* dialog=editor();check(dialog,"Standalone Sketch Properties missing");
        if(repeat==1) {
            auto* open=dialog->template findChild<QPushButton*>("sketchOpenButton");check(open,"Sketch entry missing");
            measure("enter-sketch",[&]{open->click();});
            check(window.active_sketch_for_test()&&window.active_sketch_for_test()->id==sketch_id,
                "Sketcher entered a different document/Sketch");
            auto* leave=window.findChild<QAction*>("finishSketchAction");
            check(leave&&leave->isEnabled(),"Cannot leave standalone Sketcher");
            measure("leave-sketch",[&]{leave->trigger();});
            check(editor()==dialog,"Sketcher did not return to the same draft");
        }
        measure(finish==QDialogButtonBox::Cancel?"cancel":"unchanged-ok",[&] {
            dialog->template findChild<QDialogButtonBox*>()->button(finish)->click();
        });
        check(!editor()&&run("documents")==before,"Sketch Properties changed definitions or revision");
        check(packet()==baseline_mesh,"Sketch Properties changed restored geometry/references");
        // Entering Sketcher intentionally aligns the camera; Properties alone must preserve it.
        if(repeat==0)check(view.camera_state()==camera,"Sketch Properties changed the camera");
    }
    std::cout<<"Standalone Part Properties: four unchanged cycles and two Sketcher returns passed; fixture was not saved\n";
}
