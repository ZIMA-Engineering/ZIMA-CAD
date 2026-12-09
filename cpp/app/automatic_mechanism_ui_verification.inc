// Production controls on the hydrated, complete seven-component GP10.
auto& session=window.workspace_.open_assembly(window.workspace_.active_document_id())->session;
check(session.document().components.size()==7,"Automatic mechanism requires the full real GP10");
const auto source=session.document().serialized();const auto calculations=kernel::body_calculation_count.load();
window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Mechanisms);flush();
    if(const auto* active=window.workspace_.open_assembly(window.workspace_.active_document_id());active&&!active->session.document().mechanisms.empty())
        window.activate_mechanism(active->session.document().mechanisms.front().id);flush();
auto* point_action=window.findChild<QAction*>("createManipulationPointAction");check(point_action&&point_action->isEnabled(),"Attached-point authoring command unavailable");
point_action->trigger();flush();
auto* dialog=dynamic_cast<ConstructionPropertiesDialog*>(window.properties_dialog_);check(dialog,"Attached-point command did not reuse native Point Properties");
const auto& arm=session.document().components[4];
for(std::size_t row=0;row<3;++row) {
    document::ConstructionReference ref{assembly::InstancePath{}.child(arm.occurrence_id).encoded(),arm.source_document_id+":origin",
        row==0?"origin:plane:yz":row==1?"origin:plane:xz":"origin:plane:xy",row==2?120.:0.,true};
    check(dialog->set_reference(row,ref,QStringLiteral("Arm coordinate")),"Native Point rejected attachment to arm");
}
const auto point_id=dialog->construction_id();
auto* buttons=dialog->findChild<QDialogButtonBox*>();check(buttons&&buttons->button(QDialogButtonBox::Ok),"Native Point OK missing");
buttons->button(QDialogButtonBox::Ok)->click();flush();
check(!window.properties_dialog_&&session.document().find_construction(point_id),"Native attached Point did not commit");
int point_rows=0;
for(QTreeWidgetItemIterator it(window.tree_);*it;++it)
    if((*it)->data(0,Qt::UserRole+3)=="assembly-construction"&&(*it)->data(0,Qt::UserRole).toString().toStdString()==point_id) {
        ++point_rows;check((*it)->parent()&&(*it)->parent()->data(0,Qt::UserRole+3)=="mechanism-definition","New Point was not immediately placed under the mechanism");
    }
