void verify_component_sets_ui(QApplication& application,AssemblyWorkspaceWindow& window,
                              const std::filesystem::path& directory){
    const auto check=[](bool pass,const char* why){if(!pass)throw std::runtime_error(why);};
    const auto flush=[&]{
        application.processEvents();
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        application.processEvents();
    };
    namespace fs=std::filesystem;
    const auto base=fs::absolute(gui_verification_paths().config/"lib/02-ENGINEERING-TABLES/05-FASTENERS");
    const auto washer=base/"06-WASHERS/01-HEXAGON/FW-ISO7089-M010.0.prtz";
    const auto nut=base/"05-NUTS/01-HEXAGON/01-TYPE1-AB/HN-ISO4032-M10.0.prtz";
    const auto bolt=base/"04-SCREWS/01-HEX-HEAD/03-FULL-AB/HHS-ISO4017-M10x040.prtz";
    workspace::Workspace live;
    live.part_write_error=[base](const fs::path& path)->std::string{
        return path.lexically_normal().generic_string().starts_with(base.generic_string()+"/")?"Read only":"";
    };
    auto model=cs::Assembly::create_default();
    const auto owner=model.document_id;
    const auto file=directory/"sets.asmz";
    model.save(file);
    live.add_assembly(std::move(model),file);
    const auto w=cs::load(live,washer);
    std::array<std::string,3> ids;
    for(auto& id:ids)id=live.insert_open_part(owner,w,"Plate");
    live.activate(owner);live.display_top_level(owner);
    auto& session=live.open_assembly(owner)->session;
    auto current=session.document();
    current.find_occurrence(ids[1])->placement.x=50.;
    current.find_occurrence(ids[2])->placement.y=65.;
    session.commit(std::move(current));
    const auto ports=document::RelationProgram(live.open_part(w)->session.document().relations).routing_ports();
    auto refs=[&](int i){return workspace::occurrence_port(ports[1],assembly::InstancePath{}.child(ids[i])).references;};
    session.document().save(file);
    check(window.open_document_path(QString::fromStdString(document::path_to_utf8(file))),"Set host failed to open");
    flush();
    auto open=[&](bool copy=false){
        auto* button=window.findChild<QAction*>(copy?"copyComponentSetAction":"insertComponentSetAction");
        check(button&&button->isEnabled(),"Set action unavailable");
        button->trigger();flush();
        auto* dialog=dynamic_cast<SetDialog*>(window.findChild<QDialog*>("componentSetDialog"));
        check(dialog&&dialog->isVisible(),"Missing set dialog");
        return dialog;
    };
    const auto finish=[&](SetDialog* dialog,bool accept=true){
        QPointer<QDialog> pending=dialog;
        dialog->buttons()->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
        if(pending)throw std::runtime_error("Set dialog still open: "+
            dialog->findChild<QLabel*>("componentSetStatus")->text().toStdString());
    };
    auto save=[&]{
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        workspace::Workspace cold;
        cold.part_write_error=live.part_write_error;
        return cs::Assembly::load(file,workspace::native_source_resolver(cold));
    };
    auto* dialog=open();
    const auto generated=washer.parent_path()/"FW-ISO7090-generated.prtz";
    dialog->add_file(0,-1,generated);flush();
    auto* top=dialog->findChild<QTableWidget*>("componentSetUpper");
    auto* bottom=dialog->findChild<QTableWidget*>("componentSetLower");
    check(top->rowCount()==1,"Cannot add generated washer before choosing placement");
    auto* rows=qobject_cast<QComboBox*>(top->cellWidget(0,3));
    const auto row=rows->findText("M010.0");
    check(rows->isEnabled()&&row>0,"Missing M10 washer");
    const auto automatic_size=rows->findData(QStringLiteral("__auto_size__"));
    check(automatic_size>=0&&rows->currentIndex()==automatic_size,"Missing automatic washer");
    const auto row_id=rows->itemData(row).toString().toStdString();
    const auto other=rows->findText("M008.0");
    check(other>=0,"Missing M8 washer");
    rows->setCurrentIndex(other);rows->activated(other);flush();
    const int pitch=bottom->y()-top->y();
    dialog->resize(dialog->width(),dialog->height()+200);flush();
    check(top->height()<top->rowHeight(0)*2+top->horizontalHeader()->height()&&bottom->y()-top->y()==pitch,
          "Extra height separated the set stacks");
    dialog->pick(refs(0)[0]);dialog->pick(refs(0)[1]);flush();
    check(rows->currentIndex()==other,"Cylinder changed a manual row");
    rows->setCurrentIndex(automatic_size);rows->activated(automatic_size);flush();
    check(rows->currentText().contains("M010.0"),"Missing automatic M10 washer before grip");
    dialog->findChild<QCheckBox*>("componentSetManual")->click();flush();
    check(rows->currentText().contains("M010.0"),"Grip changed washer size");
    finish(dialog);
    const auto sample=save();
    const auto& layer=sample.component_sets.at(0).sides[0].at(0);
    check(!sample.component_sets[0].unresolved&&cs::source_of(*sample.find_occurrence(layer.occurrence)).row==row_id,
          "Generated washer lost the selected Family row");
    window.findChild<QAction*>("undoAction")->trigger();flush();
    check(save().component_sets.empty(),"Undo generated layer");
    dialog=open();
    dialog->findChild<QCheckBox*>("componentSetManual")->click();
    check(dialog->accepts(refs(0)[0]),"Set rejected bearing face");
    dialog->pick(refs(0)[0]);
    check(dialog->accepts(refs(0)[1]),"Set rejected bore");
    dialog->pick(refs(0)[1]);flush();
    auto* supports=dialog->findChild<QTableWidget*>("componentSetSupports");
    check(supports->isRowHidden(3),"Manual set kept opposite face");
    auto* eye=supports->cellWidget(0,3)->findChild<QAbstractButton*>();
    check(eye&&eye->isEnabled(),"Missing set inspection action");
    eye->click();flush();
    check(dialog->inspected()==std::vector<Ref>{refs(0)[0]},"Set inspection changed reference");
    dialog->add_file(0,-1,generated);dialog->add_file(0,-1,bolt);
    dialog->add_file(1,-1,washer);dialog->add_file(1,-1,nut);flush();
    auto* upper=dialog->findChild<QTableWidget*>("componentSetUpper");
    check(upper->rowCount()==2&&dialog->findChild<QTableWidget*>("componentSetLower")->rowCount()==2,
          "Set did not load library layers");
    auto* automatic=upper->cellWidget(0,6)->findChild<QCheckBox*>();
    check(automatic&&automatic->isChecked(),"Missing automatic length on top bolt");
    automatic->click();flush();
    auto* variants=qobject_cast<QComboBox*>(upper->cellWidget(0,3));
    check(variants&&variants->isEnabled()&&variants->count()>1,"Missing manual bolt rows");
    upper->cellWidget(0,6)->findChild<QCheckBox*>()->click();flush();
    auto* proposed=qobject_cast<QComboBox*>(upper->cellWidget(0,3));
    check(proposed&&!proposed->isEnabled()&&proposed->currentIndex()>0,"Missing automatic row preview");
    const auto suggested=proposed->currentData().toString().toStdString();
    check(qobject_cast<QComboBox*>(upper->cellWidget(1,3))->currentText().contains("M010.0"),
          "Switching screw length changed the automatic washer");
    check(dialog->grab().save(QString::fromStdString(document::path_to_utf8(directory/"set.png"))),"Set capture");
    finish(dialog);
    auto inserted=save();
    check(inserted.component_sets.size()==1&&inserted.components.size()==7&&!inserted.component_sets[0].unresolved,
          "Set did not survive Save");
    const auto& screw=inserted.component_sets.at(0).sides[0].at(1);
    check(cs::source_of(*inserted.find_occurrence(screw.occurrence)).row==suggested,"Preview differed from saved row");
    dialog=open(true);
    dialog->pick(refs(1)[1]);dialog->pick(refs(2)[1]);flush();
    finish(dialog,false);
    check(save().component_sets==inserted.component_sets,"Set copy survived Cancel");
    dialog=open(true);
    dialog->pick(refs(1)[1]);dialog->pick(refs(2)[1]);flush();
    finish(dialog);
    auto copied=save();
    check(copied.component_sets.size()==3&&copied.components.size()==15&&
          copied.component_sets[2].master==copied.component_sets[0].id,"Set copy failed");
    dialog=open();
    dialog->findChild<QComboBox*>("componentSetList")->setCurrentIndex(2);flush();
    check(dialog->findChild<QComboBox*>("componentSetAction")->currentData().toInt()==Detach,
          "Missing individual detach action");
    finish(dialog);
    auto detached=save();
    check(detached.component_sets.at(1).master.empty()&&!detached.component_sets.at(2).master.empty(),
          "Individual detach changed other copies");
}
