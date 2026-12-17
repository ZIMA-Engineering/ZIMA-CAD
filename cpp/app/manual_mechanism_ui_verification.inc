// Included in the Assembly workspace's existing friend verification. Exercise
// the actual toolbar, dialog-free lifecycle, native source and production View.
for(int variant=0;variant<3;++variant) {
    std::vector<double> prepare_ms,pointer_ms,dispatch_ms;
    const bool nested_motion=variant==1;const auto& tested_fixture=variant==2?slider_fixture:motion_fixture;
    check(window.open_document_path(QString::fromStdWString((motion_directory/(nested_motion?"parent.asmz":variant==2?"slider.asmz":"linkage.asmz")).wstring())),"Manual fixture did not open");flush();
    const auto motion_prefix=nested_motion?assembly::InstancePath{{moving_group.occurrence_id}}:assembly::InstancePath{};
    if(nested_motion){check(window.activate_occurrence_for_test(motion_prefix.encoded()),"Manual nested owner did not activate");flush();}
    window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Mechanisms);flush();
    if(const auto* active=window.workspace_.open_assembly(window.workspace_.active_document_id());active&&!active->session.document().mechanisms.empty())
        window.activate_mechanism(active->session.document().mechanisms.front().id);flush();
    auto* view=window.viewer_;
    view->set_view_direction({0,0,1},0,false,0);
    const auto first=nested_motion?window.workspace_.occurrence_point_to_scene(window.workspace_.displayed_document_id(),motion_prefix,{-20,-30,-5}):kernel::Vec3{-20,-30,-5};
    const auto second=nested_motion?window.workspace_.occurrence_point_to_scene(window.workspace_.displayed_document_id(),motion_prefix,{110,90,10}):kernel::Vec3{110,90,10};
    view->fit_points({first,second});flush();
    const auto construction=view->grabFramebuffer();
    const auto uploads=view->property("gpuMeshUploadCount").toULongLong();
    const auto* vertices=view->mesh().vertices.data();
    const auto native_before=window.execute_console_command("documents").data;
    const auto serialized=window.workspace_.open_assembly(tested_fixture.document.document_id)->session.document().serialized();
    const auto calculations=kernel::body_calculation_count.load();
    const auto mouse=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons buttons){
        QMouseEvent event(type,p,view->mapToGlobal(p.toPoint()),button,buttons,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();
    };
    const auto launch=[&] {
        auto* action=window.findChild<QAction*>("prepareMechanismAction");check(action&&action->isEnabled(),"Prepare toolbar command is unavailable");
        check(window.tools_toolbar_->actions().contains(window.findChild<QAction*>("createMechanismAction"))&&
              window.tools_toolbar_->actions().contains(action),"Active mechanism should expose both Create and Prepare");
        QElapsedTimer timer;timer.start();action->trigger();flush();view->grabFramebuffer();
        prepare_ms.push_back(timer.nsecsElapsed()/1e6);
        auto* controller=MechanismMotionController::find(&window);
        check(controller&&controller->active()&&!window.properties_dialog_,"Direct motion unexpectedly opened a dialog or failed preparation");
        check(view->rigid_motion_active()&&view->motion_control_handle_position(),"Direct command did not prepare real View controls");
        check(controller->status()==settings.qt_translations.value("Ready. Drag an azure point on the green skeleton."),"Ready text is not localized");
        return controller;
    };
    auto* controller=launch();
    const auto reset_without_fit=[&] {
        const auto camera=view->camera_state();const auto anchor=view->camera_viewport_anchor();
        const std::array points{QPointF{0,0},QPointF{100,70},QPointF{double(view->width()),double(view->height())}};
        const auto normal=view->ray_at(view->rect().center())->second;
        const auto intersections=[&] {
            std::array<kernel::Vec3,3> result;
            for(std::size_t i=0;i<points.size();++i) {
                const auto ray=view->ray_at(points[i]);check(ray.has_value(),"Construction camera witness ray is missing");
                const auto& [p,d]=*ray;
                const double t=-(p.x*normal.x+p.y*normal.y+p.z*normal.z)/(d.x*normal.x+d.y*normal.y+d.z*normal.z);
                result[i]={p.x+t*d.x,p.y+t*d.y,p.z+t*d.z};
            }
            return result;
        };
        const auto projected=intersections();
        auto* action=window.findChild<QAction*>("resetMechanismAction");
        auto* button=qobject_cast<QToolButton*>(window.tools_toolbar_->widgetForAction(action));
        check(button&&button->isVisible()&&button->isEnabled(),"Construction position button is unavailable");
        button->click();flush();view->grabFramebuffer();
        check(view->camera_state()==camera&&view->camera_viewport_anchor()==anchor,"Construction position changed camera zoom, pan, orientation or datum scale");
        const auto actual=intersections();
        for(std::size_t i=0;i<points.size();++i) {
            const auto a=actual[i],b=projected[i];
            check(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<view->world_tolerance_for_pixels(.002),
                "Construction position moved a fixed world point on screen");
        }
        check(window.execute_console_command("documents").data==native_before&&kernel::body_calculation_count.load()==calculations,
            "Construction position modified native history or recalculated material");
    };
    window.selection_action_->trigger();flush();
    check(window.selection_action_->isChecked()&&view->rigid_motion_active(),"Selection command disabled direct control");
    auto* mechanism_row=row("mechanism-definition",motion_prefix.encoded());
    check(mechanism_row,"Mechanism definition missing from Tree");
    QTreeWidgetItem* joint_row=nullptr;int joint_rows=0,anchor_rows=0;
    for(int i=0;i<mechanism_row->childCount();++i) {
        auto* child=mechanism_row->child(i);const auto role=child->data(0,Qt::UserRole+3).toString();
        if(role=="mechanism-joint"){++joint_rows;if(!joint_row)joint_row=child;}
        else if(role=="mechanism-anchor")++anchor_rows;
    }
    const auto& definition=tested_fixture.document.mechanisms.front();
    check(joint_rows==int(definition.joints.size())&&joint_row,"Mechanism joints missing from Tree");
    check(anchor_rows==std::ranges::count_if(definition.components,[](const auto& member){return member.grounded;}),"Mechanism anchors missing from Tree");
    const auto joint_id=joint_row->data(0,Qt::UserRole).toString().toStdString();
    for(auto* parent=joint_row->parent();parent;parent=parent->parent())parent->setExpanded(true);
    tree->scrollToItem(joint_row);flush();
    const auto at=tree->visualItemRect(joint_row).center();
    for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
        QMouseEvent event(type,at,tree->viewport()->mapToGlobal(at),Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(tree->viewport(),&event);flush();
    }
    check(std::ranges::count_if(view->transient_edges(),[&](const auto& e){return e.reference.semantic_key=="mechanism-joint:"+joint_id&&e.color=="#00D1FF";})==1,"Tree joint selection did not identify its symbol");
    const auto selected_symbol=view->grabFramebuffer();controller->inspect_joint({});flush();
    check(view->grabFramebuffer()!=selected_symbol,"Joint highlight did not reach the rendered framebuffer");
    controller->inspect_joint(joint_id);flush();
    check(!window.properties_dialog_&&window.execute_console_command("documents").data==native_before,"Single-click joint inspection modified the document");
    const auto start=*view->motion_control_handle_position();
    if(variant==2) {
        const auto q=start+QPointF(250,0);mouse(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
        mouse(QEvent::MouseMove,q,Qt::NoButton,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,q,Qt::LeftButton,Qt::NoButton);
        check(controller->status()==settings.qt_translations.value("The drive limit has been reached."),"Slider limit feedback missing");
        reset_without_fit();
    }
    const auto drag=[&] {
        const auto p=*view->motion_control_handle_position(),q=p+QPointF(32,-22);
        mouse(QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);
        check(std::ranges::any_of(view->transient_edges(),[](const auto& edge){return edge.reference.semantic_key.starts_with("mechanism-joint:");})&&view->motion_control_handle_position(),"Dragging lost joint symbols or movement controls");
        QElapsedTimer timer;timer.start();mouse(QEvent::MouseMove,q,Qt::NoButton,Qt::LeftButton);view->grabFramebuffer();
        pointer_ms.push_back(timer.nsecsElapsed()/1e6);
        check(QLineF(start,*view->motion_control_handle_position()).length()>2,"Workspace drag did not move its control");
        return q;
    };
    auto release=drag();mouse(QEvent::MouseButtonRelease,release,Qt::LeftButton,Qt::NoButton);
    check(!view->transient_edges().empty(),"Releasing the movement control did not restore joint symbols");
    check(view->property("gpuMeshUploadCount").toULongLong()==uploads&&view->mesh().vertices.data()==vertices,"Manual workspace motion rebuilt source geometry");
    for(const auto* theme:{"light","dark","light"}) {
        settings.theme=QString::fromLatin1(theme);apply_application_appearance(application,settings);flush();view->grabFramebuffer();
        check(view->rigid_motion_active(),"Theme change retired manual motion");
        check(!window.findChild<QAction*>("prepareMechanismAction")->icon().pixmap(24,24).isNull(),"Prepare icon is missing");
        if(std::string_view(language)=="cs"&&variant==0&&std::string_view(theme)=="dark")
            check(window.grab().save(QString::fromStdWString((directory/"manual-motion-cs-dark.png").wstring())),"Dark manual capture failed");
    }
    check(window.grab().save(QString::fromStdWString((directory/(std::string("manual-motion-")+language+(nested_motion?"-nested.png":variant==2?"-slider.png":"-root.png"))).wstring())),"Manual workspace capture failed");
    // Reset must retain a user's navigated camera, in both projection modes.
    const auto original_camera=view->camera_state();const auto original_anchor=view->camera_viewport_anchor();
    for(const auto projection:{viewer::ProjectionMode::Orthographic,viewer::ProjectionMode::Perspective}) {
        view->set_projection_mode(projection);
        view->navigate_camera({17,-9},QQuaternion::fromAxisAndAngle(0,1,0,11),-.25,view->rect().center());flush();
        reset_without_fit();reset_without_fit();
    }
    view->set_projection_mode(viewer::ProjectionMode::Orthographic);view->set_camera_state(original_camera);
    view->set_camera_viewport_anchor(original_anchor);flush();
    check(QLineF(start,*view->motion_control_handle_position()).length()<1e-7,"Construction reset changed its starting pose");
    // Measure real workspace event dispatch, solve, status/guide update and
    // synchronous frame readback together; this does not measure OS presentation.
    mouse(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
    QPointF measured_end=start;
    for(int sample=1;sample<=48;++sample) {
        const double phase=sample*2*std::numbers::pi/48;
        measured_end=start+QPointF(15*std::sin(phase),10*(1-std::cos(phase)));
        QMouseEvent move(QEvent::MouseMove,measured_end,view->mapToGlobal(measured_end.toPoint()),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
        QElapsedTimer timer;timer.start();QApplication::sendEvent(view,&move);
        dispatch_ms.push_back(timer.nsecsElapsed()/1e6);flush();view->grabFramebuffer();
        pointer_ms.push_back(timer.nsecsElapsed()/1e6);
    }
    mouse(QEvent::MouseButtonRelease,measured_end,Qt::LeftButton,Qt::NoButton);
    reset_without_fit();
    release=drag();
    QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(view,&escape);flush();
    check(!window.properties_dialog_&&QLineF(start,*view->motion_control_handle_position()).length()<1e-7,"Escape failed to cancel only the active gesture");
    check(!view->transient_edges().empty(),"Gesture cancellation did not restore joint symbols");
    mouse(QEvent::MouseButtonRelease,release,Qt::LeftButton,Qt::NoButton);
    // No dialog: middle double-click cannot commit native data or close motion.
    release=drag();mouse(QEvent::MouseButtonRelease,release,Qt::LeftButton,Qt::NoButton);
    mouse(QEvent::MouseButtonDblClick,release,Qt::MiddleButton,Qt::MiddleButton);
    mouse(QEvent::MouseButtonRelease,release,Qt::MiddleButton,Qt::NoButton);
    check(!window.properties_dialog_&&view->rigid_motion_active(),"Middle navigation retired dialog-free motion");
    window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Assembly);flush();
    check(!MechanismMotionController::find(&window)&&!view->rigid_motion_active()&&!view->motion_control_handle_position()&&view->transient_edges().empty(),"Leaving Mechanisms retained transient state");
    window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Mechanisms);flush();
    if(const auto* active=window.workspace_.open_assembly(window.workspace_.active_document_id());active&&!active->session.document().mechanisms.empty())
        window.activate_mechanism(active->session.document().mechanisms.front().id);flush();
    check(!view->rigid_motion_active(),"Activation implicitly prepared motion");
    controller=launch();release=drag();
    view->set_mesh(view->mesh(),false);flush();
    {QEventLoop loop;QTimer::singleShot(180,&loop,&QEventLoop::quit);loop.exec();}flush();
    check(!view->rigid_motion_active()&&!view->motion_control_handle_position()&&
        controller->status()==settings.qt_translations.value("The source or View changed. Prepare motion again."),"Scene replacement retained stale controls");
    controller=launch();
    check(view->rigid_motion_active(),"Explicit preparation after scene replacement failed");
    window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Assembly);flush();view->grabFramebuffer();
    check(window.execute_console_command("documents").data==native_before&&
        window.workspace_.open_assembly(tested_fixture.document.document_id)->session.document().serialized()==serialized&&
        kernel::body_calculation_count.load()==calculations,"Manual workspace interaction changed native construction/history or calculated material");
    check(view->property("gpuMeshUploadCount").toULongLong()==uploads,"Manual closure reuploaded source geometry");
    std::ranges::sort(pointer_ms);
    std::ranges::sort(dispatch_ms);
    std::cout<<"Manual timing language="<<language<<" variant="<<variant<<" prepare_first_ms="<<prepare_ms.front()
        <<" pointer_samples="<<pointer_ms.size()<<" pointer_p50_ms="<<pointer_ms[pointer_ms.size()/2]
        <<" pointer_p95_ms="<<pointer_ms[std::size_t(std::ceil(pointer_ms.size()*.95))-1]
        <<" dispatch_samples="<<dispatch_ms.size()<<" dispatch_p50_ms="<<dispatch_ms[dispatch_ms.size()/2]
        <<" dispatch_p95_ms="<<dispatch_ms[std::size_t(std::ceil(dispatch_ms.size()*.95))-1]<<'\n';
}
{
    check(window.open_document_path(QString::fromStdWString((motion_directory/"moving-drive.asmz").wstring())),"Unsupported manual fixture did not open");flush();
    window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Mechanisms);flush();
    if(const auto* active=window.workspace_.open_assembly(window.workspace_.active_document_id());active&&!active->session.document().mechanisms.empty())
        window.activate_mechanism(active->session.document().mechanisms.front().id);flush();
    const auto baseline=window.execute_console_command("documents").data;
    window.findChild<QAction*>("prepareMechanismAction")->trigger();flush();
    auto* controller=MechanismMotionController::find(&window);check(controller&&!window.properties_dialog_,"Rejected preparation opened a dialog");
    check(!window.viewer_->rigid_motion_active()&&!window.viewer_->motion_control_handle_position()&&
        controller->status()==settings.qt_translations.value("Manual control currently requires a drive with one fixed support."),
        "A drive between moving members did not report the localized interaction boundary");
    window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Assembly);flush();
    check(window.execute_console_command("documents").data==baseline,"Rejected manual preparation changed native state");
}
{
    auto multiple=motion_fixture.document;multiple.document_id=kernel::make_stable_id();
    auto second=multiple.mechanisms.front();second.id=kernel::make_stable_id();second.name="Second mechanism";
    multiple.mechanisms.push_back(second);
    const auto file=motion_directory/(std::string("multiple-")+language+".asmz");multiple.save(file);
    check(window.open_document_path(QString::fromStdWString(file.wstring())),"Multiple-mechanism fixture did not open");flush();
    window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Mechanisms);flush();
    auto* action=window.findChild<QAction*>("prepareMechanismAction");action->trigger();flush();
    check(!window.viewer_->rigid_motion_active()&&!window.properties_dialog_,"Ambiguous preparation silently chose a mechanism");
    auto* first=row("mechanism-definition",{});check(first&&first->parent()->childCount()==2,"Independent mechanism Tree rows missing");
    auto* second_row=first->parent()->child(1);auto* joint=second_row->child(0);
    for(auto* p=joint->parent();p;p=p->parent())p->setExpanded(true);
    tree->scrollToItem(joint);flush();const auto at=tree->visualItemRect(joint).center();
    for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
        QMouseEvent event(type,at,tree->viewport()->mapToGlobal(at),Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(tree->viewport(),&event);flush();
    }
    check(!action->isEnabled(),"Inspection implicitly activated a mechanism");
    window.activate_mechanism(second.id);flush();action->trigger();flush();auto* controller=MechanismMotionController::find(&window);
    check(controller&&controller->active()&&controller->mechanism_id()==second.id,"Preparation ignored the explicitly activated mechanism");
    const auto baseline=window.execute_console_command("documents").data;
    QMouseEvent edit(QEvent::MouseButtonDblClick,at,tree->viewport()->mapToGlobal(at),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(tree->viewport(),&edit);flush();
    check(window.properties_dialog_&&window.properties_dialog_->objectName()=="mechanismDefinitionDialog"&&
        window.properties_dialog_->findChild<QComboBox*>("mechanismJoint")->currentData().toString().toStdString()==second.joints.front().id&&
        !window.viewer_->rigid_motion_active(),"Joint edit failed to restore construction and select its exact definition");
    window.properties_dialog_->reject();flush();
    check(window.execute_console_command("documents").data==baseline&&!window.viewer_->rigid_motion_active(),"Joint Properties Cancel changed data or implicitly prepared motion");
}
