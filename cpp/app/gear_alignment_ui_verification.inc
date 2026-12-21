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
    if(i)part.placement={40,0,0,0,0,5};
    model.components.push_back(part);
}
model.synchronize_history();model.save(file);
window.resize(1500,1000);window.show();flush();
check(window.open_document_path(QString::fromStdWString(file.wstring())),"Opening the gear pair failed");flush();
auto& session=window.workspace_.open_assembly(model.document_id)->session;
auto* view=window.viewer_;view->fit_all();flush();
const auto start=session.revision();
auto launch=[&]{
    auto* action=window.findChild<QAction*>("alignGearTeethAction");
    check(action&&action->isEnabled(),"Missing gear alignment command");action->trigger();flush();
    auto* dialog=dynamic_cast<GearAlignmentDialog*>(window.properties_dialog_);
    check(dialog,"No alignment dialog");return dialog;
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
        std::cerr<<"Picked "<<row<<" "<<window.properties_dialog_->findChild<QTableWidget*>("gearFlanks")->item(row,2)->text().toStdString()<<std::endl;
        return;
    }
    std::cerr<<"Triangles "<<matches<<" candidates "<<candidates<<" matching "<<offered<<std::endl;
    throw std::runtime_error("No pickable tooth flank on gear "+std::to_string(row+1));
};
auto* dialog=launch();
click(0);click(1);
auto* table=dialog->findChild<QTableWidget*>("gearFlanks");
check(table&&dialog->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),"Picking the two named surfaces did not produce contact");
auto* eye=table->cellWidget(0,3)->findChild<QToolButton*>();
check(eye&&eye->isEnabled(),"Missing inspection");eye->click();flush();
table->cellClicked(1,2);dialog->pick(picked[0]);flush();
check(eye->isChecked()&&table->item(1,2)->text().contains("Second"),"Second input accepted the first wheel");
dialog->reject();flush();
check(session.revision()==start&&!session.can_undo(),"Cancel changed the assembly");
auto locked=session.document();
locked.components[1].grounded=true;session.commit(std::move(locked));
const auto protected_revision=session.revision();
dialog=launch();dialog->pick(picked[0]);dialog->pick(picked[1]);
dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
check(window.properties_dialog_==dialog&&session.revision()==protected_revision&&
    session.document().components[1].placement==model.components[1].placement,"Grounded wheel moved");
dialog->reject();flush();check(session.undo(),"Cannot revert grounding");
for(auto* lang:{"en","de","fr","ru","it","pl","cs"}){
    QTemporaryDir tmp;QSettings cfg(tmp.filePath("config.ini"),QSettings::IniFormat);
    cfg.setValue("Application/Language",lang);
    cfg.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));cfg.sync();
    const auto settings=ApplicationSettings::load(tmp.path());
    apply_application_translations(application,settings);
    window.rebuild_application_toolbar();
    dialog=launch();dialog->pick(picked[0]);dialog->pick(picked[1]);flush();
    const auto label=settings.qt_translations.value("Align gear teeth…");
    check(!label.isEmpty()&&window.findChild<QAction*>("alignGearTeethAction")->text()==label,"Missing localized action");
    auto* status=dialog->findChild<QLabel*>("gearAlignmentStatus");
    check(status&&status->text().contains("-5")&&status->text().contains("40"),"Wrong nominal correction in dialog");
    if(std::string_view(lang)!="cs"){dialog->reject();flush();}
}
dialog->grab().save(QString::fromStdWString((directory/"dialog.png").wstring()));
dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
check(!window.properties_dialog_&&session.can_undo(),"Alignment did not commit");
const auto& after=session.document().components;
check(after[0].placement==model.components[0].placement&&std::abs(after[1].placement.rotation_z)<1e-8,"Incorrect alignment");
session.document().save(directory/"Aligned.asmz");
check(assembly::AssemblyDocument::load(directory/"Aligned.asmz",{},false).components[1].placement==after[1].placement,"Reopen changed rotation");
auto aligned=session.revision();
dialog=launch();dialog->pick(picked[0]);dialog->pick(picked[1]);
dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
check(!window.properties_dialog_&&session.revision()==aligned,"Already aligned wheels committed again");
check(session.undo()&&!session.can_undo()&&session.document().components[1].placement==model.components[1].placement&&
    session.redo()&&std::abs(session.document().components[1].placement.rotation_z)<1e-8,"Alignment undo/redo failed");
std::cout<<"Gear flank picking, inspection, languages, Cancel, alignment, reopen, unchanged OK and Undo/Redo passed.\n";
return 0;
