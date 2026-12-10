void verify_assembly_drag_history(QApplication& application,AssemblyWorkspaceWindow& window,
        viewer::MeshView& view,const std::function<std::size_t()>& render_frame,
        const std::function<void()>& publish_complete_scene) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto run=[&](const char* command,commands::Json arguments=commands::Json::object()) {
        const auto result=window.execute_console_command(QString::fromStdString(
            commands::Json{{"command",command},{"arguments",std::move(arguments)}}.dump()));
        if(!result.ok)throw std::runtime_error(std::string(command)+": "+result.message);
        return result.data;
    };
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);};
    const auto items=run("component.list").at("items");check(!items.empty(),"Assembly drag fixture is empty");
    const auto fixture_kind=qEnvironmentVariable("ZIMA_VERIFY_DRAG_FIXTURE_KIND");
    const auto path=(fixture_kind.isEmpty()?items.front():items.back()).at("instance_path").get<std::string>();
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
    auto camera_seed=view.camera_state();camera_seed[4]*=.91F;camera_seed[5]+=13;camera_seed[6]-=9;
    view.set_camera_state(camera_seed);render_frame();
    const auto hit=select_origin();
    const auto camera=view.camera_state();
    // Clip planes legitimately follow the moved geometry. Compare fixed world
    // points on screen rather than the changing near-plane ray origins.
    const std::array screen_points{QPointF{0,0},QPointF{100,70},QPointF{double(view.width()),double(view.height())}};
    const auto plane_normal=view.ray_at({view.width()/2.,view.height()/2.})->second;
    const auto intersections=[&] {std::array<kernel::Vec3,3> result;for(std::size_t i=0;i<result.size();++i) {
        const auto ray=view.ray_at(screen_points[i]);check(ray.has_value(),"Camera witness ray is missing");
        const auto& [p,d]=*ray;
        const double t=-(p.x*plane_normal.x+p.y*plane_normal.y+p.z*plane_normal.z)/
            (d.x*plane_normal.x+d.y*plane_normal.y+d.z*plane_normal.z);
        result[i]={p.x+t*d.x,p.y+t*d.y,p.z+t*d.z};
    }return result;};
    const auto camera_intersections=intersections();
    const auto unchanged_camera=[&] {
        if(view.camera_state()!=camera)for(std::size_t i=0;i<camera.size();++i)
            std::cerr<<"Camera component "<<i<<" before="<<camera[i]<<" after="<<view.camera_state()[i]<<std::endl;
        const auto current=intersections();
        for(std::size_t i=0;i<current.size();++i) {
            const auto a=current[i],b=camera_intersections[i];
            std::cerr<<"Camera witness "<<i<<" displacement="<<std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)
                <<" tolerance="<<view.world_tolerance_for_pixels(.002)<<" viewport="<<view.width()<<'x'<<view.height()<<std::endl;
        }
        check(view.camera_state()==camera&&std::ranges::equal(current,camera_intersections,
            [&](kernel::Vec3 a,kernel::Vec3 b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<view.world_tolerance_for_pixels(.002);}),
            "Component drag changed the zoom, orientation, pan or camera target");
    };
    const auto before=run("component.get",{{"instance_path",path}});
    const auto vertices=view.mesh().vertices;const auto triangles=view.mesh().triangles;
    const auto calculations=kernel::body_calculation_count.load();
    const auto rigid_uploads=view.property("rigidTranslationUploadCount").toULongLong();
    QElapsedTimer timer;timer.start();
    const auto sample=[&](QEvent::Type type,QPointF point,const char* label) {
        QElapsedTimer event_timer;event_timer.start();mouse(type,point);render_frame();
        std::cout<<"Assembly purple-handle "<<label<<" ready ms="<<event_timer.nsecsElapsed()/1e6<<std::endl;
    };
    sample(QEvent::MouseButtonPress,hit,"press");
    sample(QEvent::MouseMove,hit+QPointF(31,23),"move-1");
    sample(QEvent::MouseMove,hit+QPointF(48,-11),"move-2");
    sample(QEvent::MouseMove,hit+QPointF(31,23),"move-return");
    const bool rigid_preview=view.rigid_motion_active();unchanged_camera();
    sample(QEvent::MouseButtonRelease,hit+QPointF(31,23),"release");
    unchanged_camera();
    std::cout<<"Assembly purple-handle drag ms="<<timer.nsecsElapsed()/1e6<<std::endl;
    std::cout<<"Assembly rigid translation uploads="<<view.property("rigidTranslationUploadCount").toULongLong()<<std::endl;
    if(!fixture_kind.isEmpty())check(view.property("rigidTranslationUploadCount").toULongLong()-rigid_uploads==
        (fixture_kind=="independent"&&!rigid_preview?3:0),"Mixed occurrence translation did not follow its ownership guard");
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
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_DRAG_SCENE_ORACLE")) {
        window.findChild<QAction*>("redoAction")->trigger();flush();render_frame();
        const auto retained=view.mesh();
        publish_complete_scene();flush();render_frame();
        const auto& ordinary=view.mesh();
        const auto near=[](kernel::Vec3 a,kernel::Vec3 b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<=1e-8;};
        const auto compare=[&](const auto& a,const auto& b) {
            check(a.vertices.size()==b.vertices.size()&&a.triangles==b.triangles&&a.triangle_references==b.triangle_references,
                "Drag scene oracle changed material topology or exact face identity");
            if(!std::equal(a.vertices.begin(),a.vertices.end(),b.vertices.begin(),near)) {
                std::vector<bool> used(a.vertices.size());for(auto i:a.triangles)used[i]=true;
                std::size_t changed=0,used_changed=0;double maximum=0;
                for(std::size_t i=0;i<a.vertices.size();++i)if(!near(a.vertices[i],b.vertices[i])) {
                    ++changed;used_changed+=used[i];const auto& p=a.vertices[i];const auto& q=b.vertices[i];
                    maximum=std::max(maximum,std::hypot(p.x-q.x,p.y-q.y,p.z-q.z));
                    if(changed<=2)std::cerr<<"Drag vertex "<<i<<" used="<<used[i]<<" retained="<<p.x<<','<<p.y<<','<<p.z<<" ordinary="<<q.x<<','<<q.y<<','<<q.z<<std::endl;
                }
                std::cerr<<"Drag vertex differences="<<changed<<" used="<<used_changed<<" max_mm="<<maximum<<std::endl;
                throw std::runtime_error("Drag scene oracle changed material coordinates");
            }
            std::cout<<"Drag scene oracle edges="<<a.edges.size()<<'/'<<b.edges.size()<<" points="<<a.points.size()<<'/'<<b.points.size()
                <<" axes="<<a.axes.size()<<'/'<<b.axes.size()<<std::endl;
            check(a.edges.size()==b.edges.size()&&a.points.size()==b.points.size()&&a.axes.size()==b.axes.size(),
                "Drag scene oracle lost display or reference annotations");
            const auto key=[](const auto& r){return std::tuple(r.owner_id,r.semantic_key,r.instance_path.get());};
            std::multimap<std::tuple<std::string,std::string,std::string>,std::size_t> edges,points,axes;
            for(std::size_t i=0;i<b.edges.size();++i)edges.emplace(key(b.edges[i].reference),i);
            for(std::size_t i=0;i<b.points.size();++i)points.emplace(key(b.points[i].reference),i);
            for(std::size_t i=0;i<b.axes.size();++i)axes.emplace(key(b.axes[i].reference),i);
            for(const auto& edge:a.edges) {
                const auto [first,last]=edges.equal_range(key(edge.reference));
                const auto found=std::find_if(first,last,[&](const auto& item) {
                    const auto& other=b.edges[item.second];
                    return edge.points.size()==other.points.size()&&std::equal(edge.points.begin(),edge.points.end(),other.points.begin(),near)&&
                        edge.construction==other.construction&&edge.overlay==other.overlay&&edge.infinite==other.infinite&&
                        edge.parameter_seam==other.parameter_seam&&edge.display_owner_id==other.display_owner_id;
                });
                check(found!=last,"Drag scene oracle changed edge shape, identity or presentation");edges.erase(found);
            }
            for(const auto& point:a.points) {
                const auto [first,last]=points.equal_range(key(point.reference));
                const auto found=std::find_if(first,last,[&](const auto& item){return near(point.position,b.points[item.second].position);});
                check(found!=last,"Drag scene oracle changed point coordinates or identity");points.erase(found);
            }
            for(const auto& axis:a.axes) {
                const auto [first,last]=axes.equal_range(key(axis.reference));
                const auto found=std::find_if(first,last,[&](const auto& item){const auto& other=b.axes[item.second];return near(axis.point,other.point)&&near(axis.direction,other.direction);});
                check(found!=last,"Drag scene oracle changed axis coordinates or identity");axes.erase(found);
            }
        };
        compare(retained,ordinary);compare(retained.original_references,ordinary.original_references);
        check(retained.dimensions==ordinary.dimensions&&retained.images.size()==ordinary.images.size(),"Drag scene oracle changed dimensions or images");
        check(kernel::body_calculation_count.load()==calculations,"Drag scene oracle calculated material");
        std::cout<<"Assembly drag complete ordinary-scene oracle passed (1e-8 mm coordinate tolerance, exact identities)\n";
        return;
    }
    const auto guard_case=qEnvironmentVariable("ZIMA_VERIFY_HISTORY_GUARD_CASE");
    if(!guard_case.isEmpty()) {
        const auto revisions=run("documents");
        const auto restores=view.property("preparedSceneRestoreCount").toULongLong();
        bool redo=true,retained=false;
        if(guard_case=="cancel"||guard_case=="no-motion"||guard_case=="return") {
            const auto origin=select_origin();mouse(QEvent::MouseButtonPress,origin);
            if(guard_case=="cancel"||guard_case=="return") {
                mouse(QEvent::MouseMove,origin+QPointF(-19,27));render_frame();
                check(view.rigid_motion_active()||view.mesh().vertices!=vertices,"Cancelled drag never displayed its pending movement");
                unchanged_camera();
                if(guard_case=="cancel") {
                    QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
                    QApplication::sendEvent(&window,&escape);flush();
                }else mouse(QEvent::MouseMove,origin);
            }
            mouse(QEvent::MouseButtonRelease,origin);render_frame();
            unchanged_camera();
            std::cerr<<"Guard "<<guard_case.toStdString()<<" document="<<(run("documents")==revisions)
                <<" component="<<(run("component.get",{{"instance_path",path}})==before)<<" vertices="<<(view.mesh().vertices==vertices)<<std::endl;
            if(run("component.get",{{"instance_path",path}})!=before)std::cerr<<"Before "<<before.at("placement").dump()<<" after "<<run("component.get",{{"instance_path",path}}).at("placement").dump()<<std::endl;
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
