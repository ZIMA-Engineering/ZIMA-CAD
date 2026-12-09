// Author an exact spatial bearing pair, screw guide and rigid tool through the
// same shared controls. A reversed support order must still offer adoption.
auto spatial_doc=slider_fixture.document;spatial_doc.document_id=kernel::make_stable_id();spatial_doc.mechanisms.clear();spatial_doc.components.resize(1);
for(int i=1;i<5;++i) {
    auto c=spatial_doc.components[0];c.occurrence_id=kernel::make_stable_id();c.grounded=false;c.name="Spatial "+std::to_string(i);
    c.placement.x=i==3?17:i*30.;if(i==4)c.placement.y=20;spatial_doc.components.push_back(c);
}
const auto spatial_ref=[&](std::size_t i,const char* key) {
    const auto& c=spatial_doc.components[i];return assembly::MateReference{std::string_view(key).starts_with("origin:plane")?assembly::MateReferenceKind::Face:assembly::MateReferenceKind::Axis,
        assembly::InstancePath{}.child(c.occurrence_id),c.source_document_id+":origin",key};
};
assembly::ComponentPlacementReference stroke{assembly::MateKind::PlaneCoincident,spatial_ref(3,"origin:plane:yz"),spatial_ref(0,"origin:plane:yz")};
stroke.offset=17;stroke.lower_limit=5;stroke.upper_limit=25;spatial_doc.components[3].placement_references={stroke};spatial_doc.synchronize_history();
const auto spatial_file=motion_directory/(std::string("author-spatial-")+language+".asmz");spatial_doc.save(spatial_file);
check(window.open_document_path(QString::fromStdWString(spatial_file.wstring())),"Spatial authoring fixture did not open");flush();
window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Mechanisms);flush();
    if(const auto* active=window.workspace_.open_assembly(window.workspace_.active_document_id());active&&!active->session.document().mechanisms.empty())
        window.activate_mechanism(active->session.document().mechanisms.front().id);flush();tree->clearSelection();dialog=launch();
dialog->findChild<QComboBox*>("mechanismKinematics")->setCurrentIndex(1);flush();
std::vector<std::string> spatial_paths;
for(std::size_t i=0;i<5;++i) {
    spatial_paths.push_back(assembly::InstancePath{}.child(spatial_doc.components[i].occurrence_id).encoded());
    members=dialog->findChild<QTableWidget*>("mechanismMembers");field(members,int(i),2);tree_pick(row("part-occurrence",spatial_paths.back()));
}
check(dialog->pending.components.size()==5&&dialog->pending.components[0].grounded,"Spatial members did not retain grounding");
for(int i=1;i<=3;++i) {
    dialog->findChild<QPushButton*>(i==3?"addPrismaticJoint":"addRevoluteJoint")->click();flush();
    tree_pick(origin_row(spatial_paths[0],"origin:axis:x"));supports=dialog->findChild<QTableWidget*>("mechanismSupports");
    field(supports,1,2);tree_pick(origin_row(spatial_paths[i],"origin:axis:x"));
}
auto* coordinate=dialog->findChild<QComboBox*>("mechanismCoordinate");check(coordinate->count()==2,"Reversed spatial support order hid the bounded coordinate");coordinate->setCurrentIndex(1);flush();
check(dialog->pending.joints[2].coordinate_reference==assembly::PlacementReferenceBinding{spatial_doc.components[3].occurrence_id,stroke.id}&&
    !dialog->findChild<QDoubleSpinBox*>("mechanismLower")->isEnabled()&&dialog->findChild<QDoubleSpinBox*>("mechanismLower")->value()==5&&dialog->findChild<QDoubleSpinBox*>("mechanismUpper")->value()==25,"Spatial adoption changed or unlocked its native limits");
dialog->findChild<QPushButton*>("addFixedJoint")->click();flush();
tree_pick(row("part-occurrence",spatial_paths[2]));supports=dialog->findChild<QTableWidget*>("mechanismSupports");field(supports,1,2);tree_pick(row("part-occurrence",spatial_paths[4]));
check(dialog->pending.joints.back().references->first.instance_path.occurrence_ids==std::vector{spatial_doc.components[2].occurrence_id}&&
    dialog->pending.joints.back().references->second.instance_path.occurrence_ids==std::vector{spatial_doc.components[4].occurrence_id},"Fix parts together did not accept whole-component Tree partners");
