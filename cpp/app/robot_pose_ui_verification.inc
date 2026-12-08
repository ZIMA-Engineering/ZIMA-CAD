// Real six-axis GP10: native Point lifecycle and Qt position/orientation gestures.
auto& session=window.workspace_.open_assembly(window.workspace_.active_document_id())->session;
check(session.document().components.size()==7&&session.document().constructions.size()==1,"Six-axis GP10 fixture missing");
const auto point_id=session.document().constructions.front().id;
const auto point_before=session.document().constructions.front();
const auto initial_document=session.document().serialized();const auto initial_revision=session.revision();
const auto calculations=kernel::body_calculation_count.load();
const auto check_point_tree=[&]{
    int rows=0;
    for(QTreeWidgetItemIterator it(window.tree_);*it;++it)
        if((*it)->data(0,Qt::UserRole+3)=="assembly-construction"&&(*it)->data(0,Qt::UserRole).toString().toStdString()==point_id) {
            ++rows;check((*it)->parent()&&(*it)->parent()->data(0,Qt::UserRole+3)=="mechanism-definition","Point is outside its mechanism");
        }
    check(rows==1,"Point must have one Tree row, without a duplicate Assembly alias");
};
check_point_tree(); // Loaded document, before any motion preparation.
const auto out=qEnvironmentVariable("ZIMA_VERIFY_AUTOMATIC_OUTPUT");check(!out.isEmpty(),"Pose verification output missing");QDir().mkpath(out+"/rotation-frames");
window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Mechanisms);flush();
const auto preview_planes=[&]{return std::ranges::count_if(view->transient_context_mesh().edges,[](const auto& edge){return edge.reference.semantic_key.starts_with("origin:plane:");});};
auto* point_action=window.findChild<QAction*>("createManipulationPointAction");check(point_action&&point_action->isEnabled(),"Point authoring missing");
point_action->trigger();flush();
auto* dialog=dynamic_cast<ConstructionPropertiesDialog*>(window.properties_dialog_);check(dialog,"Point Properties missing");
for(std::size_t row=0;row<point_before.references.size();++row)check(dialog->set_reference(row,point_before.references[row],QStringLiteral("Tool coordinate")),"Point creation reference rejected");
flush();check(preview_planes()>=3&&view->transient_context_mesh().axes.size()>=3,"New Point has no container planes/axes");
check(window.grab().save(out+"/point-creation-frame.png"),"Point preview capture failed");
dialog->reject();flush();check(!window.properties_dialog_&&session.revision()==initial_revision,"Point creation Cancel changed document");
window.show_construction_properties(document::ConstructionKind::Point,point_id);flush();
dialog=dynamic_cast<ConstructionPropertiesDialog*>(window.properties_dialog_);check(dialog,"Point edit missing");
auto changed=point_before.references[0];changed.offset+=1.;
check(dialog->set_reference(0,changed,QStringLiteral("Tool coordinate")),"Point edit reference rejected");flush();
check(preview_planes()>=3&&view->transient_context_mesh().axes.size()>=3,"Changed Point lost its container planes/axes");
dialog->reject();flush();
check(session.document().serialized()==initial_document&&session.revision()==initial_revision,"Point edit Cancel changed native state");
check(view->transient_context_mesh().axes.empty()&&view->transient_context_mesh().edges.empty(),"Point frame leaked after closing Properties");

