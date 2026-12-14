// Validate a saved native example through production activation, timer and View.
auto& session=window.workspace_.open_assembly(window.workspace_.active_document_id())->session;
check(session.document().mechanisms.size()==1,"Gear example has no unique mechanism");
const auto definition=session.document().mechanisms.front();
check(definition.joints.size()==2&&definition.couplings.size()==1,"Gear example joint/coupling count changed");
const auto native=session.document().serialized();const auto revision=session.revision();
const auto calculations=kernel::body_calculation_count.load();
auto* mechanismMode=window.findChild<QToolButton*>("mechanismsModeButton");
check(mechanismMode&&mechanismMode->isEnabled(),"Mechanisms mode unavailable");
mechanismMode->click();flush();
check(window.selected_mechanism_id()==definition.id&&session.revision()==revision&&
      kernel::body_calculation_count.load()==calculations,"First mechanism was not activated without recalculation");
auto* create=window.findChild<QAction*>("createMechanismAction");
check(create&&create->isEnabled()&&!window.tools_toolbar_->actions().contains(create)&&
    !window.command_insert_menu_->actions().contains(create),"Create should be available on the group only in this mode");
auto* prepare=window.findChild<QAction*>("prepareMechanismAction");
check(prepare&&prepare->isEnabled(),"Example Prepare action unavailable");prepare->trigger();flush();
auto* motion=window.mechanism_controller(definition.id);
if(motion&&!motion->active())std::cerr<<"Gear preparation: "<<motion->status().toStdString()<<std::endl;
check(motion&&motion->active(),"Native gear example did not prepare");
const auto frame=view->grabFramebuffer();const auto camera=view->camera_state();
// A language-independent preview of the authored pair for Guides / Work examples.
check(frame.save(QString::fromStdWString((directory/"gear-pair.png").wstring())),"Gear preview capture failed");
const auto uploads=view->property("gpuMeshUploadCount").toULongLong();
const auto* vertices=view->mesh().vertices.data();
check(window.grab().save(QString::fromStdWString((directory/"gear-construction.png").wstring())),"Construction capture failed");
check(motion->start_motor(),"Native gear motor failed to start");
for(int step=1;step<=120;++step) {
    const double t=step*.01;
    check(motion->advance_motor(t),"Gear motor step failed");
    const double q=definition.drive_speed*t;
    check(std::abs(*motion->joint_coordinate(definition.joints[0].id)-q)<1e-10&&
        std::abs(*motion->joint_coordinate(definition.joints[1].id)-definition.couplings[0].value*q)<1e-10,
        "Displayed motor violated the gear ratio");
}
motion->pause_motor();flush();
check(view->grabFramebuffer()!=frame,"Native gear motor did not visibly move");
check(window.grab().save(QString::fromStdWString((directory/"gear-moving.png").wstring())),"Motion capture failed");
auto* run=window.findChild<QAction*>("runMechanismMotorAction");
check(run&&run->isEnabled(),"Native gear motor toolbar missing");run->trigger();
QElapsedTimer wait;wait.start();while(wait.elapsed()<150)flush();
check(motion->motor_running(),"Real gear motor timer did not start");run->trigger();flush();
check(!motion->motor_running(),"Gear toolbar did not pause the motor");
motion->reset();flush();
check(std::abs(*motion->joint_coordinate(definition.joints[0].id))<1e-12&&
    std::abs(*motion->joint_coordinate(definition.joints[1].id))<1e-12,"Gear motor Reset drifted");
check(view->camera_state()==camera&&view->mesh().vertices.data()==vertices&&
    view->property("gpuMeshUploadCount").toULongLong()==uploads,"Motor rebuilt its source mesh or moved the camera");
window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Assembly);flush();
check(!view->rigid_motion_active(),"Gear motion remained active outside Mechanisms");
check(session.document().serialized()==native&&session.revision()==revision&&
    kernel::body_calculation_count.load()==calculations,"Gear GUI motion changed native data or calculated geometry");
std::cout<<"Native gear example: activation, 120 signed ratio steps, visible motion, real timer Start/Pause, Reset, camera, mesh and native-state invariants passed"<<std::endl;
return 0;
