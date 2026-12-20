// Runs in the owning GUI verifier's friend scope, using its current real Part.
const auto source_id=part.document_id;
auto& part_session=window.workspace_.open_part(source_id)->session;
check(part_session.document().flexibility.size()==1,"Flexible mechanism Part fixture missing");
const auto flex=part_session.document().flexibility[0];
const auto part_before=part_session.document().serialized();const auto part_revision=part_session.revision();
part_session.document().save(file,part_session.calculated_boundaries());
auto assembly=assembly::AssemblyDocument::create_default();assembly.name="Flexible mechanism GUI";
assembly::PlanarMechanismDefinition mechanism;mechanism.name="Independent flexible inputs";mechanism.kinematics=assembly::MechanismKinematics::Spatial;
for(int i=0;i<3;++i) {
    auto c=assembly::AssemblyDocument::create_part_occurrence("Flexible link "+std::to_string(i),source_id,file,part_session.calculated_boundaries().back());
    c.placement.rotation_z=i*90;c.visible=i!=0;mechanism.components.push_back({c.occurrence_id,i==0,false});assembly.components.push_back(c);
}
const auto axis=[&](int i){return assembly::MateReference{assembly::MateReferenceKind::Axis,assembly::InstancePath{}.child(assembly.components[i].occurrence_id),source_id+":origin","origin:axis:z"};};
for(int i=1;i<3;++i) {
    assembly::MechanismJoint joint;joint.name="Flexible bearing "+std::to_string(i);
    joint.references=assembly::MechanismReferencePair{axis(i),axis(0)};mechanism.joints.push_back(joint);
}
mechanism.driven_joint_id=mechanism.joints[0].id;assembly.mechanisms={mechanism};assembly.synchronize_history();
const auto assembly_file=directory/(std::string("flexible-mechanism-")+language+".asmz");assembly.save(assembly_file);
check(window.open_document_path(QString::fromStdWString(assembly_file.wstring())),"Flexible mechanism Assembly did not open");flush();
window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Mechanisms);flush();
    if(const auto* active=window.workspace_.open_assembly(window.workspace_.active_document_id());active&&!active->session.document().mechanisms.empty())
        window.activate_mechanism(active->session.document().mechanisms.front().id);flush();
const auto open_definition=[&] {
    auto* action=window.findChild<QAction*>("defineMechanismAction");check(action&&action->isEnabled(),"Mechanism Properties command unavailable");
    action->setData(QString::fromStdString(mechanism.id));action->trigger();flush();
    auto* dialog=dynamic_cast<MechanismDefinitionDialog*>(window.properties_dialog_);check(dialog,"Mechanism definition dialog did not open");return dialog;
};
auto* definition_dialog=open_definition();
check(!static_cast<ui::ReferenceCellItem*>(definition_dialog->findChild<QTableWidget*>("mechanismSupports")->item(1,2))->is_missing(),
    "Hidden joint support is incorrectly marked missing in Properties");
