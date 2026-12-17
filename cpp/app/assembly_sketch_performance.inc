// Included in the large-Assembly verification's anonymous namespace.
template<class RenderFrame> void verify_assembly_sketch_lifecycle(QApplication& application,
        AssemblyWorkspaceWindow& window,viewer::MeshView& view,const RenderFrame& render_frame) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    check(QDir::fromNativeSeparators(QFileInfo(qEnvironmentVariable(
        "ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE")).canonicalFilePath()).contains(
            "/build/verification/",Qt::CaseInsensitive),"Sketch timing requires a private fixture");
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();render_frame();};
    const auto measure=[&](const char* label,auto operation) {
        QThreadPool::globalInstance()->waitForDone();
        const auto calculations=kernel::body_calculation_count.load();
        const auto publications=view.base_mesh_revision(),references=view.reference_mesh_build_count();
        const auto uploads=view.property("gpuMeshUploadCount").toULongLong();
        const auto refreshes=view.property("sourceRefreshCount").toULongLong();
        const auto reference_copies=view.property("assemblyAnnotationReferenceCopyCount").toULongLong();
        const auto reference_moves=view.property("assemblyAnnotationReferenceMoveCount").toULongLong();
        std::cout<<"Assembly Sketch beginning "<<label<<std::endl;
        QElapsedTimer timer;timer.start();operation();flush();
        const auto first_frame_ms=timer.nsecsElapsed()/1e6;
        double camera_settle_ms{};
        if(std::string_view(label)=="enter-empty-sketch"||std::string_view(label)=="reenter-dimensioned-sketch"||
                std::string_view(label)=="enter-existing-sketch") {
            // Readiness includes the requested normal-view transition. Do not
            // force its time or exclude an arbitrary delay from the measurement.
            QElapsedTimer settle;settle.start();
            const auto running=[&] {
                const auto animations=view.findChildren<QVariantAnimation*>();
                return std::ranges::any_of(animations,[](const auto* animation){return animation->state()==QAbstractAnimation::Running;});
            };
            while(running()&&settle.elapsed()<5000) {
                QEventLoop loop;QTimer::singleShot(16,&loop,&QEventLoop::quit);loop.exec();
            }
            check(!running(),"Sketch lifecycle camera did not settle");
            flush();camera_settle_ms=settle.nsecsElapsed()/1e6;
        }
        std::cout<<"Assembly Sketch "<<label<<" ms="<<timer.nsecsElapsed()/1e6
            <<" first_frame_ms="<<first_frame_ms<<" camera_settle_ms="<<camera_settle_ms
            <<" publications="<<view.base_mesh_revision()-publications
            <<" uploads="<<view.property("gpuMeshUploadCount").toULongLong()-uploads
            <<" reference_builds="<<view.reference_mesh_build_count()-references
            <<" source_refreshes="<<view.property("sourceRefreshCount").toULongLong()-refreshes
            <<" reference_copies="<<view.property("assemblyAnnotationReferenceCopyCount").toULongLong()-reference_copies
            <<" reference_moves="<<view.property("assemblyAnnotationReferenceMoveCount").toULongLong()-reference_moves
            <<" OCCT="<<kernel::body_calculation_count.load()-calculations<<std::endl;
        check(kernel::body_calculation_count.load()==calculations,"Standalone Assembly Sketch calculated material");
    };
    const auto action=[&](const char* name){auto* value=window.findChild<QAction*>(name);check(value&&value->isEnabled(),"Sketch lifecycle action unavailable");value->trigger();};
    kernel::ModelEnvelope context_frame;context_frame.valid=true;
    const auto context=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_REFERENCE_CONTEXT").toStdString();
    if(!context.empty()) {
        std::map<std::string,std::size_t> faces;
        for(const auto& face:view.mesh().triangle_references)if(!face.instance_path.empty()&&face.surface&&
                face.surface->kind==kernel::SurfaceGeometry::Kind::Plane)++faces[face.instance_path];
        const auto occurrence_scope=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_PART_SCOPE");
        if(!occurrence_scope.isEmpty()) {
            check(occurrence_scope=="immediate"||occurrence_scope=="nested","Unknown Part timing scope");
            std::erase_if(faces,[&](const auto& item) {
                const auto depth=assembly::InstancePath::decode(item.first).occurrence_ids.size();
                return occurrence_scope=="immediate"?depth!=1:depth<2;
            });
        }
        check(!faces.empty(),"Sketch lifecycle has no representative source");
        auto path=assembly::InstancePath::decode(std::ranges::max_element(faces,{},[](const auto& item){return item.second;})->first);
        std::cout<<"Sketch timing active Part path="<<path.encoded()<<" scope="<<occurrence_scope.toStdString()<<std::endl;
        if(context=="standalone") {check(window.open_component_source(path.encoded()),"Cannot open standalone Sketch source");flush();}
        else {
            if(context=="assembly"){check(path.occurrence_ids.size()>1,"Sketch fixture has no nested Assembly");path.occurrence_ids.pop_back();}
            else check(context=="part","Unknown Sketch lifecycle context");
            const auto hierarchy=window.execute_console_command(QString::fromStdString(commands::Json{
                {"command","component.list"},{"arguments",{{"recursive",true},{"limit",10000}}}}.dump()));
            check(hierarchy.ok,"Cannot read Sketch occurrence frames");
            std::map<std::string,commands::Json> placements;
            for(const auto& row:hierarchy.data.at("items"))placements.emplace(row.at("instance_path").template get<std::string>(),row.at("placement"));
            auto parent=path;
            while(!parent.occurrence_ids.empty()) {
                const auto& p=placements.at(parent.encoded());const double unit=std::acos(-1.)/180.;
                const double x=p.at("rotation_x_deg").template get<double>()*unit,y=p.at("rotation_y_deg").template get<double>()*unit,z=p.at("rotation_z_deg").template get<double>()*unit;
                const auto rotate=[&](kernel::Vec3 v) {
                    v={v.x,std::cos(x)*v.y-std::sin(x)*v.z,std::sin(x)*v.y+std::cos(x)*v.z};
                    v={std::cos(y)*v.x+std::sin(y)*v.z,v.y,-std::sin(y)*v.x+std::cos(y)*v.z};
                    return kernel::Vec3{std::cos(z)*v.x-std::sin(z)*v.y,std::sin(z)*v.x+std::cos(z)*v.y,v.z};
                };
                context_frame.origin=rotate(context_frame.origin);
                context_frame.origin.x+=p.at("x_mm").template get<double>();context_frame.origin.y+=p.at("y_mm").template get<double>();context_frame.origin.z+=p.at("z_mm").template get<double>();
                for(auto& axis:context_frame.axes)axis=rotate(axis);
                parent.occurrence_ids.pop_back();
            }
            measure("activate-context",[&]{check(window.activate_occurrence_for_test(path.encoded()),"Cannot activate Sketch lifecycle context");});
        }
    }
    const auto instance_path=window.active_occurrence_path_for_test();
    if(context=="part"||context=="standalone") {
        const auto bodies=window.execute_console_command("body.list");
        check(bodies.ok,"Cannot verify the Sketch fixture Body frame");
        const auto& active=bodies.data.at("active_body");
        const auto& rows=bodies.data.at("items");
        const auto body=std::ranges::find_if(rows,[&](const auto& value){return value.at("body")==active;});
        check(body!=rows.end(),"Sketch fixture has no active Body");
        for(const auto* key:{"x","y","z","rotation_x","rotation_y","rotation_z"})
            check(std::abs(body->at("placement").at(key).template get<double>())<1e-12,
                "Sketch screen oracle requires this fixture's identity Body placement");
    }
    auto* filter_combo=window.findChild<QComboBox*>("selectionFilterCombo");
    check(filter_combo,"Sketch filter control missing");
    const int initial_filter=filter_combo->currentIndex();
    filter_combo->setCurrentIndex(static_cast<int>(viewer::SelectionFilter::Faces));flush();
    const auto before=window.execute_console_command("documents").data;
    const bool assembly_material=context!="standalone";
    const auto material_vertices=assembly_material?view.mesh().vertices:std::vector<kernel::Vec3>{};
    const auto material_triangles=assembly_material?view.mesh().triangles:std::vector<std::uint32_t>{};
    const auto material_faces=assembly_material?view.mesh().triangle_references:std::vector<kernel::FaceReference>{};
    measure("open-properties",[&]{action("sketchAction");});
    SketchPropertiesDialog* dialog{};
    for(auto* candidate:window.findChildren<QDialog*>())if(candidate->isVisible())
        if(auto* sketch=dynamic_cast<SketchPropertiesDialog*>(candidate)){check(!dialog,"Multiple Sketch dialogs");dialog=sketch;}
    check(dialog,"Sketch Properties did not open");
    auto* open=dialog->findChild<QPushButton*>("sketchOpenButton");check(open,"Sketch entry button missing");
    measure("enter-empty-sketch",[&]{open->click();});
    // Entry has settled naturally. Later picking uses the authored point,
    // never the old click pixel.
    measure("start-rectangle",[&]{action("sketchRectangleAction");});
    const auto click=[&](QPointF pixel) {
        for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,pixel,QPointF(view.mapToGlobal(pixel.toPoint())),Qt::LeftButton,
                type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(&view,&event);application.processEvents();
        }
    };
    const auto center=QPointF(view.rect().center());
    measure("rectangle-first-click",[&]{click(center+QPointF(-90,-70));});
    measure("rectangle-second-click",[&]{click(center+QPointF(90,70));});
    const auto editor_camera=view.camera_state();
    measure("rectangle-selection-tool",[&]{action("viewSelectionAction");});
    const auto* active=window.active_sketch_for_test();
    check(active&&!active->segments.empty(),"Rectangle draft unavailable");
    const auto corner_id=active->segments.front().first_point_id;
    const auto screen=[&](const sketcher::Sketch& sketch,const std::string& point_id) {
        const auto* point=sketch.find_point(point_id);check(point,"Native screen point missing");
        const auto local=[&](QPointF pixel) {
            const auto ray=view.ray_at(pixel);check(ray.has_value(),"Native point screen ray missing");
            const auto origin=context_frame.local(ray->first);
            const auto end=context_frame.local(kernel::dimension_add(ray->first,ray->second));
            const auto hit=sketch.intersect_ray(origin,kernel::dimension_sub(end,origin));check(hit.has_value(),"Native point screen plane missing");return *hit;
        };
        const auto a=local({0,0}),b=local({100,0}),c=local({0,100});
        const double ux=(b[0]-a[0])/100,uy=(b[1]-a[1])/100,vx=(c[0]-a[0])/100,vy=(c[1]-a[1])/100,det=ux*vy-uy*vx;
        check(std::abs(det)>1e-16,"Native point screen basis singular");
        return QPointF(((point->x-a[0])*vy-(point->y-a[1])*vx)/det,(ux*(point->y-a[1])-uy*(point->x-a[0]))/det);
    };
    auto corner_pixel=screen(*active,corner_id);
    const auto offers=view.selection_candidates_at(corner_pixel);
    for(const auto& offer:offers)std::cout<<"Rectangle corner candidate kind="<<static_cast<int>(offer.kind)<<" semantic="<<offer.semantic_key<<std::endl;
    check(!offers.empty()&&offers.front().kind==viewer::CandidateKind::SketchPoint,
        "Rectangle corner is not available to the actual Sketch picker");
    const auto corner_identity=offers.front();
    check(corner_identity.instance_path==instance_path,"Native Sketch picker lost its exact active occurrence");
    const auto filter_revision=view.base_mesh_revision();
    const auto filter_sketch=active->serialized();
    for(int filter=0;filter<filter_combo->count();++filter) {
        filter_combo->setCurrentIndex(filter);flush();
        const auto offered=view.selection_candidates_at(corner_pixel);
        check(!offered.empty()&&offered.front()==corner_identity,"Model filter disabled native Sketch point picking");
        check(view.base_mesh_revision()==filter_revision&&window.active_sketch_for_test()->serialized()==filter_sketch,
            "Changing the inactive model filter republished or changed the Sketch");
    }
    filter_combo->setCurrentIndex(static_cast<int>(viewer::SelectionFilter::Faces));flush();
    const auto corner=[&] {
        const auto point=std::ranges::find_if(view.mesh().points,[&](const auto& value) {
            return value.reference.owner_id==corner_identity.owner_id&&value.reference.semantic_key==corner_identity.semantic_key&&value.reference.instance_path==instance_path;
        });
        check(point!=view.mesh().points.end(),"Dragged native point lost its identity");return point->position;
    };
    const auto distance=[](kernel::Vec3 a,kernel::Vec3 b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);};
    const auto gesture=[&](QPointF position,QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons) {
        QMouseEvent event(type,position,QPointF(view.mapToGlobal(position.toPoint())),button,buttons,Qt::NoModifier);
        QApplication::sendEvent(&view,&event);application.processEvents();
    };
    for(int repeat=0;repeat<2;++repeat) {
        const auto original=corner();const auto next_pixel=corner_pixel+QPointF(-20,-14);
        measure("drag-native-rectangle-corner",[&] {
            gesture(corner_pixel,QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
            gesture(corner_pixel,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
            gesture(next_pixel,QEvent::MouseMove,Qt::NoButton,Qt::LeftButton);
            gesture(next_pixel,QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
        });
        const auto moved=corner();check(distance(original,moved)>1e-6,"Permitted rectangle corner drag did not move");
        measure("undo-private-drag",[&]{action("undoAction");});
        check(distance(corner(),original)<1e-8,"Private Sketch drag Undo changed the original point");
        measure("redo-private-drag",[&]{action("redoAction");});
        check(distance(corner(),moved)<1e-8,"Private Sketch drag Redo changed the moved point");
        corner_pixel=screen(*window.active_sketch_for_test(),corner_id);
    }
    action("sketchExternalReferenceAction");flush();
    for(const auto& candidate:view.selection_candidates_at(corner_pixel))
        check(candidate.kind==viewer::CandidateKind::Face,"Sketch reference entry ignored the explicit Faces filter");
    action("sketchExternalReferenceAction");flush();
    check(std::ranges::any_of(view.selection_candidates_at(corner_pixel),[&](const auto& candidate){
        return candidate.kind==corner_identity.kind&&candidate.owner_id==corner_identity.owner_id&&
            candidate.semantic_key==corner_identity.semantic_key&&candidate.instance_path==corner_identity.instance_path;}),
        "Leaving reference entry did not restore independent Sketch picking");
    measure("return-to-properties",[&]{action("finishSketchAction");});
    check(dialog->isVisible(),"Sketch did not return to Properties");
    std::string dimension_id;double original_length{};
    check(dialog->mutate_sketch(dialog->pending_value().first.id,[&](auto& sketch) {
        auto dimension=sketch.create_segment_dimension(sketch.segments.front().id);
        dimension.locked=false;dimension_id=dimension.id;original_length=dimension.value;
        sketch.apply_dimension(dimension);
        const auto* point=sketch.find_point(sketch.segments.front().first_point_id);
        check(sketch.set_dimension_placement(dimension.id,point->x,point->y-original_length*.3),"Cannot place rectangle dimension");
    }),"Cannot add rectangle dimension to private draft");
    measure("reenter-dimensioned-sketch",[&]{open->click();});
    action("viewSelectionAction");flush();
    for(const double factor:{1.1,.9}) {
        const auto* draft=window.active_sketch_for_test();check(draft,"Dimensioned private Sketch unavailable");
        viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;
        candidate.owner_id=draft->id;candidate.semantic_key="dimension:"+dimension_id;
        candidate.instance_path=instance_path;
        const auto shown=std::ranges::find(view.mesh().dimensions,candidate.semantic_key,[](const auto& dimension){return dimension.reference.semantic_key;});
        check(shown!=view.mesh().dimensions.end(),"Rectangle dimension missing from View");
        candidate.geometry_index=std::size_t(shown-view.mesh().dimensions.begin());
        const auto pixel=view.candidate_dimension_label_position(candidate);check(pixel.has_value(),"Rectangle dimension label unavailable");
        measure("open-native-dimension-editor",[&] {
            gesture(*pixel,QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
            gesture(*pixel,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
            gesture(*pixel,QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
            gesture(*pixel,QEvent::MouseButtonDblClick,Qt::LeftButton,Qt::LeftButton);
            gesture(*pixel,QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
        });
        auto* editor=view.findChild<QLineEdit*>("inlineDimensionValueEdit");check(editor&&editor->isVisible(),"Rectangle inline dimension editor missing");
        const auto old=window.active_sketch_for_test()->serialized();
        const double value=original_length*factor;
        measure("edit-native-driving-dimension",[&] {
            editor->setText(QString::number(value,'g',17));
            QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(editor,&enter);
        });
        draft=window.active_sketch_for_test();
        const auto& segment=draft->segments.front();const auto* a=draft->find_point(segment.first_point_id);const auto* b=draft->find_point(segment.second_point_id);
        check(a&&b&&std::abs(std::hypot(a->x-b->x,a->y-b->y)-value)<1e-7*std::max(1.,value),"Driving dimension equation failed after GUI edit");
        const auto edited=draft->serialized();
        measure("undo-private-dimension",[&]{action("undoAction");});
        check(window.active_sketch_for_test()->serialized()==old,"Dimension Undo changed private Sketch identity");
        measure("redo-private-dimension",[&]{action("redoAction");});
        check(window.active_sketch_for_test()->serialized()==edited,"Dimension Redo changed private Sketch identity");
    }
    measure("return-dimensioned-sketch",[&]{action("finishSketchAction");});
    const auto pending=dialog->pending_value().first;
    check(pending.segments.size()==4,"Rectangle did not create four authored segments");
    for(const auto& segment:pending.segments) {
        const auto* a=pending.find_point(segment.first_point_id);const auto* b=pending.find_point(segment.second_point_id);
        check(a&&b&&((std::abs(a->x-b->x)<1e-8) != (std::abs(a->y-b->y)<1e-8)),"Rectangle support equations changed");
    }
    check(window.execute_console_command("documents").data==before,"Draft Sketch changed the document before OK");
    measure("confirm-feature",[&]{dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
    check(window.execute_console_command("documents").data!=before,"Sketch OK did not commit its definition");
    if(assembly_material)check(view.mesh().vertices==material_vertices&&view.mesh().triangles==material_triangles&&
        view.mesh().triangle_references==material_faces,"Reference-only Sketch changed current Assembly material or face identities");
    if(context.empty()) {
        measure("undo-committed-sketch",[&]{action("undoAction");});
        check(std::ranges::none_of(view.mesh().edges,[&](const auto& edge){return edge.reference.owner_id==pending.id;}),
            "Document Undo retained the committed Sketch layer");
        check(std::ranges::none_of(view.mesh().original_references.axes,[&](const auto& axis){return axis.reference.owner_id==pending.owner_container_id+":origin";}),
            "Document Undo retained the committed Sketch Origin references");
        measure("redo-committed-sketch",[&]{action("redoAction");});
        check(std::ranges::any_of(view.mesh().edges,[&](const auto& edge){return edge.reference.owner_id==pending.id;}),
            "Document Redo lost the committed Sketch layer");
        check(view.mesh().vertices==material_vertices&&view.mesh().triangles==material_triangles&&
            view.mesh().triangle_references==material_faces,"Sketch Undo/Redo changed Assembly material");
    }
    filter_combo->setCurrentIndex(initial_filter);flush();
    view.set_camera_state(editor_camera);flush();
    const auto dot=[](kernel::Vec3 a,kernel::Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
    const auto sub=[](kernel::Vec3 a,kernel::Vec3 b){return kernel::Vec3{a.x-b.x,a.y-b.y,a.z-b.z};};
    const auto normal=kernel::dimension_sub(context_frame.world(pending.normal()),context_frame.origin);
    const auto& segment=pending.segments.front();
    const auto* a=pending.find_point(segment.first_point_id);const auto* b=pending.find_point(segment.second_point_id);
    const auto world=context_frame.world(pending.world_point((a->x+b->x)*.5,(a->y+b->y)*.5));
    const auto plane_point=[&](QPointF pixel) {
        const auto ray=view.ray_at(pixel);check(ray.has_value(),"Saved Sketch camera ray missing");
        const auto& [origin,direction]=*ray;
        const auto divisor=dot(direction,normal);check(std::abs(divisor)>1e-8,"Saved Sketch camera is edge on");
        const auto t=dot(sub(world,origin),normal)/divisor;
        return kernel::Vec3{origin.x+t*direction.x,origin.y+t*direction.y,origin.z+t*direction.z};
    };
    const auto origin=plane_point({0,0});const auto x=sub(plane_point({1,0}),origin),y=sub(plane_point({0,1}),origin);
    const auto d=sub(world,origin);const auto xx=dot(x,x),xy=dot(x,y),yy=dot(y,y),dx=dot(d,x),dy=dot(d,y);
    const auto det=xx*yy-xy*xy;check(std::abs(det)>1e-16,"Saved Sketch screen basis is singular");
    const QPointF pixel((dx*yy-dy*xy)/det,(dy*xx-dx*xy)/det);
    std::vector<viewer::ViewerCandidate> candidates;
    measure("query-completed-sketch",[&]{candidates=view.selection_candidates_at(pixel);});
    check(std::ranges::any_of(candidates,[&](const auto& candidate) {
        return candidate.kind==viewer::CandidateKind::Container&&candidate.owner_id==pending.owner_container_id;
    }),"Completed Assembly Sketch is excluded from ordinary View selection");
    const auto committed=window.execute_console_command("documents").data;
    measure("hover-completed-sketch",[&]{gesture(pixel,QEvent::MouseMove,Qt::NoButton,Qt::NoButton);});
    // Ordinary selection offers the whole before its details. A Sketch may
    // overlap its Body or Origin; exercise the shared user-visible cycle.
    const auto sketch_offered=[&] {
        const auto offered=view.hovered_candidate();
        return offered&&offered->kind==viewer::CandidateKind::Container&&
            offered->owner_id==pending.owner_container_id&&offered->instance_path==instance_path;
    };
    for(std::size_t cycle=0;cycle<candidates.size()&&!sketch_offered();++cycle)
        measure("cycle-completed-sketch",[&] {
            gesture(pixel,QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);
            gesture(pixel,QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);
        });
    check(sketch_offered(),"Ordinary candidate cycle did not offer the exact Sketch occurrence");
    measure("select-completed-sketch",[&]{click(pixel);});
    const auto selected=view.confirmed_candidate();
    if(!selected||selected->owner_id!=pending.owner_container_id) {
        std::cerr<<"Sketch expected owner="<<pending.owner_container_id<<" path="<<instance_path<<'\n';
        if(selected)std::cerr<<"Sketch actual selection kind="<<static_cast<int>(selected->kind)<<" owner="<<selected->owner_id<<" path="<<selected->instance_path<<'\n';
        for(std::size_t i=0;i<std::min<std::size_t>(candidates.size(),8);++i)
            std::cerr<<"Sketch offered kind="<<static_cast<int>(candidates[i].kind)<<" owner="<<candidates[i].owner_id<<" path="<<candidates[i].instance_path<<'\n';
    }
    check(selected&&selected->owner_id==pending.owner_container_id&&selected->instance_path==instance_path,
        "Actual View click did not select the exact Sketch occurrence");
    auto* tree=window.findChild<QTreeWidget*>("documentTree");
    check(tree&&tree->currentItem()&&tree->currentItem()->data(0,Qt::UserRole).toString().toStdString()==pending.owner_container_id,
        "Assembly Sketch View selection did not synchronize the owning Tree row");
    check(window.execute_console_command("documents").data==committed,"Sketch selection changed the document");
    const auto has_dimension=[&] {
        const auto owned=[&](const auto& dimension) {
            return dimension.reference.owner_id==pending.id&&dimension.reference.semantic_key=="dimension:"+dimension_id;
        };
        if(std::ranges::any_of(view.mesh().dimensions,owned))return true;
        viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;
        candidate.geometry_index=view.mesh().dimensions.size();
        const auto transient=view.dimension_source(candidate);return transient&&owned(*transient);
    };
    check(!has_dimension(),"Single Sketch click exposed parameter dimensions");
    measure("inspect-completed-sketch",[&] {
        gesture(pixel,QEvent::MouseButtonDblClick,Qt::LeftButton,Qt::LeftButton);
        gesture(pixel,QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
    });
    check(has_dimension(),"Assembly Sketch double click did not expose native dimensions");
    check(tree->currentItem()&&tree->currentItem()->data(0,Qt::UserRole).toString().toStdString()==pending.owner_container_id,
        "Sketch inspection lost the owning Tree selection");
    check(window.execute_console_command("documents").data==committed,"Sketch inspection changed the document");
    measure("finish-sketch-inspection",[&] {
        gesture(pixel,QEvent::MouseButtonPress,Qt::MiddleButton,Qt::MiddleButton);
        gesture(pixel,QEvent::MouseButtonRelease,Qt::MiddleButton,Qt::NoButton);
    });
    check(!has_dimension(),"Finishing Sketch inspection retained dimensions");
    check(window.execute_console_command("documents").data==committed,"Finishing inspection changed the document");
    const auto offer_sketch_again=[&] {
        gesture(pixel,QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
        const auto offered=view.selection_candidates_at(pixel);
        for(std::size_t cycle=0;cycle<offered.size()&&!sketch_offered();++cycle) {
            gesture(pixel,QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);
            gesture(pixel,QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);
        }
        check(sketch_offered(),"Refreshed ordinary selection cannot offer the Sketch again");
    };
    measure("offer-sketch-before-command",offer_sketch_again);
    measure("reinspect-before-command",[&] {
        gesture(pixel,QEvent::MouseButtonDblClick,Qt::LeftButton,Qt::LeftButton);
        gesture(pixel,QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
    });
    check(has_dimension(),"Sketch cannot be reinspected");
    measure("open-sketch-after-inspection",[&]{action("sketchAction");});
    SketchPropertiesDialog* next_dialog{};
    for(auto* candidate:window.findChildren<QDialog*>())if(candidate->isVisible())
        if(auto* sketch=dynamic_cast<SketchPropertiesDialog*>(candidate))next_dialog=sketch;
    check(next_dialog,"Cannot open Sketch after inspection");
    measure("cancel-sketch-after-inspection",[&]{next_dialog->reject();});
    check(!has_dimension(),"Command retained the old Sketch inspector");
    check(window.execute_console_command("documents").data==committed,"Cancelled Sketch after inspection changed the document");
    auto* tabs=window.findChild<QTabBar*>("documentTabs");check(tabs,"Sketch inspection test has no document tabs");
    const auto assembly_tab=tabs->tabData(tabs->currentIndex()).toString();
    measure("offer-sketch-before-tab",offer_sketch_again);
    measure("reinspect-before-tab",[&] {
        gesture(pixel,QEvent::MouseButtonDblClick,Qt::LeftButton,Qt::LeftButton);
        gesture(pixel,QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
    });
    check(has_dimension(),"Sketch cannot be inspected before tab switch");
    const auto temporary_path=QFileInfo(qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE")).absolutePath()+
        "/inspection-"+QString::fromStdString(kernel::make_stable_id())+".prtz";
    auto temporary=document::PartDocument::create_default();temporary.save(std::filesystem::path(temporary_path.toStdString()));
    check(window.open_document_path(temporary_path),"Cannot open private tab inspection fixture");flush();
    check(!has_dimension(),"Sketch inspector leaked into another Part tab");
    measure("return-tab-after-inspection",[&] {
        int index=-1;for(int i=0;i<tabs->count();++i)if(tabs->tabData(i).toString()==assembly_tab)index=i;
        check(index>=0,"Assembly inspection tab disappeared");tabs->setCurrentIndex(index);
    });
    check(!has_dimension(),"Retained Assembly tab restored orphaned Sketch dimensions");
    const auto after_tabs=window.execute_console_command("documents").data;
    for(auto row:committed) {
        const auto restored=std::ranges::find_if(after_tabs,[&](const auto& value){return value.at("id")==row.at("id");});
        check(restored!=after_tabs.end(),"Inspection tab transition lost an open document");
        auto current=*restored;
        // Selecting a document tab activates its root by the existing UI
        // contract. Compare document state independently of those two flags.
        row.erase("active");row.erase("displayed");current.erase("active");current.erase("displayed");
        if(current!=row)std::cerr<<"Inspection tab document difference: "<<commands::Json::diff(row,current)<<'\n';
        check(current==row,"Inspection tab transition changed document content or revision");
    }
    // Exercise the user's existing-feature path separately from creation and
    // Sketcher. Inspecting a dimension must write back to its owning Assembly.
    if(!instance_path.empty()) {
        check(window.activate_occurrence_for_test(instance_path),"Cannot restore inline dimension context");flush();
    }
    const auto existing_properties=[&] {
        QTreeWidgetItem* row{};
        for(QTreeWidgetItemIterator it(tree);*it;++it)
            if((*it)->data(0,Qt::UserRole).toString().toStdString()==pending.owner_container_id&&
                    (*it)->data(0,Qt::UserRole+1).toString().toStdString()==instance_path){row=*it;break;}
        check(row,"Existing Sketch Tree row missing");
        window.show_tree_item_properties(row);
    };
    const auto visible_properties=[&] {
        SketchPropertiesDialog* result{};
        for(auto* candidate:window.findChildren<QDialog*>())if(candidate->isVisible())
            if(auto* sketch=dynamic_cast<SketchPropertiesDialog*>(candidate))result=sketch;
        check(result,"Existing Sketch Properties did not open");return result;
    };
    const auto dimension_candidate=[&] {
        viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;
        candidate.owner_id=pending.id;candidate.semantic_key="dimension:"+dimension_id;candidate.instance_path=instance_path;
        for(std::size_t i=0;i<view.mesh().dimensions.size()+100;++i) {
            candidate.geometry_index=i;const auto dimension=view.dimension_source(candidate);
            if(dimension&&dimension->reference.owner_id==pending.id&&dimension->reference.semantic_key==candidate.semantic_key&&
                    dimension->reference.instance_path==instance_path)return candidate;
        }
        throw std::runtime_error("Existing Sketch inspection dimension disappeared");
    };
    for(const double factor:{1.2,.8}) {
        measure("inspect-existing-sketch",[&]{window.show_parameter_dimensions(pending.owner_container_id);});
        const auto candidate=dimension_candidate();const auto previous=*view.dimension_source(candidate);
        const auto pixel=view.candidate_dimension_label_position(candidate);check(pixel.has_value(),"Existing dimension label missing");
        measure("open-existing-inline-dimension",[&] {
            gesture(*pixel,QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
            gesture(*pixel,QEvent::MouseButtonDblClick,Qt::LeftButton,Qt::LeftButton);
            gesture(*pixel,QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
        });
        auto* editor=view.findChild<QLineEdit*>("inlineDimensionValueEdit");check(editor&&editor->isVisible(),"Existing dimension editor missing");
        const auto value=original_length*factor;
        measure("confirm-existing-inline-dimension",[&] {
            editor->setText(QString::number(value,'g',17));
            QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(editor,&enter);
        });
        const auto assert_value=[&](double expected) {
            window.show_parameter_dimensions(pending.owner_container_id);flush();
            const auto dimension=view.dimension_source(dimension_candidate());
            check(dimension&&std::abs(dimension->value-expected)<1e-7*std::max(1.,expected),"Inline dimension label retained the old value");
            check(std::abs(distance(dimension->witness_first,dimension->witness_second)-expected)<1e-7*std::max(1.,expected),
                "Inline dimension witness equation failed");
            const auto edge=std::ranges::find_if(view.mesh().edges,[&](const auto& item) {
                return item.reference.owner_id==pending.id&&item.reference.semantic_key=="segment:"+pending.segments.front().id&&
                    item.reference.instance_path==instance_path;
            });
            check(edge!=view.mesh().edges.end()&&edge->points.size()>=2&&
                std::abs(distance(edge->points.front(),edge->points.back())-expected)<1e-7*std::max(1.,expected),
                "Inline dimension did not update the actual native segment");
        };
        assert_value(value);
        measure("undo-existing-inline-dimension",[&]{action("undoAction");});assert_value(previous.value);
        measure("redo-existing-inline-dimension",[&]{action("redoAction");});assert_value(value);
        const auto unchanged=window.execute_console_command("documents").data;
        measure("open-existing-properties",existing_properties);
        auto* existing=visible_properties();const auto draft=existing->pending_value().first;
        check(draft.id==pending.id&&draft.segments==pending.segments,"Inline edit changed native Sketch/segment identity");
        if(factor==1.2) {
            check(existing->mutate_sketch(pending.id,[&](auto& sketch) {
                auto dimension=*std::ranges::find(sketch.dimensions,dimension_id,&sketcher::SketchDimension::id);
                dimension.locked=true;sketch.apply_dimension(dimension);
            }),"Cannot lock the existing rectangle dimension for constrained dragging");
            auto* enter=existing->template findChild<QPushButton*>("sketchOpenButton");check(enter,"Existing Sketch entry button missing");
            measure("enter-existing-sketch",[&]{enter->click();});
            action("viewSelectionAction");flush();
            for(int repeat=0;repeat<2;++repeat) {
                const auto* sketch=window.active_sketch_for_test();check(sketch,"Existing Sketch editor missing");
                const auto first=*sketch->find_point(corner_id);
                const auto from=screen(*sketch,corner_id),to=from+QPointF(-18,-12);
                measure("drag-existing-sketch-corner",[&] {
                    gesture(from,QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
                    gesture(from,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
                    gesture(to,QEvent::MouseMove,Qt::NoButton,Qt::LeftButton);
                    gesture(to,QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
                });
                const auto moved=*window.active_sketch_for_test()->find_point(corner_id);
                check(std::hypot(moved.x-first.x,moved.y-first.y)>1e-6,"Existing Sketch permitted drag did not move");
                const auto equations=[&] {
                    const auto* current=window.active_sketch_for_test();
                    for(const auto& segment:current->segments) {
                        const auto* a=current->find_point(segment.first_point_id);const auto* b=current->find_point(segment.second_point_id);
                        check(a&&b&&((std::abs(a->x-b->x)<1e-8)!=(std::abs(a->y-b->y)<1e-8)),"Existing rectangle lost an axis constraint");
                    }
                    const auto& segment=current->segments.front();
                    const auto* a=current->find_point(segment.first_point_id);const auto* b=current->find_point(segment.second_point_id);
                    check(std::abs(std::hypot(a->x-b->x,a->y-b->y)-value)<1e-7*std::max(1.,value),"Existing rectangle drag changed its driving dimension");
                };
                equations();measure("undo-existing-private-drag",[&]{action("undoAction");});equations();
                const auto undone=*window.active_sketch_for_test()->find_point(corner_id);
                check(std::hypot(undone.x-first.x,undone.y-first.y)<1e-8,"Existing private drag Undo changed the point");
                measure("redo-existing-private-drag",[&]{action("redoAction");});equations();
                const auto redone=*window.active_sketch_for_test()->find_point(corner_id);
                check(std::hypot(redone.x-moved.x,redone.y-moved.y)<1e-8,"Existing private drag Redo changed the point");
            }
            measure("return-existing-sketch",[&]{action("finishSketchAction");});
            check(existing->isVisible()&&window.execute_console_command("documents").data==unchanged,
                "Existing private Sketch editing committed before Properties OK");
        }
        measure("cancel-existing-properties",[&]{existing->reject();});
        check(window.execute_console_command("documents").data==unchanged,"Existing Properties Cancel changed document revision");
        measure("reopen-existing-properties",existing_properties);existing=visible_properties();
        measure("unchanged-existing-properties-ok",[&]{existing->template findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
        check(window.execute_console_command("documents").data==unchanged,"Unchanged existing Properties OK created a transaction");
    }
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_SKETCH_PREEXISTING_BASELINE")) {
        check(context=="part"||context=="assembly","Preexisting Sketch baseline requires an active occurrence fixture");
        check(window.activate_occurrence_for_test(instance_path),"Cannot prepare the preexisting Sketch fixture");flush();
        std::set<std::string> datums;
        if(context=="assembly")for(const auto* kind:{"point","axis"}) {
            const auto result=window.execute_console_command(QString::fromStdString(commands::Json{
                {"command","construction.create"},{"arguments",{{"kind",kind},{"name",std::string("Activation fixture ")+kind},
                    {"values",{{"x",17},{"y",-23},{"z",41}}}}}}.dump()));
            check(result.ok,"Cannot prepare preexisting Assembly datums");
            // Picking publishes the authored geometric entity, separately
            // from the history/construction row identity.
            datums.insert(result.data.at("entity").template get<std::string>());flush();
        }
        // Force a new complete publication, then return to the ordinary root
        // path. Its material base now contains the existing native Part Sketch
        // just as a newly loaded Assembly does; this is setup, not latency.
        view.set_mesh(view.mesh(),false);flush();
        window.deactivate_active_occurrence_for_test();flush();
        check(window.active_occurrence_path_for_test().empty(),"Preexisting Sketch fixture did not return to its root");
        const auto datum_counts=[&] {
            std::map<std::tuple<std::string,std::string,int>,std::size_t> counts;
            const auto collect=[&](const auto& items,int kind) {
                for(const auto& item:items)if(item.reference.instance_path==instance_path&&datums.contains(item.reference.owner_id))
                    ++counts[{item.reference.owner_id,item.reference.semantic_key,kind}];
            };
            collect(view.mesh().points,0);collect(view.mesh().axes,1);collect(view.mesh().edges,2);
            collect(view.mesh().original_references.points,3);collect(view.mesh().original_references.axes,4);
            collect(view.mesh().original_references.edges,5);return counts;
        };
        const auto expected_datums=datum_counts();
        check(datums.empty()||expected_datums.size()>=datums.size(),"Preexisting Assembly datum display/reference fixture is empty");
        measure("activate-preexisting-sketch",[&] {
            check(window.activate_occurrence_for_test(instance_path),"Cannot activate the occurrence with preexisting annotations");
        });
        check(datum_counts()==expected_datums,"Activation duplicated or dropped preexisting Assembly datums/references");
        std::map<std::string,std::size_t> segments;
        for(const auto& edge:view.mesh().edges)if(edge.reference.owner_id==pending.id&&
                edge.reference.instance_path==instance_path&&edge.reference.semantic_key.starts_with("segment:"))
            ++segments[edge.reference.semantic_key];
        check(segments.size()==pending.segments.size()&&std::ranges::all_of(segments,[](const auto& entry){return entry.second==1;}),
            "Activating a preexisting Sketch duplicated or dropped its native strokes");
        std::cout<<"Preexisting Sketch: one display stroke per native segment, unchanged datum/reference counts after actual activation passed"<<std::endl;
    }
    if(context.empty()||context=="assembly") {
        const auto definition=[&] {
            const auto result=window.execute_console_command(QString::fromStdString(commands::Json{
                {"command","sketch.entities"},{"arguments",{{"sketch",pending.id}}}}.dump()));
            return result;
        };
        const auto before_delete=definition();check(before_delete.ok,"Sketch missing before deletion");
        const auto present=[&] {
            return std::ranges::any_of(view.mesh().edges,[&](const auto& edge) {
                return edge.reference.owner_id==pending.id&&edge.reference.instance_path==instance_path;
            });
        };
        check(present(),"Deletion fixture has no visible native Sketch wire");
        measure("delete-existing-sketch",[&] {
            QTimer::singleShot(0,&window,[] {
                if(auto* confirm=qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
                    if(auto* yes=confirm->button(QMessageBox::Yes))yes->click();
            });
            window.delete_part_object_for_test(pending.owner_container_id,"assembly-sketch-container");
        });
        check(!definition().ok&&!present(),"Deleted Sketch still exists in document or View");
        check(view.mesh().vertices==material_vertices&&view.mesh().triangles==material_triangles,"Sketch deletion changed component material");
        measure("undo-delete-existing-sketch",[&]{action("undoAction");});
        check(definition().ok&&definition().data==before_delete.data&&present(),"Sketch deletion Undo lost native identities or display");
        measure("redo-delete-existing-sketch",[&]{action("redoAction");});
        check(!definition().ok&&!present(),"Sketch deletion Redo failed");
        measure("restore-deleted-sketch",[&]{action("undoAction");});
        check(definition().ok&&definition().data==before_delete.data&&present(),"Final Sketch restoration failed");
    }
    std::cout<<"Assembly Sketch: unreferenced four-segment draft, native rectangle equations and OK passed; private fixture not saved"<<std::endl;
}
