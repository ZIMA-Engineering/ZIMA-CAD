auto doc=test::print_bracket();
kernel::OcctKernel engine;
const auto path=directory/"bracket.prtz";
doc.save(path,workspace::calculate_part_with_resolved_references(engine,doc));
window.resize(1560,1000);window.show();
check(window.open_document_path(QString::fromStdString(document::path_to_utf8(path))),"Cannot open print fixture");
flush();window.activate_body({});flush();
auto& session=window.workspace_.open_part(doc.document_id)->session;
QTreeWidgetItem* cam_root{};
for(QTreeWidgetItemIterator it(window.tree_);*it;++it)
    if((*it)->data(0,Qt::UserRole+3)=="part-cam-group"){cam_root=*it;break;}
check(cam_root,"Missing CAM");
window.activate_assembly_group(cam_root);flush();
const auto revision=session.revision();
const auto fire=[&](const char* key){
    auto* a=window.findChild<QAction*>(key);
    check(a&&a->isEnabled(),key);
    a->trigger();flush();
};
const auto current=[&]{
    auto* form=dynamic_cast<ui::PropertiesSubWindow*>(window.properties_dialog_);
    check(form&&form->isVisible(),"Expected a properties subwindow");
    return form;
};
const auto ok=[&]{
    current()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    check(!window.properties_dialog_,"Print setup did not commit");
};
const auto node=[&](const QString& role,int index=0)->QTreeWidgetItem*{
    for(QTreeWidgetItemIterator it(window.tree_);*it;++it)
        if((*it)->data(0,Qt::UserRole+3)==role&&index--==0)return *it;
    return nullptr;
};
const auto activate=[&](const QString& role,int index=0){
    auto* item=node(role,index);check(item,"Missing print row");
    window.tree_->itemDoubleClicked(item,0);flush();
};
fire("createPrintAction");current()->reject();flush();
check(session.revision()==revision&&!node("print-study"),"Cancelled print was saved");
fire("createPrintAction");ok();
check(node("print-study")&&node("print-study")->parent()==node("part-cam-group")&&!node("print-plate"),"Print tree setup");
check(!window.findChild<QAction*>("printPlaybackAction")->isEnabled(),"Player available without printer");
fire("printSettingsAction");
current()->findChild<QSpinBox*>("printFeed")->setValue(92);ok();
check(session.document().print_studies.front().defaults.feed_percent==92&&!node("print-simulation")&&!node("print-plate"),
    "Missing independent printer settings");
const auto preset_revision=session.revision();
fire("printSettingsAction");ok();check(session.revision()==preset_revision,"Unchanged defaults created Undo");
fire("printPlateAction");
auto* origin=current()->findChild<QPushButton*>("containerDefaultOriginButton");
check(origin&&origin->isEnabled(),"Plate is missing the shared origin control");origin->click();flush();
ok();
auto row=[&]()->const document::PrintStudy&{return session.document().print_studies.at(0);};
check(node("print-plate")&&row().plate&&document::placement_references_use_whole_origin(row().plate->references),"Plate lost whole origin");
const auto original=row();
activate("print-plate");
auto* placement=current()->findChild<QTableWidget*>("printPlacementReferences");
auto* eye=placement&&placement->cellWidget(0,4)?placement->cellWidget(0,4)->findChild<QToolButton*>():nullptr;
check(eye,"Missing plate reference inspection");eye->click();flush();
check(window.primitive_reference_dialog_&&eye->isChecked(),"Inspection did not select a reference");
current()->reject();flush();check(row()==original,"Cancel changed references");
window.undo_action_->trigger();flush();check(!row().plate,"Undo plate");
window.redo_action_->trigger();flush();check(row()==original,"Redo plate");
window.undo_action_->trigger();flush();
activate("print-study");fire("printPlateAction");ok();
check(row().plate&&row().plate->references.empty()&&std::abs(row().plate->z+26.)<1.e-5,"Bed not under the solid");
const auto has_color=[&](const char* hex){return std::ranges::any_of(window.viewer_->mesh().edges,[&](const auto& e){return e.color==hex;});};
check(has_color("#43CBE7"),"Missing bed in main scene");
const auto before=session.revision();
activate("print-plate");ok();check(session.revision()==before,"Unchanged plate created undo");
fire("printFilamentAction");current()->findChild<QComboBox*>("printFilament")->setCurrentIndex(1);
current()->reject();flush();check(row().filament=="PLA","Cancel changed filament");
fire("printSupportsAction");ok();
const auto wait_for=[&](auto predicate,const char* error){
    QElapsedTimer clock;clock.start();
    while(!predicate()&&clock.elapsed()<(qEnvironmentVariableIsSet("ZIMA_VERIFY_PRINT_MACHINE")?90000:15000)){flush();QThread::msleep(5);}
    flush();
    if(!predicate()){
        window.grab().save(QString::fromStdString(document::path_to_utf8(directory/"failed.png")));
        std::cerr<<error<<" - "<<window.state_->text().toStdString()<<std::endl;
    }
    check(predicate(),error);
};
wait_for([&]{return has_color("#FF9D37");},"Missing support preview");
check(node("print-supports")&&!window.properties_dialog_,"Supports launched a player");
window.grab().save(QString::fromStdString(document::path_to_utf8(directory/"setup.png")));
const auto playable=[&]{return window.findChild<QAction*>("printPlaybackAction")->isEnabled();};
const auto calculate=[&]{
    fire("createPrintSimulationAction");
    wait_for(playable,"Simulation was not calculated");
    check(!window.properties_dialog_,"Calculation opened the player");
};
calculate();
check(row().simulations.size()==1&&node("print-simulation")->parent()==node("print-study")&&
      row().simulations.front().feed_percent==92,"Missing simulation or defaults");
