// Part of verify_assembly_modes_ui. Use two occurrences of the very same
// calculated Part so the occurrence identity is essential to the selection.
std::filesystem::create_directories(directory);
const auto file=directory/"Pair.asmz";
const auto source=directory/"Wheel.prtz";
auto wheel=test::alignment::make_gear(20);
wheel.resolve_constructions();
kernel::OcctKernel engine;
const auto geometry=engine.evaluate_history(wheel.kernel_operations());
wheel.save(source,geometry);
auto model=assembly::AssemblyDocument::create_default();
for(int i:{0,1}){
    auto part=assembly::AssemblyDocument::create_part_occurrence(i?"Second":"First",wheel.document_id,
        source.filename(),document::component_source(wheel,geometry));
    part.grounded=i==0;
    if(i)part.placement={0,0,0,0,0,5};
    else part.placement.x=-40;
    model.components.push_back(part);
}
model.synchronize_history();model.save(file);
window.resize(1500,1000);window.show();flush();
check(window.open_document_path(QString::fromStdWString(file.wstring())),"Opening the gear pair failed");flush();
// Source loading can relocate open documents. Resolve the owner after every UI turn.
auto session=[&]() -> assembly::AssemblySession& {
    auto* opened=window.workspace_.open_assembly(model.document_id);
    check(opened,"Lost the open gear assembly");
    return opened->session;
};
auto* view=window.viewer_;view->fit_all();flush();
const auto start=session().revision();
const auto moving_path=assembly::InstancePath{{model.components[1].occurrence_id}};
auto launch=[&]{
    window.show_component_properties(moving_path.encoded());flush();
    auto* dialog=window.component_placement_dialog_;
    check(dialog&&!window.findChild<QAction*>("alignGearTeethAction"),"Use component placement for gear contact");
    return dialog;
};
auto* dialog=launch();
auto supports=[&]{
    for(int i:{0,1}) {
        const auto key=i?"origin:plane:xy":"origin:axis:z";
        const auto kind=i?assembly::MateReferenceKind::Face:assembly::MateReferenceKind::Axis;
        check(dialog->set_placement_reference(i,true,{kind,moving_path,wheel.document_id+":origin",key},{}),"Cannot pick wheel support");
        check(dialog->set_placement_reference(i,false,{kind,{},model.document_id+":origin",key},{}),"Cannot pick bearing support");
    }
    flush();
    auto* table=dialog->findChild<QTableWidget*>("componentPlacementTable");
    check(table&&table->rowCount()==3,"Missing third placement row");
    table->cellClicked(2,1);flush();
};
std::array<viewer::ViewerCandidate,2> picked;
auto click=[&](int row){
    const auto path=assembly::InstancePath{{model.components[row].occurrence_id}}.encoded();
    const auto& mesh=view->mesh();
    int matches=0,candidates=0,offered=0;
    for(std::size_t i=0;i<mesh.triangle_references.size();++i){
        const auto& ref=mesh.triangle_references[i];
        if(ref.instance_path!=path)continue;
        const auto f=assembly::resolve_tooth_flank(model,wheel,ref);
        if(!f||f->copy!=10*row||!f->right||!f->positive_width)continue;
        ++matches;
        kernel::Vec3 p{};
        for(int j:{0,1,2}) {
            const auto v=mesh.vertices[mesh.triangles[3*i+j]];
            p.x+=v.x/3;p.y+=v.y/3;p.z+=v.z/3;
        }
        view->fit_points({{p.x-10,p.y-10,p.z-10},{p.x+10,p.y+10,p.z+10}});
        flush();
        const QPointF pos(view->width()/2.,view->height()/2.);
        const auto wanted=[&](const auto& c){
            return c.kind==viewer::CandidateKind::Face&&c.instance_path==path&&
                c.owner_id==ref.owner_id&&c.semantic_key==ref.semantic_key;
        };
        const auto options=view->selection_candidates_at(pos);
        candidates+=int(options.size());
        if(!std::ranges::any_of(options,wanted))continue;
        ++offered;
        auto send=[&](QEvent::Type type,Qt::MouseButton button) {
            QMouseEvent event(type,pos,QPointF(view->mapToGlobal(pos.toPoint())),button,
                              type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        };
        send(QEvent::MouseMove,Qt::NoButton);
        for(auto n=options.size();n>0;--n){
            if(view->offered_candidate()&&wanted(*view->offered_candidate()))break;
            send(QEvent::MouseButtonPress,Qt::RightButton);send(QEvent::MouseButtonRelease,Qt::RightButton);
        }
        if(!view->offered_candidate()||!wanted(*view->offered_candidate()))continue;
        picked[row]=*view->offered_candidate();
        send(QEvent::MouseButtonPress,Qt::LeftButton);send(QEvent::MouseButtonRelease,Qt::LeftButton);
        return;
    }
    std::cerr<<"Triangles "<<matches<<" candidates "<<candidates<<" matching "<<offered<<std::endl;
    throw std::runtime_error("No pickable tooth flank on gear "+std::to_string(row+1));
};
supports();
click(1);
check(window.pending_component_placement_index_==2&&!window.pending_component_placement_component_side_,"Tooth input did not advance");
click(0);
auto* table=dialog->findChild<QTableWidget*>("componentPlacementTable");
auto verify_pair=[&]{
    auto value=dialog->pending_value();
    check(value.placement_references.size()==3&&value.placement_references.back().mate_type==assembly::MateKind::GearTeeth&&
          std::abs(value.placement.rotation_z)<1e-8,"Picking two named surfaces did not produce contact");
    check(session().revision()==start,"Preview wrote to the assembly");
};
verify_pair();
const auto eye=[&] {
    auto* cell=table->cellWidget(2,7);
    auto* button=cell?cell->findChild<QToolButton*>():nullptr;
    check(button&&button->isEnabled(),"Missing tooth flank inspection");
    return button;
};
const bool inspected=eye()->isChecked();
eye()->click();flush();
check(eye()->isChecked()!=inspected,"Inspection did not toggle");
eye()->click();flush();
const auto target=dialog->pending_value().placement_references.back().target_reference;
auto incompatible=target;
incompatible.semantic_key.replace(incompatible.semantic_key.rfind("right-flank"),11,"left-flank");
check(dialog->set_placement_reference(2,false,incompatible,{}),"Cannot test opposite flank");
flush();
check(dialog->property("gearMateConflict").toBool()&&
      !dialog->findChild<QLabel*>("componentPlacementError")->text().isEmpty(),
      "Incompatible tooth pair did not report a conflict");
dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
check(window.component_placement_dialog_==dialog&&session().revision()==start,
      "Incompatible tooth pair committed a placement");
check(dialog->set_placement_reference(2,false,target,{}),"Cannot replace incompatible flank");
flush();
check(!dialog->property("gearMateConflict").toBool(),"Conflict remained after replacing the flank");
verify_pair();
table->cellClicked(2,2);
const auto previous=dialog->pending_value().placement_references;
window.accept_component_placement_reference(picked[1]);flush();
check(window.pending_component_placement_index_==2&&dialog->pending_value().placement_references==previous,
    "Target accepted the moving gear");
dialog->reject();flush();
check(session().revision()==start&&!session().can_undo(),"Cancel changed the assembly");
for(auto* lang:{"en","de","fr","ru","it","pl","cs"}){
    QTemporaryDir tmp;QSettings cfg(tmp.filePath("config.ini"),QSettings::IniFormat);
    cfg.setValue("Application/Language",lang);
    cfg.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));cfg.sync();
    const auto settings=ApplicationSettings::load(tmp.path());
    apply_application_translations(application,settings);
    window.rebuild_application_toolbar();
    dialog=launch();supports();window.accept_component_placement_reference(picked[1]);
    window.accept_component_placement_reference(picked[0]);flush();verify_pair();
    const auto label=settings.qt_translations.value("Tooth contact");
    table=dialog->findChild<QTableWidget*>("componentPlacementTable");
    auto* type=qobject_cast<QComboBox*>(table->cellWidget(2,3));
    check(type&&!label.isEmpty()&&type->currentText()==label,"Missing localized tooth contact");
    auto* status=dialog->findChild<QLabel*>("gearAlignmentStatus");
    check(status&&status->text().contains("40"),"Wrong nominal center distance in dialog");
    if(std::string_view(lang)!="cs"){dialog->reject();flush();}
}
dialog->grab().save(QString::fromStdWString((directory/"dialog.png").wstring()));
dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
check(!window.properties_dialog_&&session().can_undo(),"Alignment did not commit");
const auto after=session().document().components;
check(after[0].placement==model.components[0].placement&&std::abs(after[1].placement.rotation_z)<1e-8&&
    session().document().remaining_degrees_of_freedom(after[1].occurrence_id)==0,"Incorrect alignment or mobility");
session().document().save(directory/"Aligned.asmz");
auto reopened=assembly::AssemblyDocument::load(directory/"Aligned.asmz");
reopened.components[1].placement.rotation_z=9;
reopened.calculate_placement_references();
check(reopened.components[1].placement_valid&&std::abs(reopened.components[1].placement.rotation_z)<1e-8&&
    reopened.components[1].placement_references==after[1].placement_references,"Reopen or regeneration lost selected teeth");
auto aligned=session().revision();
dialog=launch();
dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
check(!window.properties_dialog_&&session().revision()==aligned,"Already aligned wheels committed again");
check(session().undo()&&!session().can_undo()&&session().document().components[1].placement==model.components[1].placement&&
    session().redo()&&std::abs(session().document().components[1].placement.rotation_z)<1e-8,"Alignment undo/redo failed");
std::cout<<"Component gear placement, inspection, languages, Cancel, reopen, unchanged OK and Undo/Redo passed.\n";
return 0;
