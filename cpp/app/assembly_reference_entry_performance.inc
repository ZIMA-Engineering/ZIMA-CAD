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
    // Exercise the real nested occurrence path in the user's Assembly. Do not
    // replace it with an immediate insertion that would bypass nested entry.
    const bool sketch_entry=qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_SKETCH_REFERENCE_ENTRY");
    const bool feature_sketch_entry=qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_FEATURE_SKETCH_REFERENCE");
    const bool face_entry=sketch_entry||feature_sketch_entry||qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_REFERENCE_FACE");
    std::map<std::string,std::size_t> occurrence_faces;
    for(const auto& face:view.mesh().triangle_references)
        if(!face.instance_path.empty() && (!face_entry ||
                (face.surface && face.surface->kind==kernel::SurfaceGeometry::Kind::Plane)))
            ++occurrence_faces[face.instance_path];
    check(!occurrence_faces.empty(),"Reference timing has no Part source");
    const auto source_path=std::ranges::max_element(occurrence_faces,{},[](const auto& item){return item.second;})->first;
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_ACTIVATION")) {
        const auto calculations=kernel::body_calculation_count.load();
        const auto triangles=view.mesh().triangles.size();
        const auto root_context=window.execute_console_command("context").data;
        const auto sample=[&](const std::string& name,auto operation) {
            QThreadPool::globalInstance()->waitForDone();
            const auto publications=view.base_mesh_revision();
            QElapsedTimer timer;timer.start();operation();flush();
            std::cout<<"Assembly activation "<<name<<" ms="<<timer.nsecsElapsed()/1e6
                <<" publications="<<view.base_mesh_revision()-publications<<std::endl;
            check(kernel::body_calculation_count.load()==calculations,"Activation calculated material");
            check(view.mesh().triangles.size()==triangles,"Activation changed material triangle count");
            check(window.execute_console_command("context").data.at("displayed_document")==root_context.at("displayed_document"),
                "Activation replaced the displayed top Assembly");
        };
        for(int repeat=0;repeat<2;++repeat)for(const bool part:{true,false}) {
            auto path=assembly::InstancePath::decode(source_path);
            if(!part) {check(path.occurrence_ids.size()>1,"Activation fixture has no nested Assembly");path.occurrence_ids.pop_back();}
            sample(part?"part":"assembly",[&]{check(window.activate_occurrence_for_test(path.encoded()),"Cannot activate representative occurrence");});
            check(window.active_occurrence_path_for_test()==path.encoded(),"Activation selected the wrong occurrence");
            if(part&&qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_ORDINARY_SELECTION")) {
                verify_active_part_selection(application,window,view,render_frame);return;
            }
            if(part) {
                auto* filter_combo=window.findChild<QComboBox*>("selectionFilterCombo");
                check(filter_combo,"Activation selection filter missing");
                const int initial=filter_combo->currentIndex();
                for(const auto filter:{viewer::SelectionFilter::Faces,viewer::SelectionFilter::Curves,viewer::SelectionFilter::Points}) {
                    filter_combo->setCurrentIndex(static_cast<int>(filter));flush();
                    const auto predicate=view.candidate_filter();check(bool(predicate),"Active Part lost its occurrence filter");
                    for(const auto kind:{viewer::CandidateKind::Face,viewer::CandidateKind::Edge,viewer::CandidateKind::Vertex}) {
                        viewer::ViewerCandidate own;own.kind=kind;own.instance_path=path.encoded();
                        check(predicate(own),"Ordinary Part filter rejected its active occurrence");
                        auto foreign=own;foreign.instance_path.clear();check(!predicate(foreign),"Ordinary Part filter admitted root geometry");
                        for(const auto& [other,count]:occurrence_faces)if(other!=path.encoded()) {
                            foreign.instance_path=other;check(!predicate(foreign),"Ordinary Part filter admitted another occurrence");
                        }
                    }
                }
                filter_combo->setCurrentIndex(initial);flush();
            }
            sample("deactivate",[&]{window.deactivate_active_occurrence_for_test();});
            check(window.active_occurrence_path_for_test().empty(),"Deactivation retained an active occurrence");
        }
        std::cout<<"Assembly activation: repeated Part/Assembly activation, displayed root and material count retained, no calculation; private fixture not saved\n";
        return;
    }
    std::string target_occurrence=source_path;
    const auto active_context=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_REFERENCE_CONTEXT").toStdString();
    const bool standalone=active_context=="standalone";
    const auto displayed=window.execute_console_command("context");
    check(displayed.ok,"Cannot read the displayed reference fixture document");
    const auto hierarchy=window.execute_console_command(QString::fromStdString(commands::Json{
        {"command","component.list"},{"arguments",{{"document",displayed.data.at("displayed_document")},
            {"recursive",true},{"limit",10000}}}}.dump()));
    check(hierarchy.ok,"Cannot read persisted reference occurrence frames");
    std::map<std::string,commands::Json> occurrence_placements;
    for(const auto& row:hierarchy.data.at("items"))occurrence_placements.emplace(row.at("instance_path").get<std::string>(),row.at("placement"));
    if(standalone) {
        check(window.open_component_source(source_path),"Cannot open standalone reference timing source");flush();
        target_occurrence.clear();
    }else if(!active_context.empty()) {
        auto path=assembly::InstancePath::decode(source_path);
        if(active_context=="assembly") {
            check(path.occurrence_ids.size()>1,"Reference fixture has no nested Assembly");
            path.occurrence_ids.pop_back();
        }else check(active_context=="part","Unknown reference timing context");
        QElapsedTimer activation;activation.start();
        check(window.activate_occurrence_for_test(path.encoded()),"Cannot activate reference timing context");flush();
        std::cout<<"Assembly reference activate-"<<active_context<<" ms="<<activation.nsecsElapsed()/1e6<<std::endl;
    }
    view.set_selection_filter(viewer::SelectionFilter::All);view.fit_all();flush();
    if(face_entry) {
        // Aim at the largest planar triangle of the inserted source. A coarse
        // whole-Assembly screen grid can miss an otherwise valid small face.
        const auto& occurrence=target_occurrence;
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
        check(!view.property("curveDraftOracleFailure").toBool(),"Curve reference oracle reported a caught preview failure");
    };
    const bool all_commands=qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_REFERENCE_COMMANDS");
    const bool material_commands=qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_MATERIAL_REFERENCES");
    const bool curve_draft=qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_CURVE_DRAFT_ONLY");
    const bool all_datums=all_commands||material_commands||qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_REFERENCE_DATUMS");
    std::optional<QPointF> previous_pixel;
    const std::array material_names{"extrusion","revolution","sweep2d","helical-curve","helical-sweep","loft","hole","sweep3d","holes"};
    const std::array material_actions{"extrusionAction","revolutionAction","sweep2dAction","helicalCurveAction","helicalSweepAction","loftAction","threadAction","sweep3DAction","holesAction"};
    for(int datum=material_commands?7:feature_sketch_entry?6:curve_draft?3:sketch_entry?5:all_datums?0:2;datum<(material_commands?16:feature_sketch_entry?7:curve_draft?4:sketch_entry?6:all_commands?5:3);++datum)for(int repeat=0;repeat<(curve_draft?1:2);++repeat) {
        const bool primitive_entry=datum<3||datum==6||datum==7||datum==8||datum==13;
        const bool sweep_entry=datum>=9&&datum<=12;
        const bool curve_entry=datum==3||datum==14;
        const auto expected=datum==6?document::FeatureType::Sketch:datum==0?document::FeatureType::Point:datum==1?document::FeatureType::Axis:document::FeatureType::Plane;
        const std::string name=material_commands?material_names.at(datum-7):datum==6?"feature-sketch":datum==0?"point":datum==1?"axis":datum==2?"plane":datum==3?"curve3d":datum==4?"pattern":"sketch";
        const std::string action_name=material_commands?material_actions.at(datum-7):primitive_entry?"featureShortcut"+std::to_string(datum==6?3:datum)+"Action":datum==3?"curve3DAction":datum==4?"patternAction":"sketchAction";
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
        const QPointer<QDialog> dialog_guard=dialog;
        const auto close_failed_draft=qScopeGuard([&] {
            if(dialog_guard) {
                for(auto* child:window.findChildren<QDialog*>())
                    if(child!=dialog_guard&&child->isVisible())child->reject();
                dialog_guard->reject();flush();
            }
        });
        auto* primitive=dynamic_cast<PrimitivePropertiesDialog*>(dialog);
        if(primitive_entry)check(primitive&&(material_commands||primitive->pending_value().feature.type==expected),
            "Reference timing opened a different datum feature");
        else if(curve_entry)check(dialog->findChild<QTableWidget*>("curve3DPoints"),"Reference timing did not open 3D Curve");
        else if(sweep_entry)check(dynamic_cast<SweepPlacementDialog*>(dialog),"Reference timing did not open Sweep/Loft");
        else if(datum==4)check(dialog->objectName()=="patternDialog","Reference timing did not open Pattern");
        else check(dynamic_cast<SketchPropertiesDialog*>(dialog),"Reference timing did not open Sketch");
        auto* table=dialog->findChild<QTableWidget*>(primitive_entry?"primitiveReferenceTable":curve_entry?"constructionReferenceTable":datum==4||sweep_entry?"sweepPlacementReferences":"sketchReferenceTable");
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
        if(face_entry)probes.emplace_back(view.rect().center());
        if(face_entry) {
            for(const auto offset:{QPointF(-8,0),QPointF(8,0),QPointF(0,-8),QPointF(0,8)})
                probes.push_back(QPointF(view.rect().center())+offset);
        }else for(int y=30;y<view.height();y+=45)for(int x=30;x<view.width();x+=45)probes.emplace_back(x,y);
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
            QElapsedTimer pick_timer;pick_timer.start();
            const auto offered=view.selection_candidates_at(at);
            std::cout<<"Assembly reference candidate-query ms="<<pick_timer.nsecsElapsed()/1e6
                <<" count="<<offered.size()<<std::endl;
            for(const auto& candidate:offered) {
                ++offered_kinds[static_cast<int>(candidate.kind)];
                if(candidate.kind!=(face_entry?viewer::CandidateKind::Face:viewer::CandidateKind::Vertex)||(!standalone&&candidate.instance_path.empty())||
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
                    // Analytic tags remain leaf-local while screen triangles
                    // include all occurrence frames. Independently compose the
                    // persisted Euler equations up to the active document.
                    auto path=assembly::InstancePath::decode(candidate.instance_path);
                    const auto active=assembly::InstancePath::decode(window.active_occurrence_path_for_test());
                    while(path.occurrence_ids.size()>active.occurrence_ids.size()) {
                        const auto& p=occurrence_placements.at(path.encoded());
                        const double unit=std::acos(-1.)/180.;
                        const double x=p.at("rotation_x_deg").get<double>()*unit,y=p.at("rotation_y_deg").get<double>()*unit,z=p.at("rotation_z_deg").get<double>()*unit;
                        const double cx=std::cos(x),sx=std::sin(x),cy=std::cos(y),sy=std::sin(y),cz=std::cos(z),sz=std::sin(z);
                        const auto rotate=[&](kernel::Vec3 v) {
                            return kernel::Vec3{cz*cy*v.x+(cz*sy*sx-sz*cx)*v.y+(cz*sy*cx+sz*sx)*v.z,
                                sz*cy*v.x+(sz*sy*sx+cz*cx)*v.y+(sz*sy*cx-cz*sx)*v.z,
                                -sy*v.x+cy*sx*v.y+cy*cx*v.z};
                        };
                        anchor=rotate(anchor);normal=rotate(normal);
                        anchor.x+=p.at("x_mm").get<double>();anchor.y+=p.at("y_mm").get<double>();anchor.z+=p.at("z_mm").get<double>();
                        path.occurrence_ids.pop_back();
                    }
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
            for(const auto& at:probes)
                for(const auto& candidate:view.selection_candidates_at(at))
                    if(candidate.kind==viewer::CandidateKind::Face)++raw_faces[candidate.instance_path];
            view.set_candidate_filter(filter,false);
            for(const auto& [path,count]:raw_faces)std::cerr<<"Reference timing raw face path="<<path<<" count="<<count<<'\n';
        }
        check(selected.has_value(),"No offered component point/planar face for reference timing");
        QMouseEvent move(QEvent::MouseMove,*pixel,QPointF(view.mapToGlobal(pixel->toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
        measure("hover-reference",[&]{QApplication::sendEvent(&view,&move);});
        const auto candidates=view.selection_candidates_at(*pixel);
        std::size_t cycle_count=0;double maximum_cycle_ms=0;
        for(;cycle_count<candidates.size()&&view.hovered_candidate()!=selected;++cycle_count) {
            QElapsedTimer cycle;cycle.start();mouse(&view,*pixel,Qt::RightButton);flush();
            maximum_cycle_ms=std::max(maximum_cycle_ms,cycle.nsecsElapsed()/1e6);
        }
        std::cout<<"Assembly reference cycle count="<<cycle_count<<" candidates="<<candidates.size()
            <<" maximum_ms="<<maximum_cycle_ms<<std::endl;
        check(view.hovered_candidate()==selected,"Reference cycling did not offer the selected exact point");
        std::cout<<"Reference timing click "<<name<<" x="<<pixel->x()<<" y="<<pixel->y()
            <<" key="<<selected->semantic_key<<std::endl;
        measure(all_datums?name+"-confirm-reference":"confirm-reference",[&]{mouse(&view,*pixel,Qt::LeftButton);});
        const auto placement=primitive?primitive->pending_value().placement:placement_dialog->placement_seed();
        const auto references=placement_dialog->references_without(std::numeric_limits<std::size_t>::max());
        auto local_selected=assembly::InstancePath::decode(selected->instance_path);
        const auto active_prefix=assembly::InstancePath::decode(window.active_occurrence_path_for_test());
        local_selected.occurrence_ids.erase(local_selected.occurrence_ids.begin(),
            local_selected.occurrence_ids.begin()+static_cast<std::ptrdiff_t>(active_prefix.occurrence_ids.size()));
        check(std::ranges::any_of(references,[&](const auto& reference){
            return reference.owner_id==selected->owner_id&&reference.semantic_key==selected->semantic_key&&
                reference.instance_path==local_selected.encoded();}),"Container lost the confirmed occurrence/reference identity");
        if(primitive)check(placement.reference_valid,"Confirmed datum placement is unresolved");
        if(face_entry)
            check(std::abs((placement.x-anchor.x)*normal.x+(placement.y-anchor.y)*normal.y+
                (placement.z-anchor.z)*normal.z)<1e-6,"Container Origin is outside the selected plane");
        else check(std::abs(placement.x-anchor.x)<1e-6&&std::abs(placement.y-anchor.y)<1e-6&&
            std::abs(placement.z-anchor.z)<1e-6,"Container Origin differs from the selected exact point");
        check(window.execute_console_command("documents").data==before,"Reference draft changed the document");
        if(sketch_entry&&qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_SKETCH_REFERENCE_COMMIT")) {
            const auto pending=dynamic_cast<SketchPropertiesDialog*>(dialog)->pending_value().first;
            const auto material_vertices=view.mesh().vertices;
            const auto material_triangles=view.mesh().triangles;
            const auto material_faces=view.mesh().triangle_references;
            measure("commit-referenced-sketch",[&]{dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
            check(!dialog_guard||!dialog_guard->isVisible(),"Referenced Sketch OK did not close Properties");
            const auto query=[&] {
                return window.execute_console_command(QString::fromStdString(commands::Json{
                    {"command","sketch.get"},{"arguments",{{"sketch",pending.id}}}}.dump()));
            };
            const auto saved=query();check(saved.ok,"Referenced Sketch OK did not commit");
            const auto intact=[&] {
                check(view.mesh().vertices==material_vertices&&view.mesh().triangles==material_triangles&&
                    view.mesh().triangle_references==material_faces,"Referenced Sketch changed component material or identity");
            };
            intact();
            const auto undo=window.findChild<QAction*>("undoAction"),redo=window.findChild<QAction*>("redoAction");
            check(undo&&redo,"Referenced Sketch Undo/Redo actions missing");
            measure("undo-referenced-sketch",[&]{undo->trigger();});check(!query().ok,"Undo retained referenced Sketch");intact();
            measure("redo-referenced-sketch",[&]{redo->trigger();});
            check(query().ok&&query().data==saved.data,"Redo changed referenced Sketch metadata");intact();
            std::cout<<"Referenced Sketch actual face pick, OK, Undo/Redo and unchanged material passed; fixture was not saved\n";
            return;
        }
        if(curve_draft) {
            auto* curve=dynamic_cast<ConstructionPropertiesDialog*>(dialog);
            check(curve,"Curve draft editor missing");
            const auto edit_point=[&](int row,kernel::Vec3 position) {
                auto* points=curve->findChild<QTableWidget*>("curve3DPoints");
                check(points&&points->item(row,0),"Curve point input row missing");
                points->scrollToItem(points->item(row,0));flush();
                measure("curve-open-point-"+std::to_string(row),[&] {
                    mouse(points->viewport(),points->visualItemRect(points->item(row,0)).center(),Qt::LeftButton);
                });
                ConstructionPropertiesDialog* child{};
                for(auto* candidate:window.findChildren<QDialog*>())if(candidate->isVisible())
                    if(auto* point=dynamic_cast<ConstructionPropertiesDialog*>(candidate);point&&point!=curve) {
                        check(!child,"Multiple Curve point editors visible");child=point;
                    }
                check(child,"Curve point click did not open its editor");
                int axis=0;
                for(const auto* name:{"constructionX","constructionY","constructionZ"}) {
                    auto* field=child->findChild<QDoubleSpinBox*>(name);
                    check(field&&field->isEnabled(),"Curve point coordinate unavailable");
                    const double value=axis==0?position.x:axis==1?position.y:position.z;
                    if(field->value()!=value)measure("curve-point-coordinate",[&]{field->setValue(value);});
                    ++axis;
                }
                measure("curve-confirm-point-"+std::to_string(row),[&] {
                    child->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
                });
                check(curve->isVisible(),"Point OK did not return to the private Curve");
                const auto* point=curve->curve_point(static_cast<std::size_t>(row));
                check(point&&std::hypot(point->origin.x-position.x,point->origin.y-position.y,
                    point->origin.z-position.z)<1e-8,"Curve point editor changed authored coordinates");
                check(window.execute_console_command("documents").data==before,
                    "Private Curve point OK committed the document");
            };
            edit_point(0,{0,0,0});edit_point(1,{20,10,5});edit_point(2,{40,0,0});
            const auto point_id=curve->curve_point(1)->id;
            edit_point(1,{20,15,5});edit_point(1,{20,5,5});
            check(curve->curve_point(1)->id==point_id,"Repeated Curve point edits lost identity");
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CURVE_PARENT_TANGENTS")) {
                const auto initial=curve->pending_value();
                auto* type=curve->findChild<QComboBox*>("curve3DType");
                check(type,"Curve type input missing");
                measure("curve-parent-spline",[&]{type->setCurrentIndex(type->findData(
                    static_cast<int>(document::Curve3DType::InterpolatingSpline)));});
                const auto direction=[&] {
                    auto* control=curve->findChild<QCheckBox*>("curve3DDirectionEnabled1");
                    check(control&&control->isEnabled(),"Curve parent tangent checkbox missing");return control;
                };
                measure("curve-parent-enable-tangent",[&]{direction()->click();});
                const auto equations=[&](kernel::Vec3 expected) {
                    const auto value=curve->pending_value();
                    check(value.curve_points.size()==initial.curve_points.size(),"Tangent edit changed point count");
                    for(std::size_t i=0;i<value.curve_points.size();++i)
                        check(value.curve_points[i].id==initial.curve_points[i].id&&
                            value.curve_points[i].origin==initial.curve_points[i].origin,"Tangent edit moved/replaced an authored point");
                    check(value.curve_points[1].rotation==kernel::Vec3{},"Tangent equation fixture requires an unrotated local Point");
                    const auto route=document::curve3d_route(value);
                    check(route.segments.size()==2,"Tangent edit changed segment topology");
                    for(int i=0;i<2;++i) {
                        const auto& controls=route.segments[i].bezier_control_points;
                        check(controls.size()==4,"Spline segment has no native cubic controls");
                        const auto a=i==0?controls[2]:controls[0],b=i==0?controls[3]:controls[1];
                        const auto length=std::hypot(b.x-a.x,b.y-a.y,b.z-a.z);
                        check(length>1e-10&&std::hypot((b.x-a.x)/length-expected.x,
                            (b.y-a.y)/length-expected.y,(b.z-a.z)/length-expected.z)<1e-10,
                            "Native incoming/outgoing cubic derivatives lost the chosen tangent direction");
                    }
                    check(window.execute_console_command("documents").data==before,"Private tangent edit committed the document");
                };
                equations({1,0,0});
                for(int axis:{1,2,0}) {
                    auto* choice=curve->findChild<QComboBox*>("curve3DAxis1");
                    check(choice&&choice->isEnabled(),"Curve parent axis selector missing");
                    measure("curve-parent-tangent-axis",[&]{choice->setCurrentIndex(axis);});
                    const kernel::Vec3 positive=axis==0?kernel::Vec3{1,0,0}:axis==1?kernel::Vec3{0,1,0}:kernel::Vec3{0,0,1};
                    equations(positive);
                    for(int sign:{-1,1}) {
                        auto* flip=curve->findChild<QCheckBox*>("curve3DFlip1");
                        check(flip&&flip->isEnabled(),"Curve parent tangent flip missing");
                        measure("curve-parent-tangent-flip",[&]{flip->click();});
                        equations({sign*positive.x,sign*positive.y,sign*positive.z});
                    }
                }
                measure("curve-parent-disable-tangent",[&]{direction()->click();});
                measure("curve-parent-polyline",[&]{type->setCurrentIndex(type->findData(static_cast<int>(initial.curve_type)));});
                check(!curve->curve_point(1)->curve_tangent_enabled,"Tangent disable was not retained");
            }
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CURVE_DRAFT_ORACLE")&&!standalone&&active_context!="part")
                check(view.property("curveDraftOracleComparisonCount").toULongLong()>0,"Curve reference oracle did not compare any inputs");
            const auto draft=curve->pending_value();
            check(draft.curve_points.size()==3,"Curve draft lost authored points");
            const auto curve_endpoints=[&](const auto& mesh) {
                std::array<const kernel::ViewerEdge*,2> segments{};
                for(int i=0;i<2;++i) {
                    const auto key="curve:segment:"+draft.curve_points[i].id+":"+draft.curve_points[i+1].id;
                    const auto edge=std::ranges::find_if(mesh.edges,[&](const auto& edge) {
                        return edge.reference.owner_id==draft.entity_id&&edge.reference.semantic_key==key&&edge.points.size()>1;
                    });
                    if(edge==mesh.edges.end())return false;
                    segments[i]=&*edge;
                }
                const auto distance=[](auto a,auto b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);};
                return distance(segments[0]->points.back(),segments[1]->points.front())<1e-8&&
                    std::abs(distance(segments[0]->points.front(),segments[1]->points.back())-40.)<1e-7&&
                    std::abs(distance(segments[0]->points.front(),segments[0]->points.back())-std::sqrt(450.))<1e-7&&
                    std::abs(distance(segments[1]->points.front(),segments[1]->points.back())-std::sqrt(450.))<1e-7;
            };
            check(curve_endpoints(view.transient_context_mesh())||curve_endpoints(view.mesh()),
                "Curve preview lost its exact endpoint distance");
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_CURVE_REFERENCE_COMMIT")) {
                const auto material_vertices=view.mesh().vertices;
                const auto material_triangles=view.mesh().triangles;
                const auto material_faces=view.mesh().triangle_references;
                const auto query=[&] {
                    return window.execute_console_command(QString::fromStdString(commands::Json{
                        {"command","construction.get"},{"arguments",{{"construction",draft.id}}}}.dump()));
                };
                const auto intact=[&] {
                    check(view.mesh().vertices==material_vertices&&view.mesh().triangles==material_triangles&&
                        view.mesh().triangle_references==material_faces,"Referenced Curve changed component material or identity");
                };
                measure("commit-referenced-curve",[&]{dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
                check(!dialog_guard||!dialog_guard->isVisible(),"Referenced Curve OK did not close Properties");
                const auto saved=query();check(saved.ok&&curve_endpoints(view.mesh()),"Curve OK lost native definition or exact endpoints");intact();
                const auto undo=window.findChild<QAction*>("undoAction"),redo=window.findChild<QAction*>("redoAction");
                check(undo&&redo,"Referenced Curve Undo/Redo actions missing");
                measure("undo-referenced-curve",[&]{undo->trigger();});check(!query().ok,"Undo retained referenced Curve");intact();
                measure("redo-referenced-curve",[&]{redo->trigger();});
                check(query().ok&&query().data==saved.data&&curve_endpoints(view.mesh()),"Redo changed Curve data or exact endpoints");intact();
                std::cout<<"Referenced Curve actual face pick, repeated child edits, OK, Undo/Redo and unchanged material passed; fixture was not saved\n";
                return;
            }
        }
        previous_pixel=pixel;
        measure("cancel-entered-"+name,[&]{dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();});
        check(window.execute_console_command("documents").data==before,"Reference Cancel changed the document");
        std::cout<<"Reference Cancel camera_equal="<<(view.camera_state()==camera)
            <<" triangles="<<triangles<<"/"<<view.mesh().triangles.size()
            <<" vertices="<<vertices<<"/"<<view.mesh().vertices.size()<<std::endl;
        check(view.camera_state()==camera&&view.mesh().triangles.size()==triangles&&view.mesh().vertices.size()==vertices,
            "Reference Cancel changed Assembly camera or geometry counts");
    }
    std::cout<<"Assembly reference: "<<(curve_draft?"nonempty Curve child editor, repeated coordinates, endpoint equations and one ":"two actual ")
        <<(material_commands?"Extrusion/Revolution/Sweep2D/HelicalCurve/HelicalSweep/Loft/Hole/Sweep3D/Holes":curve_draft?"Curve3D":sketch_entry?"Sketch":all_commands?"Point/Axis/Plane/Curve3D/Pattern":all_datums?"Point/Axis/Plane":"Plane")<<' '
        <<(face_entry?"face":"point")<<" picks per command and unchanged Cancels passed; fixture was not saved\n";
}
