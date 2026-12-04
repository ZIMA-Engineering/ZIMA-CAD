void verify_assembly_drag_history(QApplication& application,AssemblyWorkspaceWindow& window,
        viewer::MeshView& view,const std::function<std::size_t()>& render_frame) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto run=[&](const char* command,commands::Json arguments=commands::Json::object()) {
        const auto result=window.execute_console_command(QString::fromStdString(
            commands::Json{{"command",command},{"arguments",std::move(arguments)}}.dump()));
        if(!result.ok)throw std::runtime_error(std::string(command)+": "+result.message);
        return result.data;
    };
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);};
    const auto items=run("component.list").at("items");check(!items.empty(),"Assembly drag fixture is empty");
    const auto path=items.front().at("instance_path").get<std::string>();
    run("component.set",{{"instance_path",path},{"grounded",false}});flush();
    auto* tree=window.findChild<QTreeWidget*>("documentTree");check(tree,"Assembly drag Tree missing");
    const auto select_origin=[&] {
    QTreeWidgetItem* row{};
    for(QTreeWidgetItemIterator it(tree);*it;++it)
        if((*it)->data(0,Qt::UserRole+1).toString().toStdString()==path&&
           (*it)->data(0,Qt::UserRole+3).toString().endsWith("-occurrence")){row=*it;break;}
    check(row,"Assembly drag occurrence row missing");tree->setCurrentItem(row);flush();render_frame();
    const auto image=view.grabFramebuffer();std::optional<QPointF> hit;
    for(int y=0;y<image.height()&&!hit;++y)for(int x=0;x<image.width()&&!hit;++x) {
        const auto color=image.pixelColor(x,y);
        if(std::abs(color.red()-208)>=6||std::abs(color.green()-92)>=6||std::abs(color.blue()-255)>=6)continue;
        const QPointF point(x/view.devicePixelRatioF(),y/view.devicePixelRatioF());
        const auto candidates=view.selection_candidates_at(point);
        if(!candidates.empty()&&candidates.front().kind==viewer::CandidateKind::Vertex&&
            candidates.front().semantic_key=="origin:point"&&candidates.front().instance_path==path)hit=point;
    }
    check(hit.has_value(),"Purple component origin is not available in the View");
    return *hit;
    };
    const auto mouse=[&](QEvent::Type type,const QPointF& point) {
        QMouseEvent event(type,point,QPointF(view.mapToGlobal(point.toPoint())),
            type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
            type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(&view,&event);flush();
    };
    const auto hit=select_origin();
    const auto before=run("component.get",{{"instance_path",path}});
    const auto vertices=view.mesh().vertices;const auto triangles=view.mesh().triangles;
    const auto calculations=kernel::body_calculation_count.load();
    QElapsedTimer timer;timer.start();
    for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseMove,QEvent::MouseButtonRelease}) {
        mouse(type,type==QEvent::MouseButtonPress?hit:hit+QPointF(31,23));
    }
    render_frame();std::cout<<"Assembly purple-handle drag ms="<<timer.nsecsElapsed()/1e6<<std::endl;
    const auto moved=run("component.get",{{"instance_path",path}});
    check(moved.at("placement")!=before.at("placement"),"Purple handle drag did not move the component");
    const auto moved_vertices=view.mesh().vertices;
    const auto occurrence_max_z=[](const auto& mesh) {
        std::map<std::string,double> result;
        for(std::size_t face=0;face<mesh.triangle_references.size();++face) {
            const auto& path=mesh.triangle_references[face].instance_path;
            if(path.empty())continue;
            for(int corner=0;corner<3;++corner) {
                const double z=mesh.vertices.at(mesh.triangles.at(face*3+corner)).z;
                auto [it,inserted]=result.try_emplace(path.get(),z);
                if(!inserted)it->second=std::max(it->second,z);
            }
        }
        return result;
    };
    const auto changed_source=qEnvironmentVariable("ZIMA_VERIFY_HISTORY_SOURCE_CHANGE_FILE");
    const auto moved_depths=changed_source.isEmpty()?std::map<std::string,double>{}:occurrence_max_z(view.mesh());
    for(const bool redo:{false,true,false}) {
        auto* action=window.findChild<QAction*>(redo?"redoAction":"undoAction");
        check(action&&action->isEnabled(),"Assembly drag history action unavailable");
        const auto restores=view.property("preparedSceneRestoreCount").toULongLong();
        const auto reference_builds=view.reference_mesh_build_count();
        std::cout<<"Assembly drag beginning "<<(redo?"Redo":"Undo")<<std::endl;
        timer.restart();action->trigger();flush();render_frame();
        std::cout<<"Assembly drag "<<(redo?"Redo":"Undo")<<" ready ms="<<timer.nsecsElapsed()/1e6<<std::endl;
        check(run("component.get",{{"instance_path",path}})==(redo?moved:before),"Assembly drag history changed placement or references");
        check(view.mesh().vertices==(redo?moved_vertices:vertices)&&view.mesh().triangles==triangles,
            "Assembly drag history did not restore exact visible geometry");
        check(kernel::body_calculation_count.load()==calculations,"Assembly drag history recalculated material");
        check(view.property("preparedSceneRestoreCount").toULongLong()==restores+1&&
            view.reference_mesh_build_count()==reference_builds,"Unchanged drag history rebuilt its prepared scene");
    }
    std::cout<<"Assembly purple-handle drag and Undo/Redo: exact placement, references and geometry, zero Body calculations passed\n";
    const auto guard_case=qEnvironmentVariable("ZIMA_VERIFY_HISTORY_GUARD_CASE");
    if(!guard_case.isEmpty()) {
        const auto revisions=run("documents");
        const auto restores=view.property("preparedSceneRestoreCount").toULongLong();
        bool redo=true,retained=false;
        if(guard_case=="cancel"||guard_case=="no-motion") {
            const auto origin=select_origin();mouse(QEvent::MouseButtonPress,origin);
            if(guard_case=="cancel") {
                mouse(QEvent::MouseMove,origin+QPointF(-19,27));render_frame();
                check(view.mesh().vertices!=vertices,"Cancelled drag never displayed its pending movement");
                QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
                QApplication::sendEvent(&window,&escape);flush();
            }
            mouse(QEvent::MouseButtonRelease,origin);render_frame();
            check(run("documents")==revisions&&run("component.get",{{"instance_path",path}})==before&&
                view.mesh().vertices==vertices&&view.mesh().triangles==triangles,
                "Cancelled or motionless drag changed document history or geometry");
        } else if(guard_case=="metadata"||guard_case=="visibility") {
            commands::Json change={{"instance_path",path}};
            if(guard_case=="metadata")change["name"]="Private history guard fixture";
            else change["visible"]=false;
            run("component.set",change);flush();render_frame();redo=false;
            check(run("documents")!=revisions,"Intervening edit did not create its own transaction");
        } else if(guard_case=="camera") {
            auto camera=view.camera_state();camera[4]*=1.17f;camera[7]*=1.17f;
            view.set_camera_state(camera);render_frame();retained=true;
        } else throw std::runtime_error("Unknown history scene guard fixture");
        const auto camera=view.camera_state();
        window.findChild<QAction*>(redo?"redoAction":"undoAction")->trigger();flush();render_frame();
        check(view.property("preparedSceneRestoreCount").toULongLong()==restores+(retained?1:0),
            "History scene reuse violated an intervening interaction guard");
        check(view.camera_state()==camera,"History scene restore changed the current camera");
        check(run("component.get",{{"instance_path",path}})==(redo?moved:before)&&
            view.mesh().vertices==(redo?moved_vertices:vertices)&&view.mesh().triangles==triangles,
            "Guarded history transition changed exact geometry or reference definition");
        check(kernel::body_calculation_count.load()==calculations,"Guarded history transition calculated material");
        std::cout<<"History scene interaction guard passed: "<<guard_case.toStdString()<<std::endl;
    }
    if(!changed_source.isEmpty()) {
        check(QDir::fromNativeSeparators(QFileInfo(changed_source).canonicalFilePath()).contains(
            "/build/verification/",Qt::CaseInsensitive),"History source mutation requires a private fixture");
        QFile input(changed_source);check(input.open(QIODevice::ReadOnly),"Cannot back up private history source");
        const auto bytes=input.readAll();input.close();
        const auto file=std::filesystem::path(changed_source.toStdWString());
        const auto modified_time=std::filesystem::last_write_time(file);
        const auto restore_file=qScopeGuard([&] {
            QFile output(changed_source);if(output.open(QIODevice::WriteOnly|QIODevice::Truncate)) {
                output.write(bytes);output.close();std::filesystem::last_write_time(file,modified_time);
            }
        });
        auto source=document::PartDocument::load(file);check(source.history.size()==1,"Expected a one-feature private source");
        auto& feature=source.history.front();
        if(feature.feature_kind==document::FeatureKind::Feature) {
            check(feature.feature.symmetric,"Expected symmetric source geometry");feature.feature.sides[0].length+=3.;
        } else {
            check(feature.feature_kind==document::FeatureKind::Extrusion&&feature.extrusion.extent_mode==document::ProfileExtentMode::Symmetric,
                "Expected a symmetric extrusion fixture");feature.extrusion.length_forward+=3.;
        }
        kernel::OcctKernel kernel;const auto bodies=kernel.evaluate_history(source.kernel_operations());source.save(file,bodies);
        std::filesystem::last_write_time(file,modified_time+std::chrono::seconds(2));
        const auto restore_count=view.property("preparedSceneRestoreCount").toULongLong();
        const auto source_calculations=kernel::body_calculation_count.load();
        window.findChild<QAction*>("redoAction")->trigger();flush();render_frame();
        check(view.property("preparedSceneRestoreCount").toULongLong()==restore_count,"Changed Part restored stale drag geometry");
        const auto changed_depths=occurrence_max_z(view.mesh());
        check(changed_depths.size()==moved_depths.size()&&changed_depths.size()==2,
            "Changed source did not preserve both private fixture occurrence identities");
        for(const auto& [path,z]:moved_depths)
            check(changed_depths.contains(path)&&std::abs(changed_depths.at(path)-z-3.)<1e-8,
                "Redo failed the independently changed Part depth equation in an occurrence");
        check(kernel::body_calculation_count.load()==source_calculations,"Redo regenerated a changed source instead of using its calculated data");
        std::cout<<"Changed closed Part invalidates retained history geometry; exact updated depth and no Assembly calculation passed\n";
    }
}
