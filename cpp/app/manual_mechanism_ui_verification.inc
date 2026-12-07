// Included in the Assembly workspace's existing friend verification. Exercise
// the actual toolbar, shared internal dialog, native source and production View.
for(int variant=0;variant<3;++variant) {
    std::vector<double> prepare_ms,pointer_ms,dispatch_ms;
    const bool nested_motion=variant==1;const auto& tested_fixture=variant==2?slider_fixture:motion_fixture;
    check(window.open_document_path(QString::fromStdWString((motion_directory/(nested_motion?"parent.asmz":variant==2?"slider.asmz":"linkage.asmz")).wstring())),"Manual fixture did not open");flush();
    const auto motion_prefix=nested_motion?assembly::InstancePath{{moving_group.occurrence_id}}:assembly::InstancePath{};
    if(nested_motion){check(window.activate_occurrence_for_test(motion_prefix.encoded()),"Manual nested owner did not activate");flush();}
    window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Mechanisms);flush();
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
        auto* action=window.findChild<QAction*>("manualMechanismAction");check(action&&action->isEnabled(),"Manual toolbar command is unavailable");
        action->trigger();flush();auto* dialog=window.properties_dialog_;check(dialog,"Manual dialog did not open");
        check(dialog->parentWidget()==&window&&(dialog->windowFlags()&Qt::WindowType_Mask)==Qt::SubWindow,"Manual command bypasses shared internal presentation");
        check(window.rect().contains(dialog->geometry()),"Manual dialog escaped its parent");
        auto* prepare=dialog->findChild<QPushButton*>("prepareMechanismMotion");check(prepare&&prepare->isEnabled(),"Prepared definition is unavailable");
        const auto row_y=prepare->mapTo(dialog,QPoint{}).y();dialog->resize(dialog->size()+QSize(80,100));flush();
        check(prepare->mapTo(dialog,QPoint{}).y()==row_y&&window.rect().contains(dialog->geometry()),"Manual fields lost top anchoring on resize");
        QElapsedTimer timer;timer.start();prepare->click();flush();view->grabFramebuffer();
        prepare_ms.push_back(timer.nsecsElapsed()/1e6);
        check(view->rigid_motion_active()&&view->motion_control_handle_position(),"Manual command did not prepare real View controls");
        check(dialog->findChild<QLabel*>("manualMechanismStatus")->text()==settings.qt_translations.value("Ready. Drag the purple control in View."),"Ready text is not localized");
        return dialog;
    };
    auto* dialog=launch();
    const auto start=*view->motion_control_handle_position();
    if(variant==2) {
        const auto q=start+QPointF(250,0);mouse(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
        mouse(QEvent::MouseMove,q,Qt::NoButton,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,q,Qt::LeftButton,Qt::NoButton);
        check(dialog->findChild<QLabel*>("manualMechanismStatus")->text()==settings.qt_translations.value("The drive limit has been reached."),"Slider limit feedback missing");
        dialog->findChild<QPushButton*>("resetMechanismMotion")->click();flush();
    }
    const auto drag=[&] {
        const auto p=*view->motion_control_handle_position(),q=p+QPointF(32,-22);
        mouse(QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);
        QElapsedTimer timer;timer.start();mouse(QEvent::MouseMove,q,Qt::NoButton,Qt::LeftButton);view->grabFramebuffer();
        pointer_ms.push_back(timer.nsecsElapsed()/1e6);
        check(QLineF(start,*view->motion_control_handle_position()).length()>2,"Workspace drag did not move its control");
        return q;
    };
    auto release=drag();mouse(QEvent::MouseButtonRelease,release,Qt::LeftButton,Qt::NoButton);
    check(view->property("gpuMeshUploadCount").toULongLong()==uploads&&view->mesh().vertices.data()==vertices,"Manual workspace motion rebuilt source geometry");
    for(const auto* theme:{"light","dark","light"}) {
        settings.theme=QString::fromLatin1(theme);apply_application_appearance(application,settings);flush();view->grabFramebuffer();
        check(view->rigid_motion_active(),"Theme change retired manual motion");
        check(!dialog->findChild<QPushButton*>("prepareMechanismMotion")->icon().pixmap(24,24).isNull(),"Prepare icon is missing");
        if(std::string_view(language)=="cs"&&variant==0&&std::string_view(theme)=="dark")
            check(window.grab().save(QString::fromStdWString((directory/"manual-motion-cs-dark.png").wstring())),"Dark manual capture failed");
    }
    check(window.grab().save(QString::fromStdWString((directory/(std::string("manual-motion-")+language+(nested_motion?"-nested.png":variant==2?"-slider.png":"-root.png"))).wstring())),"Manual workspace capture failed");
    dialog->findChild<QPushButton*>("resetMechanismMotion")->click();flush();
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
    dialog->findChild<QPushButton*>("resetMechanismMotion")->click();flush();
    release=drag();
    QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(view,&escape);flush();
    check(window.properties_dialog_==dialog&&QLineF(start,*view->motion_control_handle_position()).length()<1e-7,"Escape failed to cancel only the active gesture");
    mouse(QEvent::MouseButtonRelease,release,Qt::LeftButton,Qt::NoButton);
    // Shared middle double-click closes without saving a transient pose.
    release=drag();mouse(QEvent::MouseButtonRelease,release,Qt::LeftButton,Qt::NoButton);
    mouse(QEvent::MouseButtonDblClick,release,Qt::MiddleButton,Qt::MiddleButton);
    mouse(QEvent::MouseButtonRelease,release,Qt::MiddleButton,Qt::NoButton);
    check(!window.properties_dialog_&&!view->rigid_motion_active()&&!view->motion_control_handle_position(),"Shared OK left manual state installed");
    dialog=launch();release=drag();mouse(QEvent::MouseButtonRelease,release,Qt::LeftButton,Qt::NoButton);
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
    check(!window.properties_dialog_&&!view->rigid_motion_active(),"Cancel retained manual state");
    dialog=launch();release=drag();
    view->set_mesh(view->mesh(),false);flush();
    {QEventLoop loop;QTimer::singleShot(180,&loop,&QEventLoop::quit);loop.exec();}flush();
    check(!view->rigid_motion_active()&&!view->motion_control_handle_position()&&
        dialog->findChild<QLabel*>("manualMechanismStatus")->text()==settings.qt_translations.value("The source or View changed. Prepare motion again."),"Scene replacement retained stale controls");
    dialog->findChild<QPushButton*>("prepareMechanismMotion")->click();flush();
    check(view->rigid_motion_active(),"Explicit preparation after scene replacement failed");
    dialog->reject();flush();view->grabFramebuffer();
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
    const auto baseline=window.execute_console_command("documents").data;
    window.findChild<QAction*>("manualMechanismAction")->trigger();flush();
    auto* dialog=window.properties_dialog_;check(dialog,"Unsupported manual dialog did not open");
    dialog->findChild<QPushButton*>("prepareMechanismMotion")->click();flush();
    check(!window.viewer_->rigid_motion_active()&&!window.viewer_->motion_control_handle_position()&&
        dialog->findChild<QLabel*>("manualMechanismStatus")->text()==settings.qt_translations.value("Manual control currently requires a drive with one fixed support."),
        "A drive between moving members did not report the localized interaction boundary");
    dialog->reject();flush();check(window.execute_console_command("documents").data==baseline,"Rejected manual preparation changed native state");
}
