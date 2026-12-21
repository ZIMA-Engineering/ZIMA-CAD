// Exercise the installed example through the same controls as the user.
QTemporaryDir settings_dir;
AssemblyWorkspaceWindow window(settings_dir.path());window.resize(1450,950);window.show();flush();
check(window.open_document_path(file),"Leaf axle did not open");flush();
auto& session=window.workspace_.open_assembly(window.workspace_.active_document_id())->session;
const auto original_definition=session.document().mechanisms.at(0);
const auto& m=original_definition;
check(m.flexibility.size()==4&&m.program&&m.program->steps.size()==3,"Missing leaf axle inputs or program");
window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Mechanisms);
window.activate_mechanism(m.id);flush();
const auto play=[&] {
    auto* run=window.findChild<QAction*>("mechanismPlayerAction");check(run&&run->isEnabled(),"Run program disabled");
    const auto revision=session.revision();const auto calls=kernel::body_calculation_count.load();
    run->trigger();flush();
    auto* player=window.properties_dialog_;
    check(player&&player->findChild<QAction*>("mechanismPlayerPlayAction"),"Missing leaf player");
    auto* start=player->findChild<QAction*>("mechanismPlayerPlayAction");
    start->trigger();
    auto* control=MechanismMotionController::find(&window);auto* view=window.viewer_;
    if(control&&!control->program_running())std::cerr<<"Axle program: "<<control->status().toStdString()<<'\n';
    check(control&&control->program_running()&&view->deformation_active(),"Leaf axle playback failed to start");
    const auto nominal=view->mesh().vertices;
    const auto step=[&](double t,double z) {
        check(control->advance_program(t),"Leaf axle rejected a program target");
        const auto lift=control->joint_coordinate(m.driven_joint_id);
        check(lift&&std::abs(*lift-z)<1e-6,"Program missed the axle stroke");
        if(z==0)return;
        const auto& mesh=view->mesh();
        for(const auto& input:m.flexibility) {
            const auto path=assembly::InstancePath{}.child(input.occurrence_id).encoded();
            bool bent=false;
            for(std::size_t i=0;i<mesh.triangle_references.size()&&!bent;++i) {
                if(!mesh.triangle_references[i].instance_path.get().starts_with(path))continue;
                for(int k=0;k<3;++k) {
                    const auto n=mesh.triangles[3*i+k];
                    if(std::abs(nominal[n].x)>119&&std::abs(mesh.vertices[n].z-nominal[n].z+z)<.5)bent=true;
                }
            }
            check(bent,"An outer attachment did not compensate for the lift");
        }
    };
    step(1.,10);player->findChild<QAction*>("mechanismPlayerPauseAction")->trigger();check(control->program_paused(),"Pause failed");
    start->trigger();step(2.,20);
    check(view->grabFramebuffer().save(QString::fromStdWString((directory/"leaf-axle-bump.png").wstring())),"Axle capture failed");
    step(5.,-12);step(7.,0);
    check(!control->motor_running(),"Program did not finish");
    player->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
    control->reset();
    check(view->mesh().vertices==nominal&&session.revision()==revision&&kernel::body_calculation_count.load()==calls,
        "Playback failed to restore the pose or changed native geometry");
    control->retire();
};
play();
// Recreate every spring binding and all three steps on a disposable draft.
auto empty=session.document();empty.mechanisms[0].flexibility.clear();empty.mechanisms[0].program.reset();
session.commit(empty);window.refresh_tabs();window.refresh_scene();window.activate_mechanism(m.id);flush();
auto* edit=window.findChild<QAction*>("defineMechanismAction");edit->setData(QString::fromStdString(m.id));edit->trigger();flush();
auto* dialog=dynamic_cast<MechanismDefinitionDialog*>(window.properties_dialog_);
check(dialog,"Leaf mechanism editor missing");
auto* add=dialog->findChild<QPushButton*>("addFlexibleInput");
auto* grid=dialog->findChild<QTableWidget*>("mechanismFlexibleInputs");
for(int i=0;i<4;++i) {
    add->click();flush();check(grid->rowCount()==i+1,"Could not add leaf input");
    auto* joint=qobject_cast<QComboBox*>(grid->cellWidget(i,2));
    check(joint&&joint->currentData()==QString::fromStdString(m.driven_joint_id)&&joint->currentText().contains("mm"),
        "Leaf did not offer the slide in millimetres");
    qobject_cast<QDoubleSpinBox*>(grid->cellWidget(i,3))->setValue(m.flexibility[i].ratio);
}
dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
check(!window.properties_dialog_&&session.document().mechanisms[0].flexibility.size()==4,"Leaf bindings not committed");
window.activate_mechanism(m.id);flush();window.findChild<QAction*>("editMotionProgram")->trigger();flush();
auto* editor=window.findChild<QDialog*>("motionProgramDialog");check(editor,"Motion program editor missing");
for(const auto& s:m.program->steps) {
    editor->findChild<QPushButton*>("programAdd")->click();
    auto* target=editor->findChild<QComboBox*>("programTarget");
    const auto index=target->findData(QString::fromStdString(s.target_id));check(index>=0,"Missing axle target");
    target->setCurrentIndex(index);editor->findChild<QDoubleSpinBox*>("programTiming")->setValue(s.timing);
}
editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
check(!window.properties_dialog_&&session.document().mechanisms[0].program&&session.undo()&&!session.document().mechanisms[0].program&&
    session.redo(),"Axle program OK / Undo / Redo failed");
window.refresh_tabs();window.refresh_scene();window.activate_mechanism(m.id);flush();play();
session.mark_saved();window.close();flush();
std::cout<<"Axle playback, all four end heights, GUI input creation, program authoring, pause, replay and Reset passed\n";