activate("print-study");
fire("printSettingsAction");
current()->findChild<QDoubleSpinBox*>("printHeight")->setValue(.20);
current()->findChild<QSpinBox*>("printFeed")->setValue(70);ok();
calculate();
const auto both=row();
check(both.simulations.size()==2&&both.simulations[0].id!=both.simulations[1].id&&
      both.simulations[0].height==.25&&both.simulations[1].height==.20,"Simulation variants not independent");
const auto saved=directory/"print-studies.prtz";
session.document().save(saved,session.calculated_boundaries());
check(document::PartDocument::load(saved).print_studies==session.document().print_studies,"Print settings lost on disk");
window.undo_action_->trigger();flush();check(row().simulations.size()==1,"Undo simulation");
window.redo_action_->trigger();flush();check(row()==both,"Redo simulation");
activate("print-simulation",1);
check(node("print-simulation",1)->font(0).bold()&&!node("print-simulation")->font(0).bold(),"Wrong active simulation in Tree");
fire("printSettingsAction");
check(current()->findChild<QSpinBox*>("printFeed")->value()==70,"Wrong active printer");
current()->findChild<QSpinBox*>("printFeed")->setValue(80);current()->reject();flush();
check(row()==both,"Printer settings leaked from Cancel");
activate("print-simulation");
window.grab().save(QString::fromStdString(document::path_to_utf8(directory/"simulations.png")));
const auto stored=session.revision();
fire("printSettingsAction");ok();check(session.revision()==stored,"Unchanged printer settings created Undo");
const auto open_player=[&]{
    if(!playable())calculate();
    fire("printPlaybackAction");
    wait_for([&]{return window.properties_dialog_&&window.properties_dialog_->objectName()=="printDialog";},"Missing print player");
    return current();
};
auto* dialog=open_player();
dialog->grab().save(QString::fromStdString(document::path_to_utf8(directory/"player.png")));
check(dialog->findChild<QLabel*>("printAssignedMachine")&&!dialog->findChild<QComboBox*>("printPrinter"),"Player must have a fixed printer");
auto* view=dialog->findChild<QOpenGLWidget*>("printPreview");
auto* export_button=window.findChild<QAction*>("printExportAction");
auto* machine=dialog->findChild<QCheckBox*>("printMachine");
auto* layer=dialog->findChild<QSpinBox*>("printLayer");
auto* timeline=dialog->findChild<QSlider*>("printTimeline");
auto* play=dialog->findChild<QAction*>("printPlayAction");
auto* pause=dialog->findChild<QAction*>("printPauseAction");
auto* stop=dialog->findChild<QAction*>("printStopAction");
check(view&&export_button&&layer&&machine&&timeline&&play&&pause&&stop,"Missing print control");
check(!export_button->isEnabled()&&layer->value()==208,"Ready job not available");
if(view->isValid()){
    auto capture=[&](const char* title){
        auto image=view->grabFramebuffer().convertToFormat(QImage::Format_RGB32);
        check(!image.isNull(),"No print framebuffer");
        image.save(QString::fromStdString(document::path_to_utf8(directory/title)));
        int part=0,support=0;
        for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){
            auto pixel=image.pixel(x,y);
            if(qGreen(pixel)>100&&qRed(pixel)<60&&qBlue(pixel)>90&&qGreen(pixel)>qBlue(pixel))++part;
            if(qRed(pixel)>110&&qGreen(pixel)>60&&qBlue(pixel)<105&&qRed(pixel)>qGreen(pixel))++support;
        }
        check(part>100&&support>100,"Part or support deposits missing");
    };
    capture("rig.png");
    machine->click();flush();capture("roads.png");
}
play->trigger();QThread::msleep(110);flush();
check(pause->isEnabled()&&timeline->value()>0&&timeline->value()<1000,"Playback did not advance");
pause->trigger();flush();
check(play->isEnabled()&&!pause->isEnabled(),"Cannot pause");
stop->trigger();flush();check(timeline->value()==0,"Cannot reset");
timeline->setValue(550);flush();check(layer->value()>1&&layer->value()<208,"Seek did not change layer");
layer->setValue(42);flush();check(layer->value()==42&&timeline->value()<550,"Layer seek lost its endpoint");
QTemporaryDir output;
check(output.isValid(),"Missing output directory");
const auto file=std::filesystem::path(output.filePath("bracket.gcode").toStdU16String());
dialog->reject();flush();
check(export_button->isEnabled(),"No standalone export");
choose_file(export_button,file);
QFile data(output.filePath("bracket.gcode"));
check(data.open(QIODevice::ReadOnly),"G-code export failed");
const auto bytes=data.readAll();
check(bytes.count(";LAYER:")==208&&bytes.contains(";TYPE:Bridge")&&bytes.contains(";TYPE:Interface"),"Missing printed features");
check(session.revision()==stored,"Playback modified Part");
activate("print-simulation",1);
dialog=open_player();
check(dialog->findChild<QSpinBox*>("printLayer")->maximum()==260,"Wrong layer count for second printer setup");
dialog->reject();flush();
fire("printSupportsAction");current()->findChild<QCheckBox*>("printSupports")->setChecked(false);ok();
check(!has_color("#FF9D37"),"Stale support geometry");
check(!playable()&&!export_button->isEnabled(),"Stale paths after changing supports");
calculate();check(!export_button->isEnabled(),"Unsupported print exported");
dialog=open_player();
dialog->reject();flush();
PrintWorkspace::simulation(window,both.simulations.back().id,true);flush();
check(row().simulations.size()==1,"Cannot remove simulation");
window.undo_action_->trigger();flush();check(row().simulations==both.simulations,"Undo removal");
activate("part-cam-group");
check(!has_color("#43CBE7"),"Bed leaked outside setup");
window.save_active_document();flush();window.close_document();flush();
check(!window.workspace_.open_part(doc.document_id),"Could not close the original print Part");
check(window.open_document_path(QString::fromStdString(document::path_to_utf8(saved))),"Cannot open the saved print example");
flush();activate("print-simulation",1);
check(PrintWorkspace::active(window)&&PrintWorkspace::active(window)->simulations==both.simulations,"Lost simulation variants after open");
dialog=open_player();
check(dialog->findChild<QSpinBox*>("printLayer")->maximum()==260,"Reopened simulation lost setup");
dialog->reject();flush();
if(const auto id=qEnvironmentVariable("ZIMA_VERIFY_PRINT_MACHINE");!id.isEmpty()){
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PRINT_PROFILE")){
        fire("printFilamentAction");
        current()->findChild<QComboBox*>("printFilament")->setCurrentText("ABS");ok();
        check(!playable()&&!export_button->isEnabled(),"Stale paths after changing material");
    }
    fire("printSettingsAction");
    auto* choice=current()->findChild<QComboBox*>("printPrinter");
    check(choice&&choice->findData(id)>=0,"Missing local machine");
    choice->setCurrentIndex(choice->findData(id));
    ok();
    check(row().simulations.at(1).printer==id.toStdString(),"Optional machine not assigned");
    fire("printFilamentAction");
    auto* materials=current()->findChild<QComboBox*>("printFilament");
    check(materials&&materials->findText("PLA")>=0,"Missing printer materials");
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PRINT_PROFILE"))
        check(materials->count()==2&&materials->findText("PETG")>=0&&materials->findText("ABS")<0&&
              row().simulations.back().width==190&&row().defaults.width==160,"Profile did not constrain printer or filament");
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PRINT_PROFILE")){
        check(materials->currentIndex()==-1&&row().filament=="ABS","Machine silently substituted an incompatible filament");
        materials->setCurrentText("PLA");ok();
    }else{current()->reject();flush();}
    calculate();check(!export_button->isEnabled(),"Preview machine allowed export");
    dialog=open_player();
    view=dialog->findChild<QOpenGLWidget*>("printPreview");
    check(view&&view->isValid(),"No preview context");
    auto end=view->grabFramebuffer();
    dialog->findChild<QSpinBox*>("printLayer")->setValue(12);
    flush();
    auto early=view->grabFramebuffer();
    check(!early.isNull()&&early!=end,"Stationary preview");
    dialog->grab().save(QString::fromStdString(document::path_to_utf8(directory/"motion.png")));
    dialog->reject();flush();
}
if(const auto fixture=qEnvironmentVariable("ZIMA_VERIFY_PRINT_MULTIPLE");!fixture.isEmpty()){
    const auto copy=directory/"six.prtz";
    std::filesystem::copy_file(std::filesystem::path(fixture.toStdU16String()),copy,std::filesystem::copy_options::overwrite_existing);
    check(window.open_document_path(QString::fromStdString(document::path_to_utf8(copy))),"Missing multiple Body fixture");
    flush();window.activate_body({});flush();activate("part-cam-group");
    fire("createPrintAction");
    auto* all=current()->findChild<QCheckBox*>("printAll");
    check(all&&current()->findChild<QTableWidget*>("printBodies")->rowCount()==6,"Missing Bodies");all->click();
    current()->grab().save(QString::fromStdString(document::path_to_utf8(directory/"bodies.png")));
    ok();fire("printPlateAction");ok();
    auto& multi=window.workspace_.open_part(window.workspace_.active_document_id())->session;
    const auto rigid=*PrintWorkspace::active(window);
    check(!rigid.separate&&rigid.bodies.size()==6&&rigid.plate,"Lost in-place Bodies");
    calculate();
    const auto mechanism=directory/"in-place.prtz";
    multi.document().save(mechanism,multi.calculated_boundaries());
    check(document::PartDocument::load(mechanism).print_studies==multi.document().print_studies,"Lost mechanism on disk");
    auto* player=open_player();check(player->findChild<QSpinBox*>("printLayer")->maximum()==26,"Pin height changed");
    player->grab().save(QString::fromStdString(document::path_to_utf8(directory/"mechanism.png")));
    player->reject();flush();
    fire("printBodiesAction");current()->findChild<QComboBox*>("printMode")->setCurrentIndex(1);
    current()->findChild<QPushButton*>("printArrange")->click();flush();
    current()->grab().save(QString::fromStdString(document::path_to_utf8(directory/"arrange.png")));
    ok();
    auto separate=*PrintWorkspace::active(window);
    check(separate.separate&&separate.bodies.front().x!=separate.bodies.back().x,"Layout was not saved");
    const auto before=multi.revision();
    fire("printBodiesAction");ok();check(multi.revision()==before,"Unchanged Body layout created undo");
    window.undo_action_->trigger();flush();check(!multi.document().print_studies.back().separate,"Undo layout");
    window.redo_action_->trigger();flush();check(multi.document().print_studies.back()==separate,"Redo layout");
    activate("print-study");
    window.grab().save(QString::fromStdString(document::path_to_utf8(directory/"layout.png")));
    calculate();
    const auto result=directory/"multi.prtz";
    multi.document().save(result,multi.calculated_boundaries());
    check(document::PartDocument::load(result).print_studies==multi.document().print_studies,"Lost multi-body options");
    window.grab().save(QString::fromStdString(document::path_to_utf8(directory/"separate.png")));
}
std::cout<<"3D print UI checks passed "<<checks<<std::endl;
return 0;
