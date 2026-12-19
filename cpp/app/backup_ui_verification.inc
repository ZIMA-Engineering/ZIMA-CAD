// Only run the embedded helper against a fresh synthetic profile and source.
QTemporaryDir backup_profile;
check(backup_profile.isValid(),"Cannot create isolated backup profile");
const auto source=backup_profile.filePath("Čepy");
const auto folder=backup_profile.filePath("Backup test");
check(QDir().mkpath(source+"/Project/ADAPT") && QDir().mkpath(folder),"Cannot prepare backup fixture");
QFile sample(source+"/Project/ADAPT/část.txt");
check(sample.open(QIODevice::WriteOnly) && sample.write("sample")==6,"Cannot create sample");
sample.close();
QSettings profile(backup_profile.filePath("config.ini"),QSettings::IniFormat);
profile.setValue("Paths/WorkingDirectory",backup_profile.path());
profile.sync();
auto test=zima::app::ApplicationSettings::load(backup_profile.path());
test.file_manager.sources.clear();
test.file_manager.sources.append({"backup-test","Čepy",source,source,true,false,false});
test.file_manager.backup_targets.clear();
zima::app::GlobalSettingsDialog prefs(test,&window);
prefs.show();
auto* page=prefs.findChild<QWidget*>("backupPage");
prefs.findChild<QTabWidget*>("globalSettingsSections")->setCurrentWidget(page);flush();
auto* targets=page->findChild<QTableWidget*>("backupTargets");
auto add=[&]{
    const int row=targets->rowCount()-1;
    targets->cellClicked(row,3);flush();
    check(targets->rowCount()==row+2 && !targets->cellWidget(row+1,1),"Invalid backup input row");
};
auto moves=[&](int row){
    auto* actions=targets->cellWidget(row,6);
    check(actions && actions->isVisible(),"Missing inline backup moves");
    const auto buttons=actions->findChildren<QPushButton*>();
    check(buttons.size()==2 && buttons[0]->toolTip()==QObject::tr("Posunout výše") &&
          buttons[1]->toolTip()==QObject::tr("Posunout níže"),"Invalid backup move actions");
    return buttons;
};
auto* run=page->findChild<QPushButton*>("backupStart");
auto* name=page->findChild<QLineEdit*>("backupName");
auto* path=page->findChild<QLineEdit*>("backupFolder");
auto* protocol=page->findChild<QComboBox*>("backupType");
add();
name->setText("First");
protocol->setCurrentIndex(protocol->findData("disk"));
path->setText(folder);
run->click();flush();
check(!window.findChild<QDialog*>("backupRun"),"Backup ran with no selected sources");
for(auto* choice:page->findChildren<QCheckBox*>())
    if(choice->property("backupSourceId")=="backup-test")choice->click();
add();
name->setText("Second");
protocol->setCurrentIndex(protocol->findData("disk"));
path->setText(backup_profile.filePath("Other"));
check(moves(1)[0]->isEnabled()&&!moves(1)[1]->isEnabled(),"Invalid backup target ordering controls");
moves(1)[0]->click();flush();
check(!moves(0)[0]->isEnabled()&&moves(0)[1]->isEnabled()&&name->text()=="Second","Target did not follow reorder");
moves(0)[1]->click();flush();
check(targets->item(1,3)->text()=="Second"&&name->text()=="Second","Moving down lost the current target");
moves(1)[0]->click();flush();
targets->cellWidget(0,1)->findChild<QCheckBox*>()->click();flush();
check(!targets->cellWidget(0,6)&&!run->isEnabled(),"Deselected target still offers actions");
targets->cellWidget(1,1)->findChild<QCheckBox*>()->click();flush();
check(name->text()=="First"&&path->text()==folder,"Backup target lost its properties");
auto* remove=targets->cellWidget(0,2)->findChild<QPushButton*>();
check(remove&&remove->isVisible()&&remove->size()==QSize(30,30),"Backup removal control missing");
QTimer::singleShot(0,[]{
    if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
        box->button(QMessageBox::No)->click();
});
remove->click();flush();
check(targets->rowCount()==3&&name->text()=="First","Cancelled removal changed the backup list");
QTimer::singleShot(0,[]{
    if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
        box->button(QMessageBox::Yes)->click();
});
remove->click();flush();
check(targets->rowCount()==2&&targets->isColumnHidden(6)&&name->text()=="First","Removed wrong backup target");
const auto repository=folder+"/ZIMA-CAD.backup";
run->click();flush();
auto* preview=window.findChild<QDialog*>("backupRun");
check(preview&&preview->isVisible()&&!prefs.isEnabled(),"Missing manual confirmation");
preview->reject();flush();
check(prefs.isEnabled()&&!QFileInfo::exists(repository),"Preview wrote a backup or left settings locked");
auto attempt=[&](const QString& password,bool success){
    run->click();flush();
    auto* confirm=window.findChild<QDialog*>("backupRun");
    check(confirm&&confirm->isVisible(),"Missing backup confirmation");
    auto* ok=confirm->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
    auto* status=confirm->findChild<QLabel*>("backupRunStatus");
    confirm->findChild<QLineEdit*>("backupPassword")->setText(password);
    confirm->findChild<QLineEdit*>("backupRepeat")->setText(password);
    ok->click();
    QElapsedTimer timer;timer.start();
    while(!ok->isEnabled()&&timer.elapsed()<25000){flush();QThread::msleep(15);}
    check(ok->isEnabled(),"Backup timed out");
    std::cout<<"Backup result: "<<status->text().toStdString()<<'\n';
    const bool done=confirm->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->isHidden();
    check(success==done,"Incorrect backup result");
    if(done)ok->click();else confirm->reject();
    flush();
};
path->setText(source+"/nested");attempt("fixture-only",false);
check(!QFileInfo::exists(source+"/nested"),"Recursive backup was created");
path->setText(folder);
attempt("fixture-only",true);
attempt("wrong-key",false);
check(sample.open(QIODevice::Append)&&sample.write("2")==1,"Cannot change sample");
sample.close();
attempt("fixture-only",true);
check(QDir(repository+"/snapshots").entryList(QDir::Files).size()==2,"Expected two snapshots");
prefs.buttons()->button(QDialogButtonBox::Ok)->click();flush();
check(prefs.result()==QDialog::Accepted,"Cannot save backup preferences");
const auto saved=zima::app::ApplicationSettings::load(backup_profile.path()).file_manager.backup_targets;
check(QJsonDocument::fromJson(saved.toUtf8()).array().size()==1 &&
      saved.contains("First")&&saved.contains("backup-test")&&!saved.contains("Second")&&!saved.contains("fixture-only"),
      "Settings lost source IDs or persisted secrets");
