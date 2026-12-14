#include "directory_prototypes.hpp"
#include <QComboBox>
void verify_directory_prototypes(QApplication& application) {
    QTemporaryDir temp;check(temp.isValid(),"Cannot create prototype fixture");
    const auto root=temp.filePath("work"),prototypes=temp.filePath("prototypes"),templates=temp.filePath("metadata");
    const auto prototype=prototypes+"/Project";QDir().mkpath(prototype+"/Parts/0000-index");QDir().mkpath(root+"/0000-index");QDir().mkpath(templates);
    touch(prototype+"/Parts/example.prtz");
    {QSettings m(prototype+"/Parts/0000-index/metadata.ini",QSettings::IniFormat);m.setValue("Directory/Id","prototype-child");m.sync();}
    const auto template_file=templates+"/test.ini";
    {QSettings m(template_file,QSettings::IniFormat);m.setValue("Directory/Id","must-not-copy");m.setValue("Directory/Parameters",QStringList{"material"});
        for(const auto& lang:{"cs","en","de","fr","ru"})m.setValue(QString("Parameters/material/Label/%1").arg(lang),QString("Material-%1").arg(lang));m.sync();}
    {QSettings m(root+"/0000-index/metadata.ini",QSettings::IniFormat);m.setValue("Directory/Id","destination-id");m.setValue("Directory/Parameters",QStringList{"note"});m.setValue("Parts/Part/material/en","S355");m.sync();}
    const auto bytes=[](const QString& file){QFile f(file);check(f.open(QIODevice::ReadOnly),"Cannot read fixture");return f.readAll();};
    const auto original_template=bytes(template_file),original_metadata=bytes(root+"/0000-index/metadata.ini");
    zima::app::ApplicationSettings settings;settings.file_manager.default_view="files";
    settings.file_manager.sources.push_back({"custom-test","Work",root,root,true,false,false});
    settings.resolved_paths["DirectoryPrototypes"]=prototypes;settings.resolved_paths["MetadataPrototypes"]=templates;
    zima::app::FileManagerTab manager(settings,root);manager.resize(1200,850);manager.show();application.processEvents();
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    auto* create=manager.findChild<QPushButton*>("fileManagerNewDirectory");check(create&&create->isEnabled(),"Prototype creation unavailable");
    create->click();flush();auto* naming=manager.findChild<QDialog*>("pathNameDialog");check(naming,"Prototype naming missing");
    auto* choices=naming->findChild<QComboBox*>("fileManagerDirectoryPrototype");check(choices&&choices->count()==2,"Prototype list missing");
    choices->setCurrentIndex(1);naming->findChild<QLineEdit*>("pathName")->setText("New project");
    naming->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
    check(bytes(root+"/New project/Parts/example.prtz")==bytes(prototype+"/Parts/example.prtz"),"Native prototype bytes changed");
    {QSettings m(root+"/New project/Parts/0000-index/metadata.ini",QSettings::IniFormat);check(m.value("Directory/Id")!="prototype-child","Cloned directory reused prototype identity");}
    bool collision=false;try{zima::app::create_directory_from_prototype(root,"New project",prototype);}catch(const std::exception&){collision=true;}
    check(collision&&QFileInfo::exists(root+"/New project/Parts/example.prtz"),"Collision changed an existing folder");
    bool recursive=false;try{zima::app::create_directory_from_prototype(prototype,"recursive",prototype);}catch(const std::exception&){recursive=true;}
    check(recursive&&!QFileInfo::exists(prototype+"/recursive"),"Prototype copied into itself");
    const auto open=[&] {
        auto* sources=manager.findChild<QListWidget*>("fileManagerSources");
        QTimer::singleShot(0,[&]{auto* menu=manager.findChild<QMenu*>("fileManagerSourceMenu");check(menu,"Prototype source menu missing");menu->findChild<QAction*>("fileManagerSourceProperties")->trigger();menu->close();});
        sources->customContextMenuRequested(sources->visualItemRect(sources->item(1)).center());flush();
        auto* d=manager.findChild<QDialog*>("fileManagerDirectoryEditor");check(d,"Directory Properties missing");return d;
    };
    auto* dialog=open();dialog->findChild<QPushButton*>("fileManagerLoadMetadataTemplate")->click();
    auto* table=dialog->findChild<QTableWidget*>("fileManagerDirectoryParameters");check(table&&table->rowCount()==2,"Template did not merge parameter definitions");
    check(bytes(root+"/0000-index/metadata.ini")==original_metadata,"Loading template wrote before OK");
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
    check(bytes(root+"/0000-index/metadata.ini")==original_metadata,"Cancel changed metadata");
    dialog=open();dialog->findChild<QPushButton*>("fileManagerLoadMetadataTemplate")->click();
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
    {QSettings m(root+"/0000-index/metadata.ini",QSettings::IniFormat);
        check(m.value("Directory/Id")=="destination-id"&&m.value("Parts/Part/material/en")=="S355","Template changed identity or authored values");
        check(m.value("Directory/Parameters").toString()=="note,material","Template parameter merge not persisted");
        for(const auto& lang:{"cs","en","de","fr","ru"})check(m.value(QString("Parameters/material/Label/%1").arg(lang))==QString("Material-%1").arg(lang),"Localized metadata lost");}
    check(bytes(template_file)==original_template,"Source template was modified");
    std::cout<<"Directory prototype copy/collision/identity and metadata merge/Cancel/OK/localization passed\n";
}
