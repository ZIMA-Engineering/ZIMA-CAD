template<class RenderFrame,class CommitProfile> void verify_assembly_part_hole_refresh(QApplication& application,
        AssemblyWorkspaceWindow& window,viewer::MeshView& view,const workspace::Workspace& live,const RenderFrame& render_frame,
        const CommitProfile& commit_profile) {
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
    const auto source_id=source.template get<std::string>();
    const auto* displayed=live.open_assembly(live.displayed_document_id());
    check(displayed,"Hole refresh needs a displayed Assembly");
    // The console's component.list is deliberately limited to 10,000 rows.
    // Verify every occurrence against the complete native hierarchy instead.
    std::set<std::string> expected_paths;
    const auto descendants=[&](auto& self,const auto& nodes,const assembly::InstancePath& parent)->void {
        for(const auto& child:nodes) {
            if(!child.visible||child.manually_suppressed||child.dependency_suppressed)continue;
            const auto part_path=parent.child(child.occurrence_id);
            if(child.source_document_id==source_id)expected_paths.insert(part_path.encoded());
            self(self,child.children,part_path);
        }
    };
    const auto& assembly_doc=displayed->session.document();
    const auto suppressed=assembly_doc.effectively_suppressed_occurrences();
    for(const auto& component:assembly_doc.components) {
        if(!component.visible||suppressed.contains(component.occurrence_id))continue;
        const auto part_path=assembly::InstancePath{}.child(component.occurrence_id);
        if(component.source_document_id==source_id)expected_paths.insert(part_path.encoded());
        descendants(descendants,component.nested_snapshot,part_path);
    }
    check(expected_paths.contains(path),"Requested Part is not visible in the native hierarchy");
    const bool active_edit=qEnvironmentVariableIsSet("ZIMA_VERIFY_HOLE_ACTIVE_PART");
    const auto enter_source=[&] {
        QElapsedTimer enter;enter.start();
        check(active_edit?window.activate_occurrence_for_test(path):window.open_component_source(path),
            "Cannot enter hole source Part");flush();
        std::cout<<"Assembly enter Part active="<<active_edit<<" ready ms="<<enter.nsecsElapsed()/1e6<<std::endl;
    };
    const auto return_to_assembly=[&](const auto& retained_vertices,const auto& retained_triangles,const auto& retained_references) {
        const auto publication=view.base_mesh_revision(),references=view.reference_mesh_build_count();
        const auto uploads=view.property("gpuMeshUploadCount").toULongLong();
        if(active_edit&&qEnvironmentVariableIsSet("ZIMA_VERIFY_RETAINED_ACTIVE_PART_RETURN"))
            check(prepared_displayed_assembly_references(live,view),"Edited Part has no current native Assembly references");
        const auto refreshes=view.property("sourceRefreshCount").toULongLong();
        const auto styles=view.property("appearanceStyleBuildCount").toULongLong();
        if(active_edit)window.deactivate_active_occurrence_for_test();
        else for(int i=0;i<tabs->count();++i)if(tabs->tabData(i)==top){tabs->setCurrentIndex(i);break;}
        flush();render_frame();
        check(window.active_occurrence_path_for_test().empty(),"Return retained active Part ownership");
        if(active_edit) {
            const auto reads=view.property("sourceRefreshCount").toULongLong()-refreshes;
            const auto builds=view.property("appearanceStyleBuildCount").toULongLong()-styles;
            std::cout<<"Assembly return source refreshes="<<reads<<" style builds="<<builds<<std::endl;
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_NO_RETURN_REFRESH"))
                check(reads==0&&builds==0,"Return repeated synchronized source or appearance work");
        }
        if(!active_edit) {
            // A standalone Part is a dependency. Tab navigation keeps the
            // previous publication until the user explicitly regenerates.
            check(view.mesh().vertices==retained_vertices&&view.mesh().triangles==retained_triangles&&
                view.mesh().triangle_references==retained_references,"Tab change refreshed a dependent Assembly");
            auto* regenerate=window.findChild<QAction*>("regenerateDocumentAction");
            check(regenerate&&regenerate->isEnabled(),"Explicit Assembly regeneration unavailable");
            regenerate->trigger();flush();render_frame();
        }
        if(active_edit&&qEnvironmentVariableIsSet("ZIMA_VERIFY_RETAINED_ACTIVE_PART_RETURN"))
            check(view.base_mesh_revision()==publication&&view.reference_mesh_build_count()==references&&
                view.property("gpuMeshUploadCount").toULongLong()==uploads,
                "Returning from the current edited Part rebuilt the native Assembly packet");
    };
    enter_source();
    const auto* part=live.open_part(source.template get<std::string>());
    check(part&&!part->session.calculated_boundaries().empty(),"Hole source has no calculated material");
    auto* tree=window.findChild<QTreeWidget*>("documentTree");check(tree,"Hole source Tree missing");
    std::string body=active_edit?part->session.document().body_history.active_body_id():std::string{};
    for(QTreeWidgetItemIterator it(tree);body.empty()&&*it;++it)if((*it)->data(0,Qt::UserRole+3)=="part-body") {
        body=(*it)->data(0,Qt::UserRole).toString().toStdString();break;
    }
    check(!body.empty(),"Hole source Body missing");run("body.activate",{{"body",body}});flush();
    // A small free-positioned bore entirely inside the largest display facet.
    // This is a calculation fixture, not a persisted face/reference definition.
    const auto& mesh=active_edit?part->session.calculated_boundaries().back().mesh:view.mesh();
    kernel::Vec3 center{},direction{};double radius=0.;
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
    document::Placement placement;
    const bool boss=qEnvironmentVariableIsSet("ZIMA_VERIFY_CHANGED_PROFILE_OK")&&
        qEnvironmentVariableIsSet("ZIMA_VERIFY_ADDITIVE_PROFILE");
    const auto outside=boss?2.*radius:.01;
    placement.x=center.x-outside*direction.x;placement.y=center.y-outside*direction.y;placement.z=center.z-outside*direction.z;
    placement.rotation_y=degrees*std::acos(std::clamp(direction.z,-1.,1.));placement.rotation_z=degrees*std::atan2(direction.y,direction.x);
    const auto hole=qEnvironmentVariableIsSet("ZIMA_VERIFY_CHANGED_PROFILE_OK")
        ?commit_profile(placement,radius,2.*radius+.01)
        :run("hole.create",{{"diameter_mm",2.*radius},{"bore_length_mm",2.*radius+.01},
        {"placement",{{"x",center.x-.01*direction.x},{"y",center.y-.01*direction.y},{"z",center.z-.01*direction.z},
            {"rotation_y",degrees*std::acos(std::clamp(direction.z,-1.,1.))},{"rotation_z",degrees*std::atan2(direction.y,direction.x)}}}})
        .at("container").template get<std::string>();flush();
    check(std::ranges::any_of(view.mesh().triangle_references,[&](const auto& face){return face.owner_id==hole;}),
        "Hole fixture did not produce visible authored material faces");
    const auto calculations=kernel::body_calculation_count.load();
    QElapsedTimer timer;timer.start();
    return_to_assembly(before_vertices,before_triangles,before_references);
    std::cout<<"Assembly return after unsaved Part hole active="<<active_edit<<" ready ms="<<timer.nsecsElapsed()/1e6<<std::endl;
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
    enter_source();
    run("undo");flush();timer.restart();
    return_to_assembly(changed_vertices,changed_triangles,changed_references);
    std::cout<<"Assembly return after Part Hole Undo ready ms="<<timer.nsecsElapsed()/1e6<<std::endl;
    check(view.mesh().vertices==before_vertices&&view.mesh().triangles==before_triangles,
        "Part Hole Undo did not restore the Assembly geometry exactly");
    check(kernel::body_calculation_count.load()==calculations,"Part Hole Undo or Assembly return recalculated material");
    check(view.mesh().triangle_references==before_references,"Part Hole Undo changed stable face identities");
    verify_assembly_reference_packets(live,view);
    if(!save_copy.isEmpty())save("restored-source save");
    enter_source();run("redo");flush();timer.restart();
    return_to_assembly(before_vertices,before_triangles,before_references);
    std::cout<<"Assembly return after Part Hole Redo ready ms="<<timer.nsecsElapsed()/1e6<<std::endl;
    check(view.mesh().vertices==changed_vertices&&view.mesh().triangles==changed_triangles&&
        view.mesh().triangle_references==changed_references&&view.mesh().original_references.vertices==changed_refs_vertices,
        "Part Hole Redo did not restore exact geometry and reference identities");
    check(kernel::body_calculation_count.load()==calculations,"Part Hole Redo recalculated material");
    verify_assembly_reference_packets(live,view);
    std::cout<<"Root and all nested exact references, supports, side identities and Undo/Redo passed\n";

    std::cout<<(active_edit?"Active Part publication":"Standalone Part with explicit regeneration")
        <<" and nested Assembly Undo/Redo passed\n";
}