drive=dialog->findChild<QComboBox*>("mechanismDrive");check(drive->count()==4,"Rigid attachment appeared as a driven coordinate");drive->setCurrentIndex(1);
dialog->findChild<QPushButton*>("addRotationCoupling")->click();flush();
auto* coupling_table=dialog->findChild<QTableWidget*>("mechanismCouplings");
const auto select_joint=[&](int r,int col,int joint_index) {
    auto* choice=qobject_cast<QComboBox*>(coupling_table->cellWidget(r,col));check(choice,"Coupling partner missing");
    const int index=choice->findData(QString::fromStdString(dialog->pending.joints[joint_index].id));check(index>0,"Coupling offered the wrong joint kinds");choice->setCurrentIndex(index);
};
select_joint(0,1,0);select_joint(0,2,1);qobject_cast<QDoubleSpinBox*>(coupling_table->cellWidget(0,3))->setValue(-2);
dialog->findChild<QPushButton*>("addScrewCoupling")->click();flush();select_joint(1,1,0);select_joint(1,2,2);
qobject_cast<QDoubleSpinBox*>(coupling_table->cellWidget(1,3))->setValue(5);
auto spatial_definition=dialog->pending;dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!window.properties_dialog_,"Complete spatial mechanism failed OK");
auto& spatial_session=window.workspace_.open_assembly(spatial_doc.document_id)->session;
assembly::PreparedSpatialMotion spatial_motion(spatial_session,spatial_definition.id);
check(spatial_motion.move_joint(spatial_session,0,std::numbers::pi).valid(),"GUI-authored spatial screw/ratio failed preparation");
check(std::abs(spatial_motion.coordinate(1)+2*std::numbers::pi)<1e-10&&std::abs(spatial_motion.coordinate(2)-19.5)<1e-8,"GUI-authored spatial coupling changed sign, phase or lead");
const auto nominal_tool=spatial_motion.definition().bodies[2].construction.inverse()*spatial_motion.definition().bodies[4].construction;
const auto moved_tool=spatial_motion.body_poses()[2].inverse()*spatial_motion.body_poses()[4];
test::motion_fixture::near(moved_tool.translation,nominal_tool.translation,"GUI-authored rigid tool detached");
spatial_session.document().save(spatial_file);check(assembly::AssemblyDocument::load(spatial_file).mechanisms==std::vector{spatial_definition},"Spatial GUI definition lost native fields on reopen");
window.findChild<QAction*>("prepareMechanismAction")->trigger();flush();
check(view->rigid_motion_active()&&!view->motion_node_positions().empty(),"Spatial GUI definition did not install its View controls");
auto* spatial_joint=row("mechanism-joint",{});check(spatial_joint,"Spatial joint Tree row missing");
tree_pick(spatial_joint);check(!view->motion_control_handle_position(),"Single spatial joint selection exposed its lever");
click(tree->viewport(),tree->visualItemRect(spatial_joint).center(),true);
check(view->motion_control_handle_position().has_value(),"Spatial joint double-click did not expose its lever");
window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Assembly);flush();check(!view->rigid_motion_active()&&view->transient_edges().empty(),"Spatial helpers remained outside Mechanisms");
window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Mechanisms);flush();
    if(const auto* active=window.workspace_.open_assembly(window.workspace_.active_document_id());active&&!active->session.document().mechanisms.empty())
        window.activate_mechanism(active->session.document().mechanisms.front().id);flush();
dialog=launch(spatial_definition.id);coupling_table=dialog->findChild<QTableWidget*>("mechanismCouplings");
button(coupling_table,1,5);check(dialog->pending.couplings.size()==1,"Coupling deletion did not remove one row");dialog->reject();flush();
check(spatial_session.document().mechanisms==std::vector{spatial_definition},"Coupling Cancel changed its saved definition");
std::cout<<"Spatial authoring language="<<language<<": reversed supports, bounded coordinate, whole-component rigid attachment, signed ratio, screw lead, save/reopen, prepare and Cancel passed\n";
