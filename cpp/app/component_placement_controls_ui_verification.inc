if(qEnvironmentVariableIsSet("ZIMA_VERIFY_COMPONENT_PLACEMENT_CONTROLS")) {
    auto* mesh=dynamic_cast<viewer::MeshView*>(view);check(mesh,"Component controls View missing");
    const auto mouse=[&](QEvent::Type type,QPointF at,Qt::MouseButton button,Qt::MouseButtons buttons) {
        QMouseEvent event(type,at,QPointF(view->mapToGlobal(at.toPoint())),button,buttons,Qt::NoModifier);
        QApplication::sendEvent(view,&event);flush();
    };
    const auto choose=[&](int kind) {
        auto* combo=qobject_cast<QComboBox*>(table->cellWidget(0,3));check(combo,"Mate type selector missing");
        const int index=combo->findData(kind);check(index>=0,"Requested mate type not offered");
        combo->setFocus();
        for(int key:{int(Qt::Key_Home)}) {QKeyEvent event(QEvent::KeyPress,key,Qt::NoModifier);QApplication::sendEvent(combo,&event);}
        for(int i=0;i<index;++i){QKeyEvent event(QEvent::KeyPress,Qt::Key_Down,Qt::NoModifier);QApplication::sendEvent(combo,&event);}
        flush();
    };
    assembly::ComponentPlacementReference distance;
    distance.component_reference={assembly::MateReferenceKind::Face,assembly::InstancePath{{moving.occurrence_id}},part.document_id+":origin","origin:plane:xy"};
    distance.target_reference={assembly::MateReferenceKind::Face,assembly::InstancePath{{fixed.occurrence_id}},part.document_id+":origin","origin:plane:xy"};
    distance.offset=12.;dialog->set_placement_references({distance});flush();
    check(qobject_cast<QComboBox*>(table->cellWidget(0,3))->currentText()==QObject::tr("Vzdálenost"),"Plane mate did not use Distance label");
    check(std::ranges::any_of(mesh->mesh().dimensions,[](const auto& dimension){
        return dimension.reference.semantic_key.starts_with("placement-reference:")&&std::abs(dimension.value-12.)<1e-8;
    }),"Component Properties hid the distance mate");
    choose(100);
    check(dialog->pending_value().placement_references[0].mate_type==assembly::MateKind::PlaneAngle&&
        dialog->pending_value().placement_references[0].offset==0&&dialog->pending_value().placement_references[0].offset_locked,
        "Direction did not retain the native exact locked zero-angle contract");
    check(dialog->set_inline_placement_value("z",24.),"Direction incorrectly constrained translation");flush();
    check(std::abs(dialog->pending_value().placement.z-24.)<1e-8,"Direction reset the free translation");
    auto directions=dialog->placement_references();directions[0].flip=true;dialog->set_placement_references(directions);flush();
    const auto flipped=dialog->pending_value().placement;
    constexpr double rad=std::numbers::pi/180.;
    check(std::abs(std::cos(flipped.rotation_x*rad)*std::cos(flipped.rotation_y*rad)+1)<1e-8,
        "Direction Flip did not oppose the exact plane normals");
    directions[0].flip=false;dialog->set_placement_references(directions);flush();
    choose(static_cast<int>(assembly::MateKind::PlaneAngle));
    check(!dialog->placement_references()[0].offset_locked,"Direction to Angle did not restore value editing");
    choose(100);dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    check(window.execute_console_command("save").ok,"Direction save failed");
    const auto saved=assembly::AssemblyDocument::load(file);
    check(saved.components[1].placement_references[0].offset_locked&&saved.components[1].placement_references[0].offset==0,
        "Direction native save/reopen lost its definition");
    check(window.execute_console_command("undo").ok&&window.execute_console_command("redo").ok,"Direction Undo/Redo failed");
    dialog=open();table=dialog->findChild<QTableWidget*>("componentPlacementTable");
    check(qobject_cast<QComboBox*>(table->cellWidget(0,3))->currentData().toInt()==100,"Reopened Direction did not retain its UI meaning");
    auto axis=distance;axis.mate_type=assembly::MateKind::AxisCoincident;axis.offset=0.;
    axis.component_reference.kind=axis.target_reference.kind=assembly::MateReferenceKind::Axis;
    axis.component_reference.semantic_key=axis.target_reference.semantic_key="origin:axis:z";
    dialog->set_placement_references({axis});check(dialog->set_inline_placement_value("z",12.),"Coaxial slider is not free");
    check(dialog->set_inline_placement_value("rotation_z",30.),"Coaxial rotation is not free");flush();
    mesh->set_reference_visibility(viewer::ReferenceVisibility::Origins,false);
    mesh->set_reference_visibility(viewer::ReferenceVisibility::Sketches,true);
    mesh->set_projection_mode(viewer::ProjectionMode::Orthographic);mesh->set_camera_state({.9238795,.3826834,0,0,70,0,0,15});
    mesh->repaint();mesh->grabFramebuffer();flush();arm(1,2);
    const auto edit_coordinate=[&](const std::string& key,double value) {
        check(dialog->set_inline_placement_value(key,value),"Component coordinate is not editable in Properties");
        flush();
        for(std::size_t i=0;;++i) {
            viewer::ViewerCandidate probe{viewer::CandidateKind::Dimension,0,i};
            const auto source=mesh->dimension_source(probe);
            if(!source)break;
            check(source->reference.owner_id!=moving.occurrence_id||
                !source->reference.semantic_key.starts_with("parameter:placement:"),"Component coordinate leaked into the View");
        }
        const auto pose=dialog->pending_value().placement;
        check(std::abs((key=="z"?pose.z:pose.rotation_z)-value)<1e-8,"Dialog coordinate did not update the private placement");
        active(1,2);
    };
    edit_coordinate("z",22.);edit_coordinate("z",16.);edit_coordinate("rotation_z",47.);edit_coordinate("rotation_z",25.);
    const auto pose=dialog->pending_value().placement;
    const auto project=[&](kernel::Vec3 p) {
        const auto base=mesh->ray_at({0,0})->first,right=mesh->ray_at({100,0})->first,down=mesh->ray_at({0,100})->first;
        const auto coordinate=[&](kernel::Vec3 q) {
            const kernel::Vec3 d{q.x-base.x,q.y-base.y,q.z-base.z};
            return 100*((p.x-base.x)*d.x+(p.y-base.y)*d.y+(p.z-base.z)*d.z)/(d.x*d.x+d.y*d.y+d.z*d.z);
        };
        return QPointF(coordinate(right),coordinate(down));
    };
    const auto grip=std::optional{project({pose.x,pose.y,pose.z})};
    auto candidates=mesh->selection_candidates_at(*grip);
    check(!candidates.empty()&&candidates.front().semantic_key=="origin:point"&&candidates.front().instance_path==moving_path,
        "Hidden datums also hid the selected component manipulation point");
    const auto image=mesh->grabFramebuffer();const auto pixel=image.pixelColor((grip->x()*image.devicePixelRatio()),(grip->y()*image.devicePixelRatio()));
    check(pixel.red()>140&&pixel.blue()>170&&pixel.green()<150,"Component manipulation point is not visibly purple");
    const auto drag_camera=mesh->camera_state();const auto drag_ray=mesh->ray_at({37,53});
    const auto patch=[&](const QImage& frame,kernel::Vec3 p) {
        const auto center=(project(p)*frame.devicePixelRatio()).toPoint();
        return frame.copy(center.x()-7,center.y()-7,15,15);
    };
    const auto profile=patch(image,{-18.,0.,0.});
    const auto stationary=patch(image,{2.,0.,2.});
    mesh->set_reference_visibility(viewer::ReferenceVisibility::Sketches,false);
    const auto hidden=patch(mesh->grabFramebuffer(),{-18.,0.,0.});
    check(profile!=hidden,"Assembly sketch fixture has no visible stroke");
    mesh->set_reference_visibility(viewer::ReferenceVisibility::Sketches,true);
    mouse(QEvent::MouseMove,*grip,Qt::NoButton,Qt::NoButton);mouse(QEvent::MouseButtonPress,*grip,Qt::LeftButton,Qt::LeftButton);
    for(int i=1;i<=5;++i) {
        mouse(QEvent::MouseMove,*grip+QPointF(0,-i*7),Qt::NoButton,Qt::LeftButton);
        const auto frame=mesh->grabFramebuffer();
        check(mesh->rigid_motion_active(),"Purple grip lost the GPU preview");
        check(profile==patch(frame,{-18.,0.,0.}),"Assembly Sketch disappeared during component drag");
        check(stationary==patch(frame,{2.,0.,2.}),"Stationary component changed during drag");
        if(i==3) {
            mesh->set_reference_visibility(viewer::ReferenceVisibility::Sketches,false);
            check(hidden==patch(mesh->grabFramebuffer(),{-18.,0.,0.}),"Hidden sketch appeared during drag");
            mesh->set_reference_visibility(viewer::ReferenceVisibility::Sketches,true);
        }
    }
    mouse(QEvent::MouseButtonRelease,*grip+QPointF(0,-35),Qt::LeftButton,Qt::NoButton);
    check(profile==patch(mesh->grabFramebuffer(),{-18.,0.,0.}),"Assembly Sketch lost after grip release");
    check(mesh->camera_state()==drag_camera&&mesh->ray_at({37,53})==drag_ray,"Component Properties drag fitted or moved the camera");
    const auto dragged=dialog->pending_value().placement;
    check(std::abs(dragged.z-pose.z)>1.&&std::abs(dragged.x-pose.x)<1e-8&&std::abs(dragged.y-pose.y)<1e-8&&
        std::abs(dragged.rotation_z-pose.rotation_z)<1e-8,"Coaxial grip failed to slide while retaining its axis and rotation");
    check(window.grab().save(QString::fromStdString((directory/"component-placement-controls.png").string())),"Component controls screenshot failed");
    dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    check(mesh->camera_state()==drag_camera&&mesh->ray_at({37,53})==drag_ray,"Component Properties Cancel fitted or moved the camera");
    check(window.execute_console_command("save").ok&&assembly::AssemblyDocument::load(file).components[1].placement_references==saved.components[1].placement_references,
        "Cancel committed the private axis/coordinate/drag edits");
    const auto original_settings=ApplicationSettings::load(QDir::currentPath());
    for(const auto* language:{"cs","en","de","fr","ru"}) {
        QTemporaryDir preferences;QSettings ini(preferences.filePath("config.ini"),QSettings::IniFormat);
        ini.setValue("Application/Language",language);ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));ini.sync();
        const auto localized=ApplicationSettings::load(preferences.path());apply_application_translations(application,localized);
        dialog=open();table=dialog->findChild<QTableWidget*>("componentPlacementTable");
        auto* combo=qobject_cast<QComboBox*>(table->cellWidget(0,3));
        check(combo->currentData().toInt()==100&&combo->currentText()==localized.qt_translations.value("Směr"),"Direction label is not localized");
        check(combo->itemText(combo->findData(int(assembly::MateKind::PlaneCoincident)))==localized.qt_translations.value("Vzdálenost"),"Distance label is not localized");
        check(dialog->grab().save(QString::fromStdWString((directory/(std::string("component-direction-")+language+".png")).wstring())),"Localized Direction capture failed");
        dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    }
    apply_application_translations(application,original_settings);
    check(kernel::body_calculation_count.load()==calls,"Component placement interaction calculated material");
    std::cout<<"Component placement: Distance/Direction, exact parallel/opposite normals, free translation, native reopen/Undo/Redo, repeated dialog-only Z/RZ edits during reference entry, purple grip with hidden datums, coaxial drag and Cancel passed\n";
    return 0;
}
