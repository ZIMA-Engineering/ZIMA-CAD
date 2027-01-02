#pragma once
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>

inline void verify_portable_factory_file_manager_ui(QApplication& application) {
    QTemporaryDir temporary(QDir::current().filePath("portable-file-manager-test-XXXXXX"));
    check(temporary.isValid(),"Portable File Manager fixture unavailable");
    const QString root=temporary.path()+QString::fromUtf8("/Updated CAD Š");
#ifdef _WIN32
    const QString platform="windows",executable="/zima-cad-cpp.exe";
#else
    const QString platform="linux",executable="/bin/zima-cad-cpp";
#endif
    const auto runtime=root+"/"+platform+"/2026102003";
    const auto tables=runtime+"/config/lib/02-ENGINEERING-TABLES";
    const auto write_file=[](const QString& path,const QByteArray& contents){
        QDir().mkpath(QFileInfo(path).absolutePath());QFile file(path);
        check(file.open(QIODevice::WriteOnly)&&file.write(contents)==contents.size(),"Portable GUI fixture write failed");
    };
    write_file(root+"/launcher.ini","[launcher]\n");write_file(runtime+"/version.json","{}\n");
    write_file(runtime+executable,"fixture");write_file(runtime+"/config/config.ini","[Application]\nLanguage=en\n");
    write_file(tables+"/05-FASTENERS/0000-index/metadata.ini","[Directory]\nLabel\\en=Fasteners\n");
    write_file(tables+"/0000-index/metadata.ini","[Directory]\nLabel\\en=Engineering tables\nLabel\\cs=Strojnické tabulky\nLogoMode=logo-text\n");
    write_file(tables+"/0000-index/logo-text.svg","<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24'><rect width='24' height='24' fill='#428BCC'/></svg>");
    const auto starter=runtime+"/config/lib/03-MANUFACTURERS";
    const auto personal=root+"/config/lib/03-MANUFACTURERS";
    write_file(starter+"/0000-index/metadata.ini","[Directory]\nLabel\\en=Manufacturers\n");
    write_file(starter+"/08-BEARINGS/0000-index/metadata.ini","[Directory]\nLabel\\en=Bearings\n");
    write_file(starter+"/08-BEARINGS/product.prtz","Not a category");
    const QString prototypePath="/config/file-manager/directory-prototypes";
    const QString prototype=prototypePath+"/Engineering project/0000-index/metadata.ini";
    const QByteArray prototypeData="[Directory]\nLabel\\en=Engineering project\n";
    write_file(runtime+prototype,prototypeData);
    QFile template_root(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
        "../.."+prototypePath+"/0000-index/metadata.ini"));
    check(template_root.open(QIODevice::ReadOnly),"Cannot read actual folder template root");
    write_file(runtime+prototypePath+"/0000-index/metadata.ini",template_root.readAll());
    write_file(runtime+prototypePath+"/0000-index/logo-text.svg","<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24'><rect width='24' height='24' fill='#428BCC'/></svg>");
    QJsonArray previous{QJsonObject{{"id","formats"},{"name","formats"},{"path","formats"},{"factory",true},{"enabled",false}}};
    const auto machines=runtime+"/config/lib/01-ZIMA-CAD/03-CAM/Machines";
    const auto tools=root+"/config/Workshop tools";
    const auto fixtures=root+"/Vices and chucks";
    write_file(machines+"/3D Printer/Printer.prtz","fixture");
    write_file(tools+"/Mill.toolz","fixture");
    write_file(fixtures+"/Vises/Fixture.prtz","fixture");
    {
        QSettings shared(root+"/config/config.ini",QSettings::IniFormat);
        shared.setValue("FileManager/Sources",QString::fromUtf8(QJsonDocument(previous).toJson(QJsonDocument::Compact)));
        shared.setValue("CAM/ToolsDirectory","Workshop tools");
        shared.setValue("CAM/FixturesDirectory",fixtures);
        shared.sync();
    }
    QDir().mkpath(root+"/Projects");
    auto settings=zima::app::ApplicationSettings::load(root+"/Projects",runtime+executable);
    settings.file_manager.sources.append({"shop","Workshop",root+"/Projects",root+"/Projects",true,false,false});
    zima::app::FileManagerTab tab(settings,root+"/Projects");tab.resize(1200,900);tab.show();application.processEvents();
    const auto logo=root+"/config/branding/company-logo.svg";
    check(settings.default_company_logo()==logo&&QFileInfo(logo).isFile()&&
          !QFileInfo::exists(runtime+"/config/branding/company-logo.svg"),"Company logo was not seeded outside the runtime");
    write_file(logo,"<svg xmlns='http://www.w3.org/2000/svg' width='34' height='20'/>");
    const auto definition=std::ranges::find(settings.file_manager.sources,QStringLiteral("engineering_tables"),&zima::app::FileManagerSource::id);
    check(definition!=settings.file_manager.sources.end(),"New engineering source was omitted from settings");
    auto* group=tab.findChild<QToolButton*>("fileManagerFactoryCatalogues");
    auto* panel=tab.findChild<QWidget*>("fileManagerSourcePanel");
    check(group&&group->isVisible()&&panel&&panel->findChildren<QListView*>(QString(),Qt::FindDirectChildrenOnly).isEmpty(),
          "The lower group buttons must have no separate shortcut lists");
    auto* heading=tab.findChild<QToolButton*>("fileManagerEngineeringCatalogues");
    auto* mine=tab.findChild<QToolButton*>("fileManagerCatalogues");
    auto* stack=tab.findChild<QStackedWidget*>("fileManagerSourceTrees");
    check(heading&&heading->text()=="Engineering tables"&&mine&&stack,"Engineering header missing");
    const auto click=[&](QToolButton* button){
        QTest::mouseClick(button,Qt::LeftButton);application.processEvents();
        check(button->isChecked(),"The activated source group is not highlighted");
    };
    click(heading);
    check(tab.current_directory()==tables,"Clicking updated engineering source did not open its current version directory");
    auto* files=tab.findChild<QTreeWidget*>("fileManagerFiles");check(files&&files->topLevelItemCount()==1,"Updated library contents are missing from File Manager");
    check(files->topLevelItem(0)->text(0)=="Fasteners","Updated library metadata is not displayed");
    const auto native_tables=QDir::toNativeSeparators(tables);
    check(heading->toolTip().endsWith(QLatin1Char('\n')+native_tables),
        "Updated source is marked unavailable or has the wrong current-version path");
    check(!QFileInfo::exists(root+"/config/lib/02-ENGINEERING-TABLES"),"Engineering tables were copied into user data");
    check(QFileInfo::exists(personal+"/08-BEARINGS/0000-index/metadata.ini")&&
          !QFileInfo::exists(personal+"/08-BEARINGS/product.prtz"),"First open did not install only starter categories");
    bool has_properties=false;
    QTimer::singleShot(0,[&]{
        if(auto* menu=tab.findChild<QMenu*>("fileManagerSourceMenu")){
            has_properties=menu->findChild<QAction*>("fileManagerSourceProperties")!=nullptr;
            menu->close();
        }
    });
    heading->customContextMenuRequested(heading->rect().center());application.processEvents();
    check(has_properties&&tab.current_directory()==tables,"Engineering heading lost its source menu");
    click(group);
    auto* combined=qobject_cast<QTreeWidget*>(stack->currentWidget());
    check(combined&&combined->objectName()=="fileManagerFactoryTree"&&!heading->isChecked()&&!mine->isChecked(),
          "Group selection did not switch to the combined tree");
    auto* top=combined->topLevelItem(0);
    check(top&&top->text(0)=="ZIMA-CAD"&&!top->icon(0).isNull()&&top->isExpanded(),"Missing ZIMA-CAD root or icon");
    int expected=0;
    for(const auto& item:settings.file_manager.sources)
        if(item.enabled&&item.factory&&item.id!="engineering_tables"&&item.id!="manufacturers")++expected;
    check(top->childCount()==expected+1&&combined->findItems("Engineering tables",Qt::MatchRecursive).isEmpty()&&
          combined->findItems("Workshop",Qt::MatchRecursive).isEmpty(),"Combined tree includes hidden or unrelated sources");
    const auto cam_group=[&]{
        const auto items=combined->findItems("CAM",Qt::MatchRecursive);
        check(items.size()==1&&items.front()->parent()==combined->topLevelItem(0)&&
              !items.front()->icon(0).isNull()&&items.front()->childCount()==3,"Missing grouped CAM libraries");
        return items.front();
    };
    const auto open_folder=[&](QTreeWidgetItem* item,const QString& path){
        combined->scrollToItem(item);
        QTest::mouseClick(combined->viewport(),Qt::LeftButton,Qt::NoModifier,combined->visualItemRect(item).center());
        application.processEvents();
        check(tab.current_directory()==path&&stack->currentWidget()==combined,"Wrong CAM folder or source group");
    };
    auto* cam=cam_group();
    check(cam->child(0)->text(0)=="Machines"&&cam->child(1)->text(0)=="Tools"&&
          cam->child(2)->text(0)=="Workholding","Incorrect English CAM roles");
    cam->setExpanded(true);
    open_folder(cam->child(0),machines);
    cam->child(0)->setExpanded(true);
    check(wait_until([&]{return cam->child(0)->childCount()==1;}),"Missing CAM machine subfolder");
    open_folder(cam->child(0)->child(0),machines+"/3D Printer");
    open_folder(cam->child(1),tools);
    check(files->topLevelItemCount()==1&&files->topLevelItem(0)->text(0)=="Mill.toolz","CAM tool file missing");
    open_folder(cam->child(2),fixtures);
    const auto folders=combined->findItems("Folder templates",Qt::MatchRecursive);
    check(folders.size()==1&&folders.front()->data(0,Qt::UserRole+400).toString().endsWith("logo-text.svg")&&
          !folders.front()->icon(0).pixmap(24,24).isNull()&&top->indexOfChild(folders.front())>0&&
          top->child(top->indexOfChild(folders.front())-1)->text(0)=="Šablony ZIMA-CAD"&&
          settings.resolved_paths.value("DirectoryPrototypes")==root+prototypePath&&
          QFileInfo::exists(root+prototype)&&zima::app::file_manager_can_write(settings,root+"/Projects",root+prototypePath),
          "Missing editable folder templates after document templates");
    combined->scrollToItem(folders.front());
    QTest::mouseClick(combined->viewport(),Qt::LeftButton,Qt::NoModifier,combined->visualItemRect(folders.front()).center());
    application.processEvents();
    auto* add_template=tab.findChild<QPushButton*>("fileManagerNewDirectory");
    check(tab.current_directory()==root+prototypePath&&add_template&&add_template->isEnabled(),"New folder unavailable in templates");
    add_template->click();application.processEvents();
    auto* naming=tab.findChild<QDialog*>("pathNameDialog");
    check(naming,"Cannot start a user template");
    auto* models=naming->findChild<QComboBox*>("fileManagerDirectoryPrototype");
    check(models&&models->findText("Engineering project")>0,"Cannot use the factory template as a base");
    models->setCurrentIndex(models->findText("Engineering project"));
    naming->findChild<QLineEdit*>("pathName")->setText("Custom project");
    naming->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
    QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();
    check(QFileInfo(root+prototypePath+"/Custom project/0000-index/metadata.ini").isFile(),"Missing cloned prototype");
    write_file(root+prototype,"[Directory]\nLabel\\en=My project\n");
    auto* manufacturers=tab.findChild<QToolButton*>("fileManagerManufacturerCatalogues");
    check(manufacturers&&manufacturers->text()=="Manufacturers"&&manufacturers->isVisible()&&
          combined->findItems("Manufacturers",Qt::MatchRecursive).isEmpty(),"Manufacturer group missing or duplicated");
    click(manufacturers);
    auto* vendor=tab.findChild<QTreeView*>("fileManagerSourceTree_manufacturers");
    check(vendor&&stack->currentWidget()==vendor&&tab.current_directory()==personal&&!group->isChecked(),
          "Manufacturer heading did not open the personal library");
    const auto category=[&]{return vendor->model()->index(0,0,vendor->model()->index(0,0,vendor->rootIndex()));};
    check(wait_until([&]{return category().data().toString()=="Bearings"&&vendor->visualRect(category()).isValid();}),
          "Manufacturer categories were not loaded");
    QTest::mouseClick(vendor->viewport(),Qt::LeftButton,Qt::NoModifier,vendor->visualRect(category()).center());
    application.processEvents();
    check(tab.current_directory()==personal+"/08-BEARINGS"&&stack->currentWidget()==vendor&&!vendor->isExpanded(category()),
          "Selecting a manufacturer category toggled its branch");
    auto* create=tab.findChild<QPushButton*>("fileManagerNewDirectory");
    check(create&&create->isEnabled(),"User cannot create a manufacturer folder");
    create->click();application.processEvents();
    auto* dialog=tab.findChild<QDialog*>("pathNameDialog");
    check(dialog,"Folder naming missing");
    check(dialog->findChild<QComboBox*>("fileManagerDirectoryPrototype")->findText("Custom project")>0,
          "Newly created template not available in the next folder dialog");
    dialog->findChild<QLineEdit*>("pathName")->setText("My supplier");
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
    application.processEvents();
    check(QFileInfo(personal+"/08-BEARINGS/My supplier").isDir()&&!QFileInfo::exists(starter+"/08-BEARINGS/My supplier"),
          "New manufacturer folder was not kept outside the runtime");
    vendor->setExpanded(category(),true);
    check(wait_until([&]{return vendor->model()->index(0,0,category()).data().toString()=="My supplier";}),
          "New directory did not appear under the expanded source");
    click(heading);click(manufacturers);
    check(stack->currentWidget()==vendor&&vendor->isExpanded(category()),"Switching groups collapsed a manufacturer branch");
    click(mine);
    auto* users=qobject_cast<QTreeWidget*>(stack->currentWidget());
    check(users&&users!=combined&&users->topLevelItem(0)->childCount()==1&&
          users->topLevelItem(0)->child(0)->text(0)=="Workshop"&&!users->topLevelItem(0)->icon(0).isNull(),
          "Custom and factory groups are mixed or missing artwork");
    click(heading);
    auto* active=tab.findChild<QTreeView*>("fileManagerSourceTree_engineering_tables");
    check(active&&stack->currentWidget()==active&&tab.current_directory()==tables&&heading->isChecked()&&
          active->currentIndex().data().toString()=="Engineering tables"&&
          active->currentIndex().data(Qt::UserRole+400).toString().endsWith("logo-text.svg")&&
          !active->currentIndex().data(Qt::DecorationRole).value<QIcon>().isNull()&&active->isExpanded(active->currentIndex()),
          "Engineering title did not open a labeled, branded tree");
    const auto updated_tools=root+"/New tools";
    write_file(updated_tools+"/Drill.toolz","fixture");
    {
        QSettings shared(root+"/config/config.ini",QSettings::IniFormat);
        shared.setValue("Application/Language","cs");
        shared.setValue("Paths/Localization",QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../../config/localization"));
        shared.setValue("CAM/ToolsDirectory",updated_tools);
        shared.sync();
    }
    settings=zima::app::ApplicationSettings::load(root+"/Projects",runtime+executable);
    write_file(personal+"/08-BEARINGS/0000-index/metadata.ini","[Directory]\nLabel\\en=Private\n");
    tab.reload_settings(settings);application.processEvents();
    check(QImageReader(logo).size()==QSize(34,20),"Reload replaced the shared company logo");
    check(zima::app::localized_directory_label(root+prototypePath+"/Engineering project","en")=="My project",
          "Reload overwrote edited templates");
    check(heading->text()=="Strojnické tabulky","Engineering group lost the localized title after reload");
    check(zima::app::localized_directory_label(personal+"/08-BEARINGS","en")=="Private"&&
          QFileInfo(personal+"/08-BEARINGS/My supplier").isDir(),"Refreshing replaced custom manufacturer content");
    click(group);
    combined=qobject_cast<QTreeWidget*>(stack->currentWidget());
    check(combined&&combined->findItems("Šablony adresářů",Qt::MatchRecursive).size()==1,
          "The template source did not switch languages");
    cam=cam_group();
    check(cam->isExpanded()&&cam->child(0)->text(0)=="Stroje"&&cam->child(1)->text(0)=="Nástroje"&&
          cam->child(2)->text(0)=="Upínání","CAM expansion or translated labels lost on reload");
    open_folder(cam->child(1),updated_tools);
    for(auto& source:settings.file_manager.sources)if(source.id=="manufacturers")source.enabled=false;
    tab.reload_settings(settings);application.processEvents();
    check(manufacturers->isHidden()&&heading->isVisible(),"Disabled manufacturer group still visible");
    std::cout<<"Actual File Manager click opened a newly installed factory library with older shared settings\n";
}