auto* prepare=window.findChild<QAction*>("prepareMechanismAction");check(prepare&&prepare->isEnabled(),"Evaluate constraints unavailable");
prepare->trigger();flush();auto* controller=MechanismMotionController::find(&window);
if(controller&&!controller->active())std::cerr<<"Pose preparation: "<<controller->status().toStdString()<<std::endl;
check(controller&&controller->active()&&controller->derived_joints().size()==6,"Real robot did not prepare six axes");
check(controller->grips().size()==7&&controller->grips().back().attached,"Final tool grip missing");
check(view->motion_node_positions().size()==16&&controller->joint_controls().size()==6,"Robot endpoint or joint rotation handles missing");
const auto native=session.document().serialized();const auto revision=session.revision();
prepare->trigger();flush();controller=MechanismMotionController::find(&window);
check(session.revision()==revision&&session.document().serialized()==native,"Unchanged evaluation changed persistent state");
const auto joints=controller->derived_joints();
const auto fit=[&]{std::vector<kernel::Vec3> points;for(const auto& edge:view->transient_edges())for(auto p:edge.points)points.push_back(p);view->fit_points(points);flush();};
view->set_view_direction({1,-2,1},0,false,0);fit();view->grabFramebuffer();
const auto uploads=view->property("gpuMeshUploadCount").toULongLong();const auto* vertices=view->mesh().vertices.data();
const auto mouse=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons held){
    QMouseEvent event(type,p,view->mapToGlobal(p.toPoint()),button,held,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();
};
const auto escape=[&]{QKeyEvent e(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(view,&e);flush();};
const auto distance=[](kernel::Vec3 a,kernel::Vec3 b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);};
const auto dot=[](kernel::Vec3 a,kernel::Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
const std::array<kernel::Vec3,3> axes{{{1,0,0},{0,1,0},{0,0,1}}};
std::vector<double> timings;
std::vector<double> maximum_joint_changes(joints.size());
const auto position_start=*view->motion_node_positions()[6];const auto position_target=position_start+QPointF(12,-8);
mouse(QEvent::MouseButtonPress,position_start,Qt::LeftButton,Qt::LeftButton);
for(int step=1;step<=20;++step)mouse(QEvent::MouseMove,position_start+(position_target-position_start)*(step/20.),Qt::NoButton,Qt::LeftButton);
check(QLineF(*view->motion_node_positions()[6],position_target).length()<.1,"Tool position drag missed pointer");
escape();check(QLineF(*view->motion_node_positions()[6],position_start).length()<1e-7,"Position Escape did not restore pose");
mouse(QEvent::MouseButtonRelease,position_target,Qt::LeftButton,Qt::NoButton);
for(std::size_t axis=0;axis<3;++axis)for(int repeat=0;repeat<2;++repeat) {
    const auto frame=*controller->grip_frame(6);const auto normal=frame.direction(axes[axis]);
    view->set_view_direction(normal,0,false,0);fit();
    const auto nodes=view->motion_node_positions();check(nodes[6]&&nodes[7+axis],"Rotation handle outside view");
    const auto center=*nodes[6],p=*nodes[7+axis],radial=p-center;
    const auto sample_angle=[&](QPointF screen) {
        const auto ray=*view->ray_at(screen);const auto u=frame.direction(axes[(axis+1)%3]);
        const kernel::Vec3 v{normal.y*u.z-normal.z*u.y,normal.z*u.x-normal.x*u.z,normal.x*u.y-normal.y*u.x};
        const kernel::Vec3 w{ray.first.x-frame.translation.x,ray.first.y-frame.translation.y,ray.first.z-frame.translation.z};
        const auto t=-dot(w,normal)/dot(ray.second,normal);
        const kernel::Vec3 hit{w.x+t*ray.second.x,w.y+t*ray.second.y,w.z+t*ray.second.z};
        return std::atan2(dot(hit,v),dot(hit,u));
    };
    const double input_start_angle=sample_angle(p);
    check(std::hypot(radial.x(),radial.y())>20,"Rotation ring too small for a drag");
    std::vector<double> before;for(const auto& joint:joints)before.push_back(*controller->joint_coordinate(joint.id));
    mouse(QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton);
    QPointF target=p;const double requested=repeat?-.22:.22;
    for(int step=1;step<=20;++step) {
        const double a=requested*step/20.;target=center+QPointF(radial.x()*std::cos(a)-radial.y()*std::sin(a),radial.x()*std::sin(a)+radial.y()*std::cos(a));
        QElapsedTimer latency;latency.start();mouse(QEvent::MouseMove,target,Qt::NoButton,Qt::LeftButton);view->grabFramebuffer();timings.push_back(latency.nsecsElapsed()/1e6);
        if(axis==0&&repeat==1)check(window.grab().save(out+QString("/rotation-frames/frame-%1.png").arg(step-1,3,10,QChar('0'))),"Rotation frame capture failed");
    }
    const auto actual=*controller->grip_frame(6);
    const auto u=frame.direction(axes[(axis+1)%3]),v=actual.direction(axes[(axis+1)%3]);
    const kernel::Vec3 rotation_cross{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
    const double measured=std::atan2(dot(normal,rotation_cross),dot(u,v));
    const double ray_angle=std::remainder(sample_angle(target)-input_start_angle,2*std::numbers::pi);
    std::cout<<"Robot rotation axis="<<axis<<" requested="<<requested<<" measured="<<measured<<" ray_angle="<<ray_angle<<" ray_normal="<<dot(view->ray_at(p)->second,normal)<<" position_error="<<distance(actual.translation,frame.translation)<<" status="<<controller->status().toStdString()<<std::endl;
    check(distance(actual.translation,frame.translation)<1e-7,"Orientation drag moved tool position");
    // The projected circular gesture spans a different world angle when the
    // ring is oblique. Independently intersect its rays with the frozen plane;
    // verify the signed rotation, rather than assuming screen and world angles.
    check(std::abs(ray_angle)>1e-3,"Rotation gesture has no angular span");
    check(distance(actual.direction(axes[axis]),normal)<1e-8&&std::abs(measured-ray_angle)<1e-8,"Orientation drag missed exact target frame");
    int moved=0;for(std::size_t i=0;i<joints.size();++i) {
        const auto change=std::abs(*controller->joint_coordinate(joints[i].id)-before[i]);
        maximum_joint_changes[i]=std::max(maximum_joint_changes[i],change);
        if(change>1e-7)++moved;
    }
    check(moved>0,"Orientation gesture moved no joint");
    if(repeat==0) {
        escape();const auto restored=*controller->grip_frame(6);
        check(distance(restored.translation,frame.translation)<1e-10&&restored.rotation==frame.rotation,"Orientation Escape did not restore exact pose");
    }
    mouse(QEvent::MouseButtonRelease,target,Qt::LeftButton,Qt::NoButton);
}
for(std::size_t i=4;i<6;++i) {
    std::cout<<"Wrist joint "<<i+1<<" maximum orientation change_rad="<<maximum_joint_changes[i]<<std::endl;
    check(maximum_joint_changes[i]>1e-7,"Endpoint orientation never moved a wrist joint");
}
check(view->property("gpuMeshUploadCount").toULongLong()==uploads&&view->mesh().vertices.data()==vertices,"Orientation rebuilt material buffers");
check(session.document().serialized()==native&&session.revision()==revision&&kernel::body_calculation_count.load()==calculations,"Motion modified native source or calculated material");
view->set_view_direction({1,-2,1},0,false,0);fit();
check(window.grab().save(out+"/robot-six-axis.png"),"Robot capture failed");
QTreeWidgetItem* point_row=nullptr;
check_point_tree();
for(QTreeWidgetItemIterator it(window.tree_);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="assembly-construction"&&(*it)->data(0,Qt::UserRole).toString().toStdString()==point_id){point_row=*it;break;}
check(point_row,"Point Tree alias missing");for(auto* parent=point_row->parent();parent;parent=parent->parent())parent->setExpanded(true);
window.tree_->scrollToItem(point_row);flush();bool invoked=false;
QTimer::singleShot(0,&window,[&]{
    auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
    for(auto* action:menu->actions())if(action->objectName()=="deleteMechanismGripAction") {
        invoked=true;menu->setActiveAction(action);QKeyEvent e(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&e);return;
    }
    menu->close();
});
window.tree_->customContextMenuRequested(window.tree_->visualItemRect(point_row).center());flush();
check(invoked&&!session.document().find_construction(point_id),"Tree context Delete did not remove native Point");
check(session.document().mechanisms==assembly::AssemblyDocument::from_serialized(native).mechanisms,"Deleting grip changed joint definitions");
window.findChild<QAction*>("undoAction")->trigger();flush();
check(session.document().find_construction(point_id)&&*session.document().find_construction(point_id)==point_before,"Point deletion Undo lost native definition");
check_point_tree();
window.findChild<QAction*>("redoAction")->trigger();flush();check(!session.document().find_construction(point_id),"Point deletion Redo failed");
window.findChild<QAction*>("undoAction")->trigger();flush();check(session.document().find_construction(point_id),"Final Point restoration failed");
prepare=window.findChild<QAction*>("prepareMechanismAction");prepare->trigger();flush();controller=MechanismMotionController::find(&window);
check(controller&&controller->active()&&controller->grips().size()==7,"Restored Point cannot control robot");
const auto saved=std::filesystem::path((out+"/GP10-six-axis-verified.asmz").toStdWString());session.document().save(saved);
const auto reopened=assembly::AssemblyDocument::load(saved);
check(reopened.mechanisms==session.document().mechanisms&&reopened.constructions==session.document().constructions,"Pose definition changed on native reopen");
window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Assembly);flush();
check(!view->rigid_motion_active()&&view->motion_node_positions().empty(),"Orientation controls leaked into Assembly mode");
std::ranges::sort(timings);
std::cout<<"Six-axis GP10 GUI: Point creation/edit planes and Cancel, native position drag, six orientation drags over XYZ, fixed endpoint and independent axis equations, Escape, Tree Delete/Undo/Redo, save/reopen, unchanged evaluation, no material calculations or buffer uploads; event/readback p50_ms="<<timings[timings.size()/2]<<" max_ms="<<timings.back()<<std::endl;
return 0;
