#pragma once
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
    const auto tables=runtime+"/config/lib/03-ENGINEERING-TABLES";
    const auto write_file=[](const QString& path,const QByteArray& contents){
        QDir().mkpath(QFileInfo(path).absolutePath());QFile file(path);
        check(file.open(QIODevice::WriteOnly)&&file.write(contents)==contents.size(),"Portable GUI fixture write failed");
    };
    write_file(root+"/launcher.ini","[launcher]\n");write_file(runtime+"/version.json","{}\n");
    write_file(runtime+executable,"fixture");write_file(runtime+"/config/config.ini","[Application]\nLanguage=en\n");
    write_file(tables+"/05-FASTENERS/0000-index/metadata.ini","[Directory]\nLabel\\en=Fasteners\n");
    write_file(tables+"/0000-index/metadata.ini","[Directory]\nLabel\\en=Engineering tables\nLabel\\cs=Strojnické tabulky\nLogoMode=logo-text\n");
    write_file(tables+"/0000-index/logo-text.svg","<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24'><rect width='24' height='24' fill='#428BCC'/></svg>");
    const auto starter=runtime+"/config/lib/05-MANUFACTURERS";
    const auto personal=root+"/config/lib/05-MANUFACTURERS";
    write_file(starter+"/0000-index/metadata.ini","[Directory]\nLabel\\en=Manufacturers\n");
    write_file(starter+"/08-BEARINGS/0000-index/metadata.ini","[Directory]\nLabel\\en=Bearings\n");
    write_file(starter+"/08-BEARINGS/product.prtz","Not a category");
    const QString prototypePath="/config/file-manager/directory-prototypes";
    const QString prototype=prototypePath+"/Engineering project/0000-index/metadata.ini";
    const QByteArray prototypeData="[Directory]\nLabel\\en=Engineering project\n";
    write_file(runtime+prototype,prototypeData);
    QJsonArray previous{QJsonObject{{"id","formats"},{"name","formats"},{"path","formats"},{"factory",true},{"enabled",false}}};
    {QSettings shared(root+"/config/config.ini",QSettings::IniFormat);shared.setValue("FileManager/Sources",QString::fromUtf8(QJsonDocument(previous).toJson(QJsonDocument::Compact)));shared.sync();}
    QDir().mkpath(root+"/Projects");
    auto settings=zima::app::ApplicationSettings::load(root+"/Projects",runtime+executable);
    settings.file_manager.sources.append({"shop","Workshop",root+"/Projects",root+"/Projects",true,false,false});
    zima::app::FileManagerTab tab(settings,root+"/Projects");tab.resize(1200,900);tab.show();application.processEvents();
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
    check(!QFileInfo::exists(root+"/config/lib/03-ENGINEERING-TABLES"),"Engineering tables were copied into user data");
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
        if(item.enabled&&item.factory&&item.id!="engineering_tables")++expected;
    check(top->childCount()==expected&&combined->findItems("Engineering tables",Qt::MatchRecursive).isEmpty()&&
          combined->findItems("Workshop",Qt::MatchRecursive).isEmpty(),"Combined tree includes hidden or unrelated sources");
    const auto folders=combined->findItems("Folder templates",Qt::MatchRecursive);
    check(folders.size()==1&&top->indexOfChild(folders.front())>0&&
          top->child(top->indexOfChild(folders.front())-1)->text(0)=="Šablony ZIMA-CAD"&&
          settings.resolved_paths.value("DirectoryPrototypes")==root+prototypePath&&
          QFileInfo::exists(root+prototype)&&zima::app::file_manager_can_write(settings,root+"/Projects",root+prototypePath),
          "Missing editable folder templates after document templates");
    write_file(root+prototype,"[Directory]\nLabel\\en=My project\n");
    const auto vendors=combined->findItems("Manufacturers",Qt::MatchRecursive);
    check(vendors.size()==1,"Manufacturer source missing from combined tree");
    auto* vendor=vendors.front();vendor->setExpanded(true);
    check(wait_until([&]{return vendor->childCount()==1&&vendor->child(0)->text(0)=="Bearings";}),
          "Combined tree failed to load children or ignored the metadata filter");
    QTest::mouseClick(combined->viewport(),Qt::LeftButton,Qt::NoModifier,combined->visualItemRect(vendor->child(0)).center());
    application.processEvents();
    check(tab.current_directory()==personal+"/08-BEARINGS"&&stack->currentWidget()==combined&&!vendor->child(0)->isExpanded(),
          "Opening a combined tree folder lost its source group");
    auto* create=tab.findChild<QPushButton*>("fileManagerNewDirectory");
    check(create&&create->isEnabled(),"User cannot create a manufacturer folder");
    create->click();application.processEvents();
    auto* dialog=tab.findChild<QDialog*>("pathNameDialog");
    check(dialog,"Folder naming missing");
    dialog->findChild<QLineEdit*>("pathName")->setText("My supplier");
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
    application.processEvents();
    check(QFileInfo(personal+"/08-BEARINGS/My supplier").isDir()&&!QFileInfo::exists(starter+"/08-BEARINGS/My supplier"),
          "New manufacturer folder was not kept outside the runtime");
    vendor->child(0)->setExpanded(true);
    check(wait_until([&]{return vendor->child(0)->childCount()==1&&vendor->child(0)->child(0)->text(0)=="My supplier";}),
          "New directory did not appear under the expanded source");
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
    settings.language="cs";
    write_file(personal+"/08-BEARINGS/0000-index/metadata.ini","[Directory]\nLabel\\en=Private\n");
    tab.reload_settings(settings);application.processEvents();
    check(zima::app::localized_directory_label(root+prototypePath+"/Engineering project","en")=="My project",
          "Reload overwrote edited templates");
    check(heading->text()=="Strojnické tabulky","Engineering group lost the localized title after reload");
    check(zima::app::localized_directory_label(personal+"/08-BEARINGS","en")=="Private"&&
          QFileInfo(personal+"/08-BEARINGS/My supplier").isDir(),"Refreshing replaced custom manufacturer content");
    std::cout<<"Actual File Manager click opened a newly installed factory library with older shared settings\n";
}