auto* add=definition_dialog->findChild<QPushButton*>("addFlexibleInput");check(add&&add->isEnabled()&&add->text()==settings.qt_translations.value("Add flexible input"),"Flexible input action not available/localized");
for(int i=0;i<2;++i) {
    add->click();flush();auto* inputs=definition_dialog->findChild<QTableWidget*>("mechanismFlexibleInputs");check(inputs&&inputs->rowCount()==i+1,"Flexible input row was not created");
    auto* member=qobject_cast<QComboBox*>(inputs->cellWidget(i,0));const auto selected=member->findData(QString::fromStdString(assembly.components[i+1].occurrence_id));check(selected>=0,"Flexible occurrence choice missing");member->setCurrentIndex(selected);flush();
    auto* input=qobject_cast<QComboBox*>(inputs->cellWidget(i,1));const auto input_index=input->findData(QString::fromStdString(flex.input_id));check(input_index>0,"Native Part flexible input missing");input->setCurrentIndex(input_index);flush();
    auto* joint=qobject_cast<QComboBox*>(inputs->cellWidget(i,2));joint->setCurrentIndex(joint->findData(QString::fromStdString(mechanism.joints[i].id)));
    qobject_cast<QDoubleSpinBox*>(inputs->cellWidget(i,3))->setValue(i?-2:1);flush();
}
const auto pending=definition_dialog->pending;
definition_dialog->resize(760,500);flush();
auto* scroll=definition_dialog->findChild<QScrollArea*>("propertiesContentScrollArea");
auto* ratio=definition_dialog->findChild<QTableWidget*>("mechanismFlexibleInputs")->cellWidget(1,3);
check(scroll,"Flexible Properties has no shared scrolling content");scroll->ensureWidgetVisible(ratio);flush();
check(scroll->viewport()->rect().contains(ratio->mapTo(scroll->viewport(),ratio->rect().center())),"Flexible input is unreachable in a short Properties window");
if(std::string_view(language)=="cs")check(definition_dialog->grab().save(QString::fromStdWString((directory/"flexible-mechanism-properties.png").wstring())),"Flexible Properties capture failed");
definition_dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
auto& assembly_session=window.workspace_.open_assembly(assembly.document_id)->session;
check(assembly_session.document().mechanisms[0].flexibility.empty()&&!assembly_session.can_undo(),"Flexible input Cancel changed the Assembly");
definition_dialog=open_definition();definition_dialog->pending=pending;
definition_dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!window.properties_dialog_&&assembly_session.document().mechanisms[0].flexibility==pending.flexibility,"Flexible input OK lost its bindings");
check(assembly_session.undo()&&assembly_session.document().mechanisms[0].flexibility.empty()&&assembly_session.redo()&&assembly_session.document().mechanisms[0].flexibility==pending.flexibility,"Flexible input GUI Undo/Redo failed");
window.refresh_tabs();window.refresh_scene();flush();
definition_dialog=open_definition();auto* inputs=definition_dialog->findChild<QTableWidget*>("mechanismFlexibleInputs");
check(inputs->rowCount()==2&&qobject_cast<QDoubleSpinBox*>(inputs->cellWidget(1,3))->value()==-2,"Reopened flexible input Properties lost the ratio");
definition_dialog->pending.flexibility[0].definition_id="missing-definition";
definition_dialog->set_flexible_inputs([&](const std::string&){return std::vector<MechanismDefinitionDialog::FlexibleInput>{{flex.id,flex.input_id,flex.name,flex.kind}};});
check(qobject_cast<QComboBox*>(inputs->cellWidget(0,1))->currentText()==settings.qt_translations.value("Missing flexible input"),"A reused input ID silently rebound to a different Part definition");
definition_dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();definition_dialog=open_definition();
const auto unchanged=assembly_session.revision();definition_dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(assembly_session.revision()==unchanged,"Unchanged flexible input Properties created Undo");
assembly_session.document().save(assembly_file);check(assembly::AssemblyDocument::load(assembly_file,{},false).mechanisms[0].flexibility==pending.flexibility,"Flexible GUI native reopen lost bindings");
auto* view=window.viewer_;const auto nominal_scene=view->mesh().vertices;
const auto native_before=assembly_session.document().serialized();const auto assembly_revision=assembly_session.revision();
window.findChild<QAction*>("prepareMechanismAction")->trigger();flush();
auto* controller=MechanismMotionController::find(&window);
if(controller&&!controller->active())std::cerr<<"Flexible mechanism prepare: "<<controller->status().toStdString()<<'\n';
check(controller&&controller->active()&&view->deformation_active()&&view->rigid_motion_active(),"Combined flexible mechanism did not prepare");
// Set an explicit camera: the previous Part test deliberately uses a tilted
// frame. Screen angles are only comparable with native angles face-on.
view->set_camera_frame({0,0,500},{0,0,-1},{0,1,0},viewer::ProjectionMode::Orthographic,32,45);flush();
const auto mouse=[&](QEvent::Type type,QPointF p,Qt::MouseButton button,Qt::MouseButtons buttons){QMouseEvent event(type,p,view->mapToGlobal(p.toPoint()),button,buttons,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();};
const auto inspect_joint=[&](const std::string& id) {
    auto* item=row("mechanism-joint",id);pick(item);flush();
    check(!view->motion_control_handle_position(),"Single joint selection exposed a lever");
    const auto at=tree->visualItemRect(item).center();
    for(auto type:{QEvent::MouseButtonDblClick,QEvent::MouseButtonRelease}) {
        QMouseEvent event(type,at,tree->viewport()->mapToGlobal(at),Qt::LeftButton,
            type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(tree->viewport(),&event);flush();
    }
    check(!window.properties_dialog_&&view->motion_control_handle_position(),
        "Explicit joint inspection did not expose its motion lever");
};
for(int i=0;i<2;++i) {
    controller->reset();inspect_joint(mechanism.joints[i].id);
    // The explicit face-on camera places the zero pivot at the viewport centre.
    const QPointF center{view->width()/2.,view->height()/2.};
    for(double scale:{.5,2.}){
        view->navigate_camera({},QQuaternion{},std::log(scale),center);flush();
        auto lever=view->motion_control_handle_position();
        check(lever&&std::abs(QLineF(*lever,center).length()-84.)<.01,"Inspection lever resized during zoom");
    }
    const auto start=*view->motion_control_handle_position();
    const auto vector=start-center;const double requested=70*std::numbers::pi/180.;
    const auto target=center+QPointF(vector.x()*std::cos(requested)-vector.y()*std::sin(requested),vector.x()*std::sin(requested)+vector.y()*std::cos(requested));
    const auto before_image=view->grabFramebuffer();const auto before_vertices=view->mesh().vertices;
    const auto uploads=view->property("gpuMeshUploadCount").toULongLong();
    mouse(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);mouse(QEvent::MouseMove,target,Qt::NoButton,Qt::LeftButton);
    const auto reached=*view->motion_control_handle_position()-center;
    const auto native_angle=controller->joint_coordinate(mechanism.joints[i].id);
    const double stop=(i?20.:40.)*std::numbers::pi/180.;
    check(native_angle&&std::abs(*native_angle+stop)<1e-10,"Purple joint control escaped the Part's signed flexibility limit");
    const QPointF expected{vector.x()*std::cos(stop)-vector.y()*std::sin(stop),vector.x()*std::sin(stop)+vector.y()*std::cos(stop)};
    // View projection is float-valued; bound its screen-coordinate rounding
    // independently of the double-precision native coordinate check above.
    const auto pixels=8*std::numeric_limits<float>::epsilon()*std::max(view->width(),view->height());
    check(std::hypot(reached.x()-expected.x(),reached.y()-expected.y())<pixels,"Purple control does not display its exact native stop");
    check(view->mesh().vertices!=before_vertices&&view->grabFramebuffer()!=before_image,"Flexible gesture did not deform and display the Part");
    check(view->property("gpuMeshUploadCount").toULongLong()==uploads,"Flexible gesture rebuilt complete scene buffers");
    QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(view,&escape);flush();
    mouse(QEvent::MouseButtonRelease,target,Qt::LeftButton,Qt::NoButton);
    check(view->mesh().vertices==before_vertices&&view->grabFramebuffer()==before_image,"Flexible mechanism Escape lost accepted geometry or rendering");
}
check(assembly_session.document().serialized()==native_before&&assembly_session.revision()==assembly_revision&&
    window.workspace_.open_part(source_id)->session.document().serialized()==part_before&&window.workspace_.open_part(source_id)->session.revision()==part_revision,
    "Flexible mechanism interaction changed native construction or source Part");
if(std::string_view(language)=="cs") {
    auto& source_session=window.workspace_.open_part(source_id)->session;
    auto changed=source_session.document();changed.flexibility[0].name="Changed during preview";source_session.commit_metadata(changed);
    QElapsedTimer idle;idle.start();
    while(view->deformation_active()&&idle.elapsed()<1000){flush();QThread::msleep(5);}
    check(!controller->active()&&!view->deformation_active()&&!view->rigid_motion_active()&&view->mesh().vertices==nominal_scene,
        "Changed Part did not retire the combined preview and restore the ordinary scene");
    check(source_session.undo()&&source_session.document().serialized()==part_before,"Part source edit Undo lost the native definition");
    check(!controller->active(),"Part Undo revived stale mechanism preparation");
    window.findChild<QAction*>("prepareMechanismAction")->trigger();flush();
    controller=MechanismMotionController::find(&window);
    check(controller&&controller->active()&&view->deformation_active(),"Explicit preparation after Part repair failed");
}
window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Assembly);flush();
check(!view->deformation_active()&&!view->rigid_motion_active()&&view->mesh().vertices==nominal_scene,"Leaving mechanisms did not restore ordinary nominal geometry");
if(std::string_view(language)=="cs") {
    auto hidden=assembly_session.document();hidden.components[1].visible=false;assembly_session.commit(hidden);
    window.refresh_scene();flush();const auto hidden_scene=view->mesh().vertices;
    window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Mechanisms);flush();
    if(const auto* active=window.workspace_.open_assembly(window.workspace_.active_document_id());active&&!active->session.document().mechanisms.empty())
        window.activate_mechanism(active->session.document().mechanisms.front().id);flush();
    window.findChild<QAction*>("prepareMechanismAction")->trigger();flush();controller=MechanismMotionController::find(&window);
    check(controller&&controller->active()&&view->deformation_active(),"Hidden flexible member blocked the visible mechanism");
    view->set_camera_frame({0,0,500},{0,0,-1},{0,1,0},viewer::ProjectionMode::Orthographic,32,45);flush();
    const auto hidden_path=assembly::InstancePath{}.child(hidden.components[1].occurrence_id).encoded();
    check(std::ranges::none_of(view->mesh().triangle_references,[&](const auto& face){return face.instance_path.get().starts_with(hidden_path);}),"Hidden flexible member became visible");
    inspect_joint(mechanism.joints[0].id);
    const QPointF center{view->width()/2.,view->height()/2.};
    const auto start=*view->motion_control_handle_position();
    const auto vector=start-center;const double requested=70*std::numbers::pi/180.;
    const auto target=center+QPointF(vector.x()*std::cos(requested)-vector.y()*std::sin(requested),vector.x()*std::sin(requested)+vector.y()*std::cos(requested));
    mouse(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);mouse(QEvent::MouseMove,target,Qt::NoButton,Qt::LeftButton);
    const auto coordinate=controller->joint_coordinate(mechanism.joints[0].id);
    if(!coordinate||std::abs(*coordinate+40*std::numbers::pi/180.)>=1e-10)
        std::cerr<<"Hidden flexible coordinate="<<coordinate.value_or(999)<<" expected="<<-40*std::numbers::pi/180.<<'\n';
    check(coordinate&&std::abs(*coordinate+40*std::numbers::pi/180.)<1e-10,"Hidden flexible input lost its native stop");
    mouse(QEvent::MouseButtonRelease,target,Qt::LeftButton,Qt::NoButton);
    window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Assembly);flush();
    check(view->mesh().vertices==hidden_scene&&!view->deformation_active(),"Hidden flexible preview did not restore its ordinary scene");
    check(assembly_session.undo()&&assembly_session.document().serialized()==native_before,"Hidden flexible member Undo changed its definition");
    window.refresh_scene();flush();
    auto& source_session=window.workspace_.open_part(source_id)->session;
    auto hidden_body=source_session.document();auto body_visibility=*hidden_body.body_history.find(flex.body_id);
    body_visibility.visible=false;hidden_body.body_history.update_body(std::move(body_visibility));
    source_session.commit_metadata(hidden_body);window.refresh_scene();flush();const auto hidden_body_scene=view->mesh().vertices;
    // Part Body visibility is an editing-view state. The Assembly's already
    // calculated source still contains this material and must still deform it.
    check(std::ranges::any_of(view->mesh().triangle_references,[&](const auto& face){return face.owner_id==feature.id;}),"Part editing visibility changed the Assembly's material source");
    window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Mechanisms);flush();
    if(const auto* active=window.workspace_.open_assembly(window.workspace_.active_document_id());active&&!active->session.document().mechanisms.empty())
        window.activate_mechanism(active->session.document().mechanisms.front().id);flush();
    window.findChild<QAction*>("prepareMechanismAction")->trigger();flush();controller=MechanismMotionController::find(&window);
    check(controller&&controller->active()&&view->deformation_active(),"Part editing visibility blocked the Assembly's flexible material");
    view->set_camera_frame({0,0,500},{0,0,-1},{0,1,0},viewer::ProjectionMode::Orthographic,32,45);flush();
    inspect_joint(mechanism.joints[0].id);
    const auto body_start=*view->motion_control_handle_position();const auto body_vector=body_start-center;
    const auto body_target=center+QPointF(body_vector.x()*std::cos(requested)-body_vector.y()*std::sin(requested),body_vector.x()*std::sin(requested)+body_vector.y()*std::cos(requested));
    mouse(QEvent::MouseButtonPress,body_start,Qt::LeftButton,Qt::LeftButton);mouse(QEvent::MouseMove,body_target,Qt::NoButton,Qt::LeftButton);
    const auto body_coordinate=controller->joint_coordinate(mechanism.joints[0].id);
    check(body_coordinate&&std::abs(*body_coordinate+40*std::numbers::pi/180.)<1e-10,"Hidden flexible Body lost its stop");
    mouse(QEvent::MouseButtonRelease,body_target,Qt::LeftButton,Qt::NoButton);
    window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Assembly);flush();
    check(view->mesh().vertices==hidden_body_scene&&!view->rigid_motion_active(),"Hidden Body did not restore its rigid context");
    check(source_session.undo()&&source_session.document().serialized()==part_before,"Hidden Body Undo lost the native Part definition");window.refresh_scene();flush();
}
check(kernel::body_calculation_count.load()==calculations,"Flexible mechanism prepared or dragged through material calculation");
assembly_session.mark_saved();std::cout<<"Flexible mechanism "<<language<<": two repeated Part inputs, Properties/Cancel/OK/reopen, signed stops, actual gestures/Escape, source immutability and ordinary-mode restoration passed\n";
