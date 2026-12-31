// Use the editable 25 mm block of the multi-Body fixture in isolation.
tree_click(sources[2]);
click(tree->viewport(),tree->visualItemRect(row(sources[2])).center(),Qt::LeftButton,true);
auto* action=window.findChild<QAction*>("infillAction");
check(action&&action->isEnabled()&&active()==sources[2],"Infill missing for active Body");
const auto infill_icon=resource_icon("infill").pixmap(24).toImage();
check(!infill_icon.isNull()&&infill_icon!=resource_icon("shell").pixmap(24).toImage()&&
      action->icon().pixmap(24).toImage()==infill_icon,"Infill command needs its own icon");
const auto editor=[&]{return dynamic_cast<PrimitivePropertiesDialog*>(window.properties_dialog_);};
auto& target=window.workspace_.open_part(part.document_id)->session;
const auto revision=target.revision();
const auto calls=kernel::body_calculation_count.load();
action->trigger();flush();
auto* dialog=editor();
check(dialog&&dialog->windowType()==Qt::SubWindow&&dialog->pending_value().feature_kind==document::FeatureKind::Infill,
    "Missing placed Infill Properties");
auto* pattern=dialog->findChild<QComboBox*>("infillPattern");
auto* refs=dialog->findChild<QTableWidget*>("primitiveReferenceTable");
check(pattern&&pattern->count()==3&&refs&&refs->item(0,1),"Incomplete Infill Properties");
pattern->setCurrentIndex(2);flush();
check(!view->transient_edges().empty(),"Missing infill preview");
click(refs->viewport(),refs->visualItemRect(refs->item(0,1)).center());
tree_click(part.body_history.find(sources[2])->origin().id);
check(document::placement_references_use_whole_origin(dialog->pending_value().placement.references),
    "Infill whole-Origin entry failed");
check(dialog->set_inline_parameter_value("placement:reference_offset:0",2.)&&
      dialog->set_inline_parameter_value("placement:rotation_z",17.),"Infill numeric correction unavailable");
flush();
check(target.revision()==revision&&kernel::body_calculation_count.load()==calls,"Infill preview calculated material");
const auto feature_id=dialog->container_id();
const auto pending=dialog->pending_value();
QElapsedTimer infill_timer;infill_timer.start();
dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
std::cout<<"Infill OK to display (ms): "<<infill_timer.elapsed()<<std::endl;
check(!editor()&&target.document().find_container(feature_id)&&target.document().reference_errors.empty()&&
      target.calculated_boundaries().back().calculation_errors.empty(),
    "Infill creation failed");
check(row(feature_id)&&row(feature_id)->icon(0).pixmap(24).toImage()==resource_tree_icon("infill").pixmap(24).toImage(),
      "Infill Tree icon does not match the feature");
check(window.execute_console_command("save").ok,"Infill Save failed");
const auto saved_infill=document::PartDocument::load(path);
check(saved_infill.find_container(feature_id)&&saved_infill.find_container(feature_id)->infill==pending.infill&&
      saved_infill.find_container(feature_id)->placement==pending.placement,"Infill did not retain placement or parameters");
const auto saved_revision=target.revision();
window.show_tree_item_properties(row(feature_id));flush();
check(editor()&&editor()->pending_value().infill==pending.infill,"Infill edit failed");
editor()->findChild<QDoubleSpinBox*>("infillPitch")->setValue(8.);
editor()->reject();flush();
check(target.revision()==saved_revision&&target.document().find_container(feature_id)->infill==pending.infill,
    "Cancelled Infill edit changed the Body");
window.show_tree_item_properties(row(feature_id));flush();
const auto edit_calls=kernel::body_calculation_count.load();
editor()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
check(!editor()&&target.revision()==saved_revision&&kernel::body_calculation_count.load()==edit_calls,
    "Unchanged Infill OK recalculated the Body");
window.show_tree_item_properties(row(feature_id));flush();
editor()->findChild<QDoubleSpinBox*>("infillPitch")->setValue(9.);
editor()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
check(!editor()&&target.document().find_container(feature_id)->infill.pitch==9.&&
      target.calculated_boundaries().back().calculation_errors.empty(),"Infill edit did not commit");
for(const auto* language:{"cs","en","de","fr","ru","it","pl","es","pt","zh","ja","ar","fa","he","tr","hi"}){
    QTemporaryDir preferences;
    QSettings ini(preferences.filePath("config.ini"),QSettings::IniFormat);
    ini.setValue("Application/Language",language);
    ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));
    ini.sync();
    const auto localized=ApplicationSettings::load(preferences.path());
    apply_application_translations(application,localized);flush();
    window.show_tree_item_properties(row(feature_id));flush();
    check(editor()&&editor()->findChild<QComboBox*>("infillPattern")->itemText(2)==localized.qt_translations.value("Honeycomb")&&
          editor()->windowTitle()==localized.qt_translations.value("Internal infill"),"Missing localized Infill controls");
    editor()->reject();flush();
}
