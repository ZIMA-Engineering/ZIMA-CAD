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
        std::cout<<"Assembly Sketch beginning "<<label<<std::endl;
        QElapsedTimer timer;timer.start();operation();flush();
        std::cout<<"Assembly Sketch "<<label<<" ms="<<timer.nsecsElapsed()/1e6
            <<" publications="<<view.base_mesh_revision()-publications
            <<" uploads="<<view.property("gpuMeshUploadCount").toULongLong()-uploads
            <<" reference_builds="<<view.reference_mesh_build_count()-references
            <<" source_refreshes="<<view.property("sourceRefreshCount").toULongLong()-refreshes
            <<" OCCT="<<kernel::body_calculation_count.load()-calculations<<std::endl;
        check(kernel::body_calculation_count.load()==calculations,"Standalone Assembly Sketch calculated material");
    };
    const auto action=[&](const char* name){auto* value=window.findChild<QAction*>(name);check(value&&value->isEnabled(),"Sketch lifecycle action unavailable");value->trigger();};
    const auto before=window.execute_console_command("documents").data;
    measure("open-properties",[&]{action("sketchAction");});
    SketchPropertiesDialog* dialog{};
    for(auto* candidate:window.findChildren<QDialog*>())if(candidate->isVisible())
        if(auto* sketch=dynamic_cast<SketchPropertiesDialog*>(candidate)){check(!dialog,"Multiple Sketch dialogs");dialog=sketch;}
    check(dialog,"Sketch Properties did not open");
    auto* open=dialog->findChild<QPushButton*>("sketchOpenButton");check(open,"Sketch entry button missing");
    measure("enter-empty-sketch",[&]{open->click();});
    // Let the normal-view animation finish before choosing reproducible input
    // pixels. Later picking uses the authored point, never the old click pixel.
    {QEventLoop settled;QTimer::singleShot(950,&settled,&QEventLoop::quit);settled.exec();flush();}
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
            const auto hit=sketch.intersect_ray(ray->first,ray->second);check(hit.has_value(),"Native point screen plane missing");return *hit;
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
    const auto corner=[&] {
        const auto point=std::ranges::find_if(view.mesh().points,[&](const auto& value) {
            return value.reference.owner_id==corner_identity.owner_id&&value.reference.semantic_key==corner_identity.semantic_key;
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
    {QEventLoop settled;QTimer::singleShot(950,&settled,&QEventLoop::quit);settled.exec();flush();}
    action("viewSelectionAction");flush();
    for(const double factor:{1.1,.9}) {
        const auto* draft=window.active_sketch_for_test();check(draft,"Dimensioned private Sketch unavailable");
        viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;
        candidate.owner_id=draft->id;candidate.semantic_key="dimension:"+dimension_id;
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
    view.set_camera_state(editor_camera);flush();
    const auto dot=[](kernel::Vec3 a,kernel::Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
    const auto sub=[](kernel::Vec3 a,kernel::Vec3 b){return kernel::Vec3{a.x-b.x,a.y-b.y,a.z-b.z};};
    const auto normal=pending.normal();
    const auto& segment=pending.segments.front();
    const auto* a=pending.find_point(segment.first_point_id);const auto* b=pending.find_point(segment.second_point_id);
    const auto world=pending.world_point((a->x+b->x)*.5,(a->y+b->y)*.5);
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
    const auto candidates=view.selection_candidates_at(pixel);
    check(std::ranges::any_of(candidates,[&](const auto& candidate) {
        return candidate.kind==viewer::CandidateKind::Container&&candidate.owner_id==pending.owner_container_id;
    }),"Completed Assembly Sketch is excluded from ordinary View selection");
    const auto committed=window.execute_console_command("documents").data;
    measure("select-completed-sketch",[&]{click(pixel);});
    const auto selected=view.confirmed_candidate();
    check(selected&&selected->owner_id==pending.owner_container_id,"Actual View click did not select the Sketch container");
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
    for(const auto& row:committed)if(row.at("id")==assembly_tab.toStdString()) {
        const auto restored=std::ranges::find_if(after_tabs,[&](const auto& value){return value.at("id")==row.at("id");});
        check(restored!=after_tabs.end()&&*restored==row,"Inspection tab transition changed the Assembly revision");
    }
    std::cout<<"Assembly Sketch: unreferenced four-segment draft, native rectangle equations and OK passed; private fixture not saved"<<std::endl;
}
