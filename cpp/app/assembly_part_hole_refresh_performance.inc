template<class RenderFrame> void verify_assembly_part_hole_refresh(QApplication& application,
        AssemblyWorkspaceWindow& window,viewer::MeshView& view,const workspace::Workspace& live,const RenderFrame& render_frame) {
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    const auto run=[&](const char* command,commands::Json arguments=commands::Json::object()) {
        const auto result=window.execute_console_command(QString::fromStdString(
            commands::Json{{"command",command},{"arguments",std::move(arguments)}}.dump()));
        if(!result.ok)throw std::runtime_error(std::string(command)+": "+result.message);
        return result.data;
    };
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);};
    auto* tabs=window.findChild<QTabBar*>("documentTabs");check(tabs,"Hole refresh tabs missing");
    const auto top=tabs->tabData(tabs->currentIndex());
    const auto before_references=view.mesh().triangle_references;
    const auto before_vertices=view.mesh().vertices;const auto before_triangles=view.mesh().triangles;
    std::map<std::string,std::size_t> paths;
    for(const auto& face:view.mesh().triangle_references)if(!face.instance_path.empty())++paths[face.instance_path];
    check(!paths.empty(),"Hole refresh has no source Part");
    auto path=std::ranges::min_element(paths,{},[](const auto& entry){return entry.second;})->first;
    const auto requested=qEnvironmentVariable("ZIMA_VERIFY_COMMAND_INSTANCE_PATH");
    if(!requested.isEmpty()) {
        check(paths.contains(requested.toStdString()),"Requested changed Part occurrence is not visible");
        path=requested.toStdString();
    }
    const auto source=run("component.get",{{"instance_path",path}}).at("source_document");
    const auto hierarchy=run("component.list",{{"recursive",true},{"limit",10000}});
    check(hierarchy.at("items").size()==hierarchy.at("total").template get<std::size_t>(),"Hole refresh hierarchy was truncated");
    std::set<std::string> expected_paths;
    for(const auto& occurrence:hierarchy.at("items"))if(occurrence.at("source_document")==source&&
            occurrence.at("effective_visible").template get<bool>())
        expected_paths.insert(occurrence.at("instance_path").template get<std::string>());
    check(window.open_component_source(path),"Cannot open hole source Part");flush();
    auto* tree=window.findChild<QTreeWidget*>("documentTree");check(tree,"Hole source Tree missing");
    std::string body;
    for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="part-body") {
        body=(*it)->data(0,Qt::UserRole).toString().toStdString();break;
    }
    check(!body.empty(),"Hole source Body missing");run("body.activate",{{"body",body}});flush();
    // A small free-positioned bore entirely inside the largest display facet.
    // This is a calculation fixture, not a persisted face/reference definition.
    const auto& mesh=view.mesh();kernel::Vec3 center{},direction{};double radius=0.;
    const auto minus=[](auto a,auto b){return kernel::Vec3{a.x-b.x,a.y-b.y,a.z-b.z};};
    const auto length=[](auto p){return std::hypot(p.x,p.y,p.z);};
    for(std::size_t i=0;i+2<mesh.triangles.size();i+=3) {
        const auto a=mesh.vertices[mesh.triangles[i]],b=mesh.vertices[mesh.triangles[i+1]],c=mesh.vertices[mesh.triangles[i+2]];
        const auto ab=minus(b,a),ac=minus(c,a);
        const kernel::Vec3 normal{ab.y*ac.z-ab.z*ac.y,ab.z*ac.x-ab.x*ac.z,ab.x*ac.y-ab.y*ac.x};
        const auto area2=length(normal),perimeter=length(ab)+length(ac)+length(minus(c,b));
        if(area2<=1e-10||perimeter<=1e-10)continue;
        const auto candidate=std::min(1.,.1*area2/perimeter);
        if(candidate<=radius)continue;
        radius=candidate;direction={-normal.x/area2,-normal.y/area2,-normal.z/area2};
        center={(a.x+b.x+c.x)/3.,(a.y+b.y+c.y)/3.,(a.z+b.z+c.z)/3.};
    }
    check(radius>1e-3,"Hole refresh fixture has no suitable facet");
    const auto degrees=180./std::acos(-1.);
    const auto hole=run("hole.create",{{"diameter_mm",2.*radius},{"bore_length_mm",2.*radius+.01},
        {"placement",{{"x",center.x-.01*direction.x},{"y",center.y-.01*direction.y},{"z",center.z-.01*direction.z},
            {"rotation_y",degrees*std::acos(std::clamp(direction.z,-1.,1.))},{"rotation_z",degrees*std::atan2(direction.y,direction.x)}}}})
        .at("container").template get<std::string>();flush();
    check(std::ranges::any_of(view.mesh().triangle_references,[&](const auto& face){return face.owner_id==hole;}),
        "Hole fixture did not produce visible authored material faces");
    const auto calculations=kernel::body_calculation_count.load();
    QElapsedTimer timer;timer.start();
    for(int i=0;i<tabs->count();++i)if(tabs->tabData(i)==top){tabs->setCurrentIndex(i);break;}
    flush();render_frame();
    std::cout<<"Assembly return after unsaved Part hole ready ms="<<timer.nsecsElapsed()/1e6<<std::endl;
    check(view.mesh().vertices!=before_vertices||view.mesh().triangles!=before_triangles,"Assembly retained the old Part after the Hole");
    std::set<std::string> changed_paths;
    for(const auto& face:view.mesh().triangle_references)if(face.owner_id==hole)changed_paths.insert(face.instance_path.get());
    check(changed_paths==expected_paths,"Assembly did not display the Hole in every exact source occurrence");
    check(kernel::body_calculation_count.load()==calculations,"Assembly tab recalculated material after the Part Hole");
    verify_assembly_reference_packets(live,view);
    const auto changed_vertices=view.mesh().vertices,changed_refs_vertices=view.mesh().original_references.vertices;
    const auto changed_triangles=view.mesh().triangles;
    const auto changed_references=view.mesh().triangle_references;
    const auto save_copy=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_SAVE_AFTER_HOLE");
    const auto save=[&](const char* label) {
        const auto directory=QFileInfo(save_copy).canonicalFilePath();
        check(!directory.isEmpty()&&QDir::fromNativeSeparators(directory).contains("/build/verification/",Qt::CaseInsensitive),
            "Save measurement requires a private verification directory");
        for(const auto& row:run("documents"))if(row.at("needs_save").template get<bool>())
            check(QFileInfo(QString::fromStdString(row.at("path").template get<std::string>())).canonicalPath()==directory,
                "Save measurement would write outside the private fixture");
        QThreadPool::globalInstance()->waitForDone();timer.restart();
        run("save");flush();QThreadPool::globalInstance()->waitForDone();flush();render_frame();
        std::cout<<"Assembly "<<label<<" ready ms="<<timer.nsecsElapsed()/1e6<<std::endl;
        check(kernel::body_calculation_count.load()==calculations,"Saving the Assembly regenerated material");
    };
    if(!save_copy.isEmpty()){save("changed-source save");save("unchanged save");}
    check(window.open_component_source(path),"Cannot return to the changed source Part");flush();
    run("undo");flush();timer.restart();
    for(int i=0;i<tabs->count();++i)if(tabs->tabData(i)==top){tabs->setCurrentIndex(i);break;}
    flush();render_frame();
    std::cout<<"Assembly return after Part Hole Undo ready ms="<<timer.nsecsElapsed()/1e6<<std::endl;
    check(view.mesh().vertices==before_vertices&&view.mesh().triangles==before_triangles,
        "Part Hole Undo did not restore the Assembly geometry exactly");
    check(kernel::body_calculation_count.load()==calculations,"Part Hole Undo or Assembly return recalculated material");
    check(view.mesh().triangle_references==before_references,"Part Hole Undo changed stable face identities");
    verify_assembly_reference_packets(live,view);
    if(!save_copy.isEmpty())save("restored-source save");
    check(window.open_component_source(path),"Cannot return to source for Redo");flush();run("redo");flush();timer.restart();
    for(int i=0;i<tabs->count();++i)if(tabs->tabData(i)==top){tabs->setCurrentIndex(i);break;}
    flush();render_frame();
    std::cout<<"Assembly return after Part Hole Redo ready ms="<<timer.nsecsElapsed()/1e6<<std::endl;
    check(view.mesh().vertices==changed_vertices&&view.mesh().triangles==changed_triangles&&
        view.mesh().triangle_references==changed_references&&view.mesh().original_references.vertices==changed_refs_vertices,
        "Part Hole Redo did not restore exact geometry and reference identities");
    check(kernel::body_calculation_count.load()==calculations,"Part Hole Redo recalculated material");
    verify_assembly_reference_packets(live,view);
    std::cout<<"Root and all nested exact references, supports, side identities and Undo/Redo passed\n";

    std::cout<<"Unsaved Part Hole and Undo reflected in nested Assembly without regeneration passed\n";
}
