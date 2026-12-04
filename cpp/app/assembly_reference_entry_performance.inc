// Included in the navigation verification's anonymous namespace.
template<class RenderFrame> void verify_assembly_reference_entry(QApplication& application,
        AssemblyWorkspaceWindow& window,viewer::MeshView& view,const RenderFrame& render_frame) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    check(QDir::fromNativeSeparators(QFileInfo(qEnvironmentVariable(
        "ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE")).canonicalFilePath()).contains(
            "/build/verification/",Qt::CaseInsensitive),"Reference timing requires a private fixture");
    auto* progress=window.findChild<QProgressBar*>("fileOperationProgress");
    check(progress&&QRegularExpression(QString::fromUtf8(" — [0-9]+ [sс]$")).match(progress->format()).hasMatch(),
        "Completed loading did not show elapsed seconds in the status progress bar");
    std::cout<<"Operation progress completed format="<<progress->format().toStdString()<<std::endl;
    const auto flush=[&] {
        application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        application.processEvents();static_cast<void>(render_frame());
    };
    // Container placement in an Assembly accepts its immediate components.
    // This fixture consists of nested Assemblies, so insert one of its existing
    // calculated Parts directly into the unsaved private root for the point pick.
    const bool face_entry=qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_REFERENCE_FACE");
    std::map<std::string,std::size_t> occurrence_faces;
    for(const auto& face:view.mesh().triangle_references)
        if(!face.instance_path.empty() && (!face_entry ||
                (face.surface && face.surface->kind==kernel::SurfaceGeometry::Kind::Plane)))
            ++occurrence_faces[face.instance_path];
    check(!occurrence_faces.empty(),"Reference timing has no Part source");
    const auto source_path=std::ranges::max_element(occurrence_faces,{},[](const auto& item){return item.second;})->first;
    auto* tabs=window.findChild<QTabBar*>("documentTabs");check(tabs,"Reference timing tabs missing");
    const auto root=tabs->tabData(tabs->currentIndex());
    check(window.open_component_source(source_path),"Cannot open reference timing source");flush();
    const auto source_id=window.execute_console_command("context").data.at("active_document").get<std::string>();
    bool restored=false;
    for(int i=0;i<tabs->count();++i)if(tabs->tabData(i)==root){tabs->setCurrentIndex(i);restored=true;break;}
    check(restored,"Reference timing Assembly tab missing");flush();
    const auto insertion=window.execute_console_command(QString::fromStdString(commands::Json{
        {"command","component.insert"},{"arguments",{{"source",source_id},{"name","Reference timing immediate source"}}}}.dump()));
    check(insertion.ok,"Cannot prepare immediate reference timing source");
    view.set_selection_filter(viewer::SelectionFilter::All);view.fit_all();flush();
    if(face_entry) {
        // Aim at the largest planar triangle of the inserted source. A coarse
        // whole-Assembly screen grid can miss an otherwise valid small face.
        const auto occurrence=insertion.data.at("instance_path").get<std::string>();
        const auto& mesh=view.mesh();double best=0;kernel::Vec3 center{},normal{},up{};
        for(std::size_t i=0;i<mesh.triangle_references.size();++i) {
            const auto& face=mesh.triangle_references[i];
            if(face.instance_path!=occurrence || !face.surface ||
                    face.surface->kind!=kernel::SurfaceGeometry::Kind::Plane)continue;
            const auto a=mesh.vertices.at(mesh.triangles.at(3*i));
            const auto b=mesh.vertices.at(mesh.triangles.at(3*i+1));
            const auto c=mesh.vertices.at(mesh.triangles.at(3*i+2));
            const kernel::Vec3 u{b.x-a.x,b.y-a.y,b.z-a.z},v{c.x-a.x,c.y-a.y,c.z-a.z};
            const kernel::Vec3 n{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
            const double area=std::hypot(n.x,n.y,n.z);if(area<=best)continue;
            best=area;center={(a.x+b.x+c.x)/3.,(a.y+b.y+c.y)/3.,(a.z+b.z+c.z)/3.};
            normal={n.x/area,n.y/area,n.z/area};up=u;
        }
        check(best>0,"Inserted reference source has no visible planar triangle");
        const double distance=std::max(100.,std::sqrt(best)*3.);
        view.set_camera_frame({center.x+normal.x*distance,center.y+normal.y*distance,center.z+normal.z*distance},
            {-normal.x,-normal.y,-normal.z},up,viewer::ProjectionMode::Orthographic,distance,45.);
        flush();
    }
    const auto before=window.execute_console_command("documents").data;
    const auto camera=view.camera_state();
    const auto triangles=view.mesh().triangles.size();
    const auto vertices=view.mesh().vertices.size();
    const auto mouse=[&](QWidget* target,QPointF pixel,Qt::MouseButton button) {
        for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QElapsedTimer elapsed;elapsed.start();
            QMouseEvent event(type,pixel,QPointF(target->mapToGlobal(pixel.toPoint())),button,
                type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(target,&event);
            if(target==&view&&button==Qt::LeftButton)std::cerr<<"Reference mouse "<<(type==QEvent::MouseButtonPress?"press":"release")<<" dispatch ms="<<elapsed.nsecsElapsed()/1e6<<'\n';
            elapsed.restart();application.processEvents();
            if(target==&view&&button==Qt::LeftButton)std::cerr<<"Reference mouse event flush ms="<<elapsed.nsecsElapsed()/1e6<<'\n';
        }
    };
    const auto measure=[&](const std::string& label,auto operation) {
        QThreadPool::globalInstance()->waitForDone();
        const auto calculations=kernel::body_calculation_count.load();
        const auto publications=view.base_mesh_revision();
        const auto uploads=view.property("gpuMeshUploadCount").toULongLong();
        const auto refreshes=view.property("sourceRefreshCount").toULongLong();
        const auto reference_builds=view.reference_mesh_build_count();
        std::cout<<"Assembly reference beginning "<<label<<std::endl;
        QElapsedTimer timer;timer.start();operation();flush();
        std::cout<<"Assembly reference "<<label<<" ms="<<timer.nsecsElapsed()/1e6
            <<" publications="<<view.base_mesh_revision()-publications
            <<" uploads="<<view.property("gpuMeshUploadCount").toULongLong()-uploads
            <<" source_refreshes="<<view.property("sourceRefreshCount").toULongLong()-refreshes<<std::endl;
        std::cout<<"Assembly reference "<<label<<" reference_builds="<<view.reference_mesh_build_count()-reference_builds<<std::endl;
        check(kernel::body_calculation_count.load()==calculations,"Reference draft calculated material");
    };
    const bool all_commands=qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_REFERENCE_COMMANDS");
    const bool all_datums=all_commands||qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_REFERENCE_DATUMS");
    std::optional<QPointF> previous_pixel;
    for(int datum=all_datums?0:2;datum<(all_commands?5:3);++datum)for(int repeat=0;repeat<2;++repeat) {
        const auto expected=datum==0?document::FeatureType::Point:datum==1?document::FeatureType::Axis:document::FeatureType::Plane;
        const std::string name=datum==0?"point":datum==1?"axis":datum==2?"plane":datum==3?"curve3d":"pattern";
        const auto action_name=datum<3?"featureShortcut"+std::to_string(datum)+"Action":datum==3?"curve3DAction":"patternAction";
        auto* action=window.findChild<QAction*>(action_name.c_str());
        check(action&&action->isEnabled(),"Assembly reference command unavailable");
        measure("open-"+name,[&]{action->trigger();});
        QDialog* dialog=nullptr;
        PlacementReferenceDialog* placement_dialog=nullptr;
        for(auto* candidate:window.findChildren<QDialog*>())if(candidate->isVisible())
            if(auto* placement=dynamic_cast<PlacementReferenceDialog*>(candidate)) {
                check(!dialog,"Multiple placement editors visible");dialog=candidate;placement_dialog=placement;
            }
        check(dialog&&placement_dialog,"Reference timing placement editor missing");
        auto* primitive=dynamic_cast<PrimitivePropertiesDialog*>(dialog);
        if(datum<3)check(primitive&&primitive->pending_value().feature.type==expected,
            "Reference timing opened a different datum feature");
        else if(datum==3)check(dialog->findChild<QTableWidget*>("curve3DPoints"),"Reference timing did not open 3D Curve");
        else check(dialog->objectName()=="patternDialog","Reference timing did not open Pattern");
        auto* table=dialog->findChild<QTableWidget*>(datum<3?"primitiveReferenceTable":datum==3?"constructionReferenceTable":"sweepPlacementReferences");
        check(table&&table->rowCount()>0&&table->item(0,1),"Container placement field missing");
        table->scrollToItem(table->item(0,1));flush();
        measure("arm-reference",[&]{mouse(table->viewport(),table->visualItemRect(table->item(0,1)).center(),Qt::LeftButton);});
        std::optional<QPointF> pixel;
        std::optional<viewer::ViewerCandidate> selected;
        kernel::Vec3 anchor{},normal{};
        std::map<int,std::size_t> offered_kinds;
        std::size_t offered_planes=0;
        // Use an actual persisted point accepted by the ordinary command
        // picker. The draft must reach that exact source position.
        std::vector<QPointF> probes;
        if(previous_pixel)probes.push_back(*previous_pixel);
        for(int y=30;y<view.height();y+=45)for(int x=30;x<view.width();x+=45)probes.emplace_back(x,y);
        for(const auto& at:probes) {
            if(selected)break;
            // Grip hits own the click even when source geometry can
            // also be hovered there. Exercise an unobstructed reference pick.
            if(const auto grip=view.placement_origin_handle_position();grip&&
                    QLineF(*grip,at).length()<=15.*view.devicePixelRatioF())continue;
            const auto ray=view.ray_at(at);
            bool on_extent=false;
            if(ray)for(const auto& handle:view.extent_manipulators()) {
                const double length=std::hypot(handle.direction.x,handle.direction.y,handle.direction.z);
                if(length<=1e-12)continue;
                const double tolerance=view.world_tolerance_for_pixels(18.*view.devicePixelRatioF());
                for(int end=0;end<(handle.point_only?1:2);++end) {
                    const kernel::Vec3 p{handle.origin.x+end*handle.length*handle.direction.x/length-ray->first.x,
                        handle.origin.y+end*handle.length*handle.direction.y/length-ray->first.y,
                        handle.origin.z+end*handle.length*handle.direction.z/length-ray->first.z};
                    const auto& d=ray->second;const double t=(p.x*d.x+p.y*d.y+p.z*d.z)/(d.x*d.x+d.y*d.y+d.z*d.z);
                    if(std::hypot(p.x-t*d.x,p.y-t*d.y,p.z-t*d.z)<=tolerance)on_extent=true;
                }
            }
            if(on_extent)continue;
            for(const auto& candidate:view.selection_candidates_at(at)) {
                ++offered_kinds[static_cast<int>(candidate.kind)];
                if(candidate.kind!=(face_entry?viewer::CandidateKind::Face:viewer::CandidateKind::Vertex)||candidate.instance_path.empty()||
                    candidate.semantic_key.starts_with("origin:"))continue;
                if(face_entry) {
                    // Verify the exact authored support, independently of
                    // the float display triangles used to find the click.
                    const auto& faces=candidate.geometry==viewer::CandidateGeometry::OriginalReference
                        ?view.mesh().original_references.triangle_references:view.mesh().triangle_references;
                    const auto face=std::ranges::find_if(faces,[&](const auto& reference) {
                        return reference.owner_id==candidate.owner_id && reference.semantic_key==candidate.semantic_key &&
                            reference.instance_path==candidate.instance_path;
                    });
                    if(face==faces.end() || !face->surface || face->surface->kind!=kernel::SurfaceGeometry::Kind::Plane)continue;
                    ++offered_planes;
                    anchor=face->surface->origin;normal=face->surface->axis;
                } else {
                    const auto point=view.candidate_point(candidate);if(!point)continue;
                    anchor=point->position;
                }
                selected=candidate;pixel=at;break;
            }
        }
        if(!selected) {
            std::cerr<<"Reference timing offered exact planes="<<offered_planes;
            for(const auto& [kind,count]:offered_kinds)std::cerr<<" kind="<<kind<<" count="<<count;
            std::cerr<<'\n';
            const auto filter=view.candidate_filter();view.set_candidate_filter({},false);
            std::map<std::string,std::size_t> raw_faces;
            for(int y=30;y<view.height();y+=90)for(int x=30;x<view.width();x+=90)
                for(const auto& candidate:view.selection_candidates_at({double(x),double(y)}))
                    if(candidate.kind==viewer::CandidateKind::Face)++raw_faces[candidate.instance_path];
            view.set_candidate_filter(filter,false);
            for(const auto& [path,count]:raw_faces)std::cerr<<"Reference timing raw face path="<<path<<" count="<<count<<'\n';
        }
        check(selected.has_value(),"No offered component point/planar face for reference timing");
        QMouseEvent move(QEvent::MouseMove,*pixel,QPointF(view.mapToGlobal(pixel->toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(&view,&move);flush();
        const auto candidates=view.selection_candidates_at(*pixel);
        for(std::size_t i=0;i<candidates.size()&&view.hovered_candidate()!=selected;++i)
            mouse(&view,*pixel,Qt::RightButton);
        check(view.hovered_candidate()==selected,"Reference cycling did not offer the selected exact point");
        std::cout<<"Reference timing click "<<name<<" x="<<pixel->x()<<" y="<<pixel->y()
            <<" key="<<selected->semantic_key<<std::endl;
        measure(all_datums?name+"-confirm-reference":"confirm-reference",[&]{mouse(&view,*pixel,Qt::LeftButton);});
        const auto placement=primitive?primitive->pending_value().placement:placement_dialog->placement_seed();
        const auto references=placement_dialog->references_without(std::numeric_limits<std::size_t>::max());
        check(std::ranges::any_of(references,[&](const auto& reference){
            return reference.owner_id==selected->owner_id&&reference.semantic_key==selected->semantic_key&&
                reference.instance_path==selected->instance_path;}),"Container lost the confirmed occurrence/reference identity");
        if(primitive)check(placement.reference_valid,"Confirmed datum placement is unresolved");
        if(face_entry)
            check(std::abs((placement.x-anchor.x)*normal.x+(placement.y-anchor.y)*normal.y+
                (placement.z-anchor.z)*normal.z)<1e-6,"Container Origin is outside the selected plane");
        else check(std::abs(placement.x-anchor.x)<1e-6&&std::abs(placement.y-anchor.y)<1e-6&&
            std::abs(placement.z-anchor.z)<1e-6,"Container Origin differs from the selected exact point");
        check(window.execute_console_command("documents").data==before,"Reference draft changed the document");
        previous_pixel=pixel;
        measure("cancel-entered-"+name,[&]{dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();});
        check(window.execute_console_command("documents").data==before,"Reference Cancel changed the document");
        check(view.camera_state()==camera&&view.mesh().triangles.size()==triangles&&view.mesh().vertices.size()==vertices,
            "Reference Cancel changed Assembly camera or geometry counts");
    }
    std::cout<<"Assembly reference: two actual "<<(all_commands?"Point/Axis/Plane/Curve3D/Pattern":all_datums?"Point/Axis/Plane":"Plane")<<' '
        <<(face_entry?"face":"point")<<" picks per command and unchanged Cancels passed; fixture was not saved\n";
}
