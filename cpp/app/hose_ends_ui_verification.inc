// The same source appears three times. Its two rotating carriers are
// independent, even when their native Part and construction axis coincide.
{
    session.document().save(file,session.calculated_boundaries());
    auto model=assembly::AssemblyDocument::create_default();
    assembly::PlanarMechanismDefinition m;
    m.name="M1";m.kinematics=assembly::MechanismKinematics::Spatial;
    for(int i=0;i<3;++i) {
        auto c=assembly::AssemblyDocument::create_part_occurrence("H"+std::to_string(i),part.document_id,file,
            session.calculated_boundaries().back());
        c.grounded=i==0;c.visible=i==0;
        m.components.push_back({c.occurrence_id,i==0,false});
        model.components.push_back(c);
    }
    const auto axis=[&](int i) {
        return assembly::MateReference{assembly::MateReferenceKind::Axis,
            assembly::InstancePath{}.child(model.components[i].occurrence_id),part.document_id+":origin","origin:axis:z"};
    };
    for(int i=1;i<=2;++i) {
        assembly::MechanismJoint j;j.name="R"+std::to_string(i);
        j.references=assembly::MechanismReferencePair{axis(i),axis(0)};
        m.joints.push_back(j);
    }
    m.driven_joint_id=m.joints.back().id;m.drive_speed=1;
    model.mechanisms={m};model.synchronize_history();
    const auto path=directory/("hose-ends-"+std::string(lang)+".asmz");model.save(path);
    check(window.open_document_path(QString::fromStdWString(path.wstring())),"Hose mechanism GUI open");flush();
    auto& owner=window.workspace_.open_assembly(model.document_id)->session;
    window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Mechanisms);flush();
    window.activate_mechanism(m.id);flush();
    const auto open=[&] {
        auto* action=window.findChild<QAction*>("defineMechanismAction");
        check(action&&action->isEnabled(),"Hose mechanism editor unavailable");
        action->setData(QString::fromStdString(m.id));action->trigger();flush();
        auto* dialog=dynamic_cast<MechanismDefinitionDialog*>(window.properties_dialog_);
        check(dialog,"No mechanism editor");return dialog;
    };
    for(bool cancel:{true,false}) {
        auto* dialog=open();
        auto* inputs=dialog->findChild<QTableWidget*>("mechanismFlexibleInputs");
        dialog->findChild<QPushButton*>("addFlexibleInput")->click();flush();
        check(inputs->rowCount()==1,"No hose binding");
        auto* drive=qobject_cast<QComboBox*>(inputs->cellWidget(0,2));
        check(drive&&drive->currentText()==settings.qt_translations.value("Moving fittings")&&inputs->isColumnHidden(3),
            "Wrong hose mode");
        if(cancel) {
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(window.properties_dialog_==dialog&&owner.document().mechanisms[0].flexibility.empty(),
                "Incomplete hose association committed");
        }
        for(int i=1;i<=2;++i) {
            auto* target=qobject_cast<QComboBox*>(inputs->cellWidget(0,i+3));
            check(target&&inputs->horizontalHeaderItem(i+3)->text()==settings.qt_translations.value(i==1?"Hose start":"Hose end"),
                "Hose fitting selector missing");
            const int index=target->findData(QString::fromStdString(m.components[i].occurrence_id));
            check(index>0,"Fitting member missing");target->setCurrentIndex(index);flush();
        }
        if(!cancel)if(auto output=qEnvironmentVariable("ZIMA_HOSE_CAPTURES");!output.isEmpty()) {
            dialog->resize(1020,760);flush();
            if(auto* scroll=dialog->findChild<QScrollArea*>("propertiesContentScrollArea"))scroll->ensureWidgetVisible(inputs);
            flush();check(inputs->grab().save(output+"/hose-ends-"+lang+".png"),"No fitting capture");
        }
        dialog->buttons()->button(cancel?QDialogButtonBox::Cancel:QDialogButtonBox::Ok)->click();flush();
        check(!window.properties_dialog_&&owner.document().mechanisms[0].flexibility.size()==(cancel?0:1),"Hose OK or Cancel failed");
    }
    const auto saved=owner.document().mechanisms[0].flexibility;
    check(saved[0].hose_ends&&saved[0].hose_ends->first_occurrence==m.components[1].occurrence_id&&
        saved[0].hose_ends->last_occurrence==m.components[2].occurrence_id,"Wrong fitting IDs");
    check(owner.undo()&&owner.document().mechanisms[0].flexibility.empty()&&owner.redo()&&
          owner.document().mechanisms[0].flexibility==saved,"Hose binding Undo/Redo");
    window.refresh_tabs();window.refresh_scene();flush();
    const auto before=owner.revision();
    auto* edit=open();
    check(edit->pending.flexibility==saved,"Hose binding Properties reopen");
    edit->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    check(owner.revision()==before,"Unchanged hose created Undo");
    owner.document().save(path);
    check(assembly::AssemblyDocument::load(path,{},false).mechanisms[0].flexibility==saved,"Fitting save/reopen");
    const auto computations=kernel::body_calculation_count.load();
    window.findChild<QAction*>("prepareMechanismAction")->trigger();flush();
    auto* player=MechanismMotionController::find(&window);
    if(player&&!player->active())std::cerr<<"Hose motion: "<<player->status().toStdString()<<std::endl;
    check(player&&player->active()&&view->deformation_active(),"Spatial hose preview unavailable");
    check(std::ranges::count_if(player->grips(),[](const auto& g){return g.attached;})==2,"Hose fitting grips missing");
    const auto start=view->mesh().vertices;
    check(player->start_motor()&&player->advance_motor(.5),"Fitting motor did not run");
    for(double elapsed:{1.5,2.5,3.12,3.16,4.5,5.5,6.283185307179586})
        check(player->advance_motor(elapsed),"Fitting rotation stopped at a half turn");
    player->pause_motor();flush();
    check(view->mesh().vertices!=start&&owner.revision()==before&&kernel::body_calculation_count.load()==computations,
        "Rotating a fitting did not twist the display or rebuilt the nominal Part");
    player->reset();flush();
    check(view->mesh().vertices==start&&owner.revision()==before,"Reset retained a turn or edited the source");
    window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Assembly);flush();
    owner.mark_saved();
}
