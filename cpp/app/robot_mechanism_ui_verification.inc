// Real saved GP10 copy, production toolbar, Tree and camera-ray gestures.
auto& session=window.workspace_.open_assembly(window.workspace_.active_document_id())->session;
check(session.document().mechanisms.size()==1,"Robot mechanism fixture is missing its definition");
const auto definition=session.document().mechanisms.front();
check(definition.kinematics==assembly::MechanismKinematics::Spatial&&definition.joints.size()>=3,"Robot spatial fixture is incomplete");
for(std::size_t i=0;i<definition.joints.size();++i)check(definition.joints[i].kind==
    (i<3?assembly::MechanismJointKind::Revolute:assembly::MechanismJointKind::Fixed),"Robot fixture changed its three movable joints");
const auto native=session.document().serialized();const auto revision=session.revision();const auto calculations=kernel::body_calculation_count.load();
assembly::PreparedSpatialMotion oracle(session,definition.id);
window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Mechanisms);flush();
    if(const auto* active=window.workspace_.open_assembly(window.workspace_.active_document_id());active&&!active->session.document().mechanisms.empty())
        window.activate_mechanism(active->session.document().mechanisms.front().id);flush();
auto* prepare=window.findChild<QAction*>("prepareMechanismAction");check(prepare&&prepare->isEnabled(),"Robot Prepare command missing");
QElapsedTimer preparation;preparation.start();prepare->trigger();flush();view->grabFramebuffer();
auto* controller=MechanismMotionController::find(&window);
if(controller&&!controller->active())std::cerr<<"Robot controller: "<<controller->status().toStdString()<<std::endl;
check(controller&&controller->active()&&view->motion_control_handle_position(),"Robot did not prepare a purple control");
std::cout<<"Robot mechanism preparation and frame readback ms="<<preparation.nsecsElapsed()/1e6<<std::endl;
const auto uploads=view->property("gpuMeshUploadCount").toULongLong();const auto* vertices=view->mesh().vertices.data();
const auto mouse=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons buttons){
    QMouseEvent event(type,p,view->mapToGlobal(p.toPoint()),button,buttons,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();
};
std::vector<double> samples;
for(std::size_t i=0;i<3;++i) {
    controller->reset();const auto& j=oracle.definition().joints[i];const auto& parent=oracle.definition().bodies[j.parent].construction;
    const auto center=parent.point(j.point),normal=parent.direction(j.direction);
    view->set_view_direction(normal,0,false,0);
    view->fit_points({{center.x-350,center.y-350,center.z-350},{center.x+350,center.y+350,center.z+350}});flush();
    QTreeWidgetItem* entry=nullptr;
    for(QTreeWidgetItemIterator it(window.tree_);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="mechanism-joint"&&(*it)->data(0,Qt::UserRole).toString().toStdString()==definition.joints[i].id){entry=*it;break;}
    check(entry,"Robot joint is missing from Tree");for(auto* p=entry->parent();p;p=p->parent())p->setExpanded(true);
    window.tree_->scrollToItem(entry);flush();const auto at=window.tree_->visualItemRect(entry).center();
    for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
        QMouseEvent event(type,at,window.tree_->viewport()->mapToGlobal(at),Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(window.tree_->viewport(),&event);flush();
    }
    check(view->motion_control_handle_position()&&!window.properties_dialog_,"Robot joint selection did not expose its motion control");
    const auto start=*view->motion_control_handle_position();const auto image=view->grabFramebuffer();
    for(int repeat=0;repeat<4;++repeat) {
        const auto p=*view->motion_control_handle_position();const auto q=p+QPointF(repeat%2?32:-32,repeat%2?-22:22);
        const auto initial_coordinate=*controller->joint_coordinate(definition.joints[i].id);
        mouse(QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);
        check(view->transient_edges().empty(),"Robot gesture did not begin");
        mouse(QEvent::MouseMove,p+QPointF(1,1),Qt::NoButton,Qt::LeftButton);
        check(QLineF(p,*view->motion_control_handle_position()).length()<1e-7,"Robot control moved before the drag threshold");
        QElapsedTimer latency;latency.start();mouse(QEvent::MouseMove,q,Qt::NoButton,Qt::LeftButton);const auto moved=view->grabFramebuffer();samples.push_back(latency.nsecsElapsed()/1e6);
        check(QLineF(p,*view->motion_control_handle_position()).length()>1&&moved!=image,"Robot purple lever did not move its rendered part");
        const auto reached=*controller->joint_coordinate(definition.joints[i].id);const auto limits=oracle.limits(i);
        const bool at_stop=(limits.lower&&std::abs(reached-*limits.lower)<1e-9)||(limits.upper&&std::abs(reached-*limits.upper)<1e-9);
        if(i==1&&repeat==0) {
            const auto directory=QFileInfo(qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE")).absolutePath()+"/motion-frames";
            QDir().mkpath(directory);
            for(int frame=0;frame<24;++frame) {
                mouse(QEvent::MouseMove,p+(q-p)*(frame/23.),Qt::NoButton,Qt::LeftButton);
                check(window.grab().save(directory+QString("/frame-%1.png").arg(frame,3,10,QChar('0'))),"Robot motion capture failed");
            }
        }
        mouse(QEvent::MouseMove,p,Qt::NoButton,Qt::LeftButton);
        std::cout<<"Robot return joint="<<i<<" repeat="<<repeat<<" initial="<<initial_coordinate
            <<" actual="<<*controller->joint_coordinate(definition.joints[i].id)
            <<" error_px="<<QLineF(p,*view->motion_control_handle_position()).length()
            <<" status="<<controller->status().toStdString()<<std::endl;
        if(at_stop) {
            // Stop overshoot is intentionally consumed, so reversal responds
            // immediately instead of accumulating mouse travel beyond a stop.
            // A return to the press pixel therefore need not restore its pose.
            const auto reversed=*controller->joint_coordinate(definition.joints[i].id);
            check(std::abs(reversed-reached)>1e-6&&(!limits.lower||reversed>=*limits.lower-1e-9)&&
                (!limits.upper||reversed<=*limits.upper+1e-9),"Robot stop reversal did not move within its native limits");
        }else check(QLineF(p,*view->motion_control_handle_position()).length()<1e-7,"Robot lever ignored the return to its press point");
        mouse(QEvent::MouseMove,q,Qt::NoButton,Qt::LeftButton);
        if(repeat%2) {
            QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(view,&escape);flush();
            check(QLineF(p,*view->motion_control_handle_position()).length()<1e-7,"Robot Escape changed accepted motion state");
        }
        mouse(QEvent::MouseButtonRelease,q,Qt::LeftButton,Qt::NoButton);
        check(!view->transient_edges().empty(),"Robot joint helpers did not return after release");
        controller->reset();flush();check(QLineF(start,*view->motion_control_handle_position()).length()<1e-7,"Robot Reset drifted");
    }
    const auto capture=QFileInfo(qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE")).absolutePath()+QString("/robot-mechanism-joint-%1.png").arg(i+1);
    check(window.grab().save(capture),"Robot mechanism capture failed");
}
check(view->property("gpuMeshUploadCount").toULongLong()==uploads&&view->mesh().vertices.data()==vertices,"Robot gesture rebuilt source geometry");
window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Assembly);flush();
check(!view->rigid_motion_active()&&!view->motion_control_handle_position()&&view->transient_edges().empty(),"Robot mechanism controls remained in Assembly mode");
check(session.document().serialized()==native&&session.revision()==revision&&kernel::body_calculation_count.load()==calculations,"Robot GUI motion mutated nominal geometry or history");
std::ranges::sort(samples);std::cout<<"Robot GUI: all three joints, 12 gestures, exact Escape/Reset, mode visibility and immutable buffers/native data passed; event-to-frame-readback p50_ms="<<samples[samples.size()/2]<<" max_ms="<<samples.back()<<" (not OS presentation)"<<std::endl;
return 0;
