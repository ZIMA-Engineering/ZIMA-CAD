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
// The optional integration fixture serves only a temporary loopback SFTP root.
if (const auto port=qEnvironmentVariableIntValue("ZIMA_VERIFY_SFTP_PORT"); port>0) {
    const auto home=qEnvironmentVariable("ZIMA_VERIFY_SFTP_HOME");
    check(QFileInfo(home).canonicalFilePath()==QFileInfo(qEnvironmentVariable("USERPROFILE")).canonicalFilePath() &&
          QFileInfo::exists(home+"/fixture.key"),"SFTP test needs a private test home");
    const auto dest=home+"/server/test copy";
    const auto second=backup_profile.filePath("Second source");
    check(QDir().mkpath(second+"/empty"),"SFTP source folder");
    auto write=[&](QString file,QByteArray bytes){
        QFile f(file);
        check(f.open(QIODevice::WriteOnly)&&f.write(bytes)==bytes.size(),"SFTP sample");
    };
    write(second+"/data.txt","2");
    auto current=zima::app::ApplicationSettings::load(backup_profile.path());
    current.file_manager.sources.append({"backup-more","More",second,second,true,false,false});
    zima::app::GlobalSettingsDialog options(current,&window);
    options.show();
    auto* config=options.findChild<QWidget*>("backupPage");
    options.findChild<QTabWidget*>("globalSettingsSections")->setCurrentWidget(config);flush();
    auto* type=config->findChild<QComboBox*>("backupType");
    type->setCurrentIndex(type->findData("sftp-copy"));
    config->findChild<QLineEdit*>("backupHost")->setText("127.0.0.1");
    config->findChild<QLineEdit*>("backupUser")->setText("tester");
    config->findChild<QSpinBox*>("backupPort")->setValue(port);
    config->findChild<QLineEdit*>("backupFolder")->setText("/test copy/");
    for(auto* c:config->findChildren<QCheckBox*>())
        if(c->property("backupSourceId")=="backup-more")c->click();
    auto* key=config->findChild<QLineEdit*>("backupKeyFile");
    key->setText(home+"/fixture.key");
    auto copy=[&](int expected,bool password){
        config->findChild<QPushButton*>("backupStart")->click();flush();
        auto* dialog=window.findChild<QDialog*>("backupRun");
        check(dialog&&!dialog->findChild<QLineEdit*>("backupPassword"),"Unexpected archive password");
        auto* buttons=dialog->findChild<QDialogButtonBox*>();
        auto* ok=buttons->button(QDialogButtonBox::Ok);
        auto* status=dialog->findChild<QLabel*>("backupRunStatus");
        auto* pw=dialog->findChild<QLineEdit*>("backupServerPassword");
        auto wait=[&]{
            QElapsedTimer timer;timer.start();
            while(!ok->isEnabled()&&timer.elapsed()<20000){flush();QThread::msleep(15);}
            check(ok->isEnabled(),"SFTP timeout");
            std::cout<<"SFTP result: "<<status->text().toStdString()<<std::endl;
        };
        wait();
        if(password){
            check(pw->isVisible() && pw->echoMode()==QLineEdit::Password,"Missing password fallback");
            pw->setText("invalid-fixture");ok->click();wait();
            check(pw->isVisible()&&pw->text().isEmpty()&&!buttons->button(QDialogButtonBox::Cancel)->isHidden(),"Rejected login");
            pw->setText("loopback-fixture");ok->click();wait();
        }
        check(buttons->button(QDialogButtonBox::Cancel)->isHidden()&&pw->text().isEmpty()&&
              status->text()==QObject::tr("Backup complete. Files transferred: %1").arg(expected),"SFTP count or completion");
        ok->click();flush();
    };
    copy(2,false);
    check(QFileInfo::exists(dest+"/Čepy/Project/ADAPT/část.txt") &&
          QFileInfo(dest+"/Second source/empty").isDir()&&!QFileInfo::exists(dest+"/ZIMA-CAD.backup"),"SFTP layout");
    copy(0,false);
    check(QFile::remove(second+"/data.txt"),"Test fixture removal");
    write(sample.fileName(),"changed data");
    key->setText(home+"/untrusted.key");
    copy(1,true);
    QFile result(dest+"/Čepy/Project/ADAPT/část.txt");
    check(result.open(QIODevice::ReadOnly)&&result.readAll()=="changed data"&&
          QFileInfo::exists(dest+"/Second source/data.txt"),"SFTP update or deletion propagation");
    key->clear();
    options.buttons()->button(QDialogButtonBox::Ok)->click();flush();
    const auto encoded=zima::app::ApplicationSettings::load(backup_profile.path()).file_manager.backup_targets;
    check(encoded.contains("sftp-copy")&&!encoded.contains("fixture")&&encoded.contains("backup-more"),"SFTP preferences");
}