check(point_rows==1,"New Point has missing or duplicated Tree rows");
auto* prepare=window.findChild<QAction*>("prepareMechanismAction");check(prepare&&prepare->isEnabled(),"Evaluate constraints unavailable");
QElapsedTimer preparation;preparation.start();prepare->trigger();flush();view->grabFramebuffer();
auto* controller=MechanismMotionController::find(&window);
if(controller&&!controller->active())std::cerr<<"Automatic preparation: "<<controller->status().toStdString()<<std::endl;
check(controller&&controller->active()&&controller->derived_joints().size()==4,"Automatic GP10 did not infer four joints");
check(controller->grips().size()==5&&controller->grips().back().attached,"Native attached Point did not become a diamond grip");
check(!view->motion_control_handle_position()&&view->motion_node_positions().size()==12&&controller->joint_controls().size()==4,"Default motion must show five grips, three orientation handles and four joint handles");
std::cout<<"Automatic GUI preparation incl. native definition commit/readback ms="<<preparation.nsecsElapsed()/1e6<<std::endl;
const auto native=session.document().serialized();const auto revision=session.revision();
prepare->trigger();flush();controller=MechanismMotionController::find(&window);
check(session.revision()==revision&&session.document().serialized()==native,"Unchanged evaluation changed persistent IDs or Undo history");
const auto joints=controller->derived_joints();
view->set_view_direction({1,-2,1},0,false,0);
std::vector<kernel::Vec3> bounds;
for(const auto& edge:view->transient_edges())for(const auto point:edge.points)bounds.push_back(point);
view->fit_points(bounds);flush();
const auto uploads=view->property("gpuMeshUploadCount").toULongLong();const auto* vertices=view->mesh().vertices.data();
const auto mouse=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons held){
    QMouseEvent event(type,p,view->mapToGlobal(p.toPoint()),button,held,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();
};
const auto out=qEnvironmentVariable("ZIMA_VERIFY_AUTOMATIC_OUTPUT");check(!out.isEmpty(),"Automatic verification output missing");QDir().mkpath(out+"/motion-frames");
std::vector<double> timings;
for(std::size_t grip:{3u,4u}) {
    controller->reset();flush();const auto nodes=view->motion_node_positions();check(nodes[grip].has_value(),"Grip is outside the camera");
    const auto p=*nodes[grip];const auto target=p+QPointF(14,-9);
    std::vector<double> before;for(const auto& joint:joints)before.push_back(*controller->joint_coordinate(joint.id));
    mouse(QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);
    for(int frame=1;frame<=24;++frame) {
        QElapsedTimer latency;latency.start();mouse(QEvent::MouseMove,p+(target-p)*(frame/24.),Qt::NoButton,Qt::LeftButton);view->grabFramebuffer();timings.push_back(latency.nsecsElapsed()/1e6);
        if(grip==4)check(window.grab().save(out+QString("/motion-frames/frame-%1.png").arg(frame-1,3,10,QChar('0'))),"Cannot capture real robot movement");
    }
    const auto reached=view->motion_node_positions();
    std::cerr<<"Grip "<<grip<<" pixel_error="<<QLineF(*reached[grip],target).length()<<" status="<<controller->status().toStdString()<<std::endl;
    check(QLineF(*reached[grip],target).length()<.1,"Center/attached-point drag did not reach the pointer");
    int moved=0;for(std::size_t i=0;i<joints.size();++i)if(std::abs(*controller->joint_coordinate(joints[i].id)-before[i])>1e-7)++moved;
    check(moved>=2,"Point drag did not move several joints together");
    QKeyEvent cancel(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(view,&cancel);flush();
    check(QLineF(*view->motion_node_positions()[grip],p).length()<1e-7,"Point drag Escape did not restore exact pose");
    mouse(QEvent::MouseButtonRelease,target,Qt::LeftButton,Qt::NoButton);
}
check(view->property("gpuMeshUploadCount").toULongLong()==uploads&&view->mesh().vertices.data()==vertices,"Point drag rebuilt material buffers");
check(!view->transient_screen_icons().empty()&&view->transient_screen_icons().front().size==QSize(24,24),"Screen-sized ground mark missing");
const auto yellow_bounds=[&]{const auto image=view->grabFramebuffer();QRect result;
    for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){const auto c=image.pixelColor(x,y);if(c.red()>180&&c.green()>150&&c.blue()<90)result=result.united(QRect(x,y,1,1));}return result;};
const auto yellow=yellow_bounds();check(yellow.width()>8&&yellow.height()>8,"Ground marker is not visibly yellow");
const auto camera=view->camera_state();
for(double scale:{.5,2.,4.}) {
    view->set_camera_state(camera);view->navigate_camera({},QQuaternion{},std::log(scale),QPointF(yellow.center())/view->devicePixelRatioF());flush();
    const auto zoomed=yellow_bounds();check(std::abs(zoomed.width()-yellow.width())<=1&&std::abs(zoomed.height()-yellow.height())<=1,"Ground marker pixel size changed during zoom");
}
view->set_camera_state(camera);flush();
QTreeWidgetItem* root=nullptr;for(QTreeWidgetItemIterator it(window.tree_);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="mechanism-definition"){root=*it;break;}
check(root,"Mechanism root missing");window.tree_->itemDoubleClicked(root,0);flush();check(!window.properties_dialog_,"Mechanism double-click opened overall Properties");
root->setExpanded(true);for(auto* parent=root->parent();parent;parent=parent->parent())parent->setExpanded(true);flush();
const auto saved=std::filesystem::path((out+"/GP10-evaluated.asmz").toStdWString());session.document().save(saved);
const auto reopened=assembly::AssemblyDocument::load(saved);check(reopened.mechanisms==session.document().mechanisms,"Saved evaluated joints lost stable identity");
check(session.document().serialized()==native&&session.revision()==revision&&kernel::body_calculation_count.load()==calculations,"Motion changed source or recalculated material");
check(window.grab().save(out+"/robot-skeleton.png"),"Cannot capture final skeleton");
window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Assembly);flush();
check(!view->rigid_motion_active()&&view->motion_node_positions().empty()&&view->transient_screen_icons().empty(),"Mechanism controls leaked into Assembly mode");
std::ranges::sort(timings);std::cout<<"Automatic GP10 GUI: native attached Point creation, four inferred joints, joint-center and attached-point IK, multiple joints moved, exact Escape, persistent IDs/save/reopen, unchanged evaluation, no material calculations, immutable buffers, mode separation; event/readback p50_ms="<<timings[timings.size()/2]<<" max_ms="<<timings.back()<<std::endl;
return 0;
