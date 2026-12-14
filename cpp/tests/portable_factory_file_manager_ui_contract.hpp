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
    const auto starter=runtime+"/config/lib/05-MANUFACTURERS";
    const auto personal=root+"/config/lib/05-MANUFACTURERS";
    write_file(starter+"/0000-index/metadata.ini","[Directory]\nLabel\\en=Manufacturers\n");
    write_file(starter+"/08-BEARINGS/0000-index/metadata.ini","[Directory]\nLabel\\en=Bearings\n");
    write_file(starter+"/08-BEARINGS/product.prtz","Not a category");
    QJsonArray previous{QJsonObject{{"id","formats"},{"name","formats"},{"path","formats"},{"factory",true},{"enabled",false}}};
    {QSettings shared(root+"/config/config.ini",QSettings::IniFormat);shared.setValue("FileManager/Sources",QString::fromUtf8(QJsonDocument(previous).toJson(QJsonDocument::Compact)));shared.sync();}
    QDir().mkpath(root+"/Projects");
    const auto settings=zima::app::ApplicationSettings::load(root+"/Projects",runtime+executable);
    zima::app::FileManagerTab tab(settings,root+"/Projects");tab.resize(1200,900);tab.show();application.processEvents();
    auto* sources=tab.findChild<QListWidget*>("fileManagerSources");check(sources,"Portable File Manager sources missing");
    const auto definition=std::ranges::find(settings.file_manager.sources,QStringLiteral("engineering_tables"),&zima::app::FileManagerSource::id);
    check(definition!=settings.file_manager.sources.end(),"New engineering source was omitted from settings");
    const auto found=sources->findItems(definition->name,Qt::MatchExactly);check(found.size()==1,"New engineering source was omitted or duplicated");
    auto* factory=tab.findChild<QListView*>("fileManagerFactorySources");
    check(factory&&factory->isVisible(),"Factory shortcuts missing");
    auto* engineering=tab.findChild<QListView*>("fileManagerEngineeringTables");
    auto* group=tab.findChild<QToolButton*>("fileManagerFactoryCatalogues");
    const int row=sources->row(found.front());
    check(engineering&&engineering->isVisible()&&group&&factory->isRowHidden(row)&&sources->isRowHidden(row),
          "Engineering tables are duplicated or unavailable");
    group->setChecked(false);application.processEvents();
    check(!factory->isVisible()&&engineering->isVisible(),"Closing ZIMA-CAD hid engineering tables");
    const auto rect=engineering->visualRect(sources->indexFromItem(found.front()));
    const auto position=rect.center();check(!rect.isEmpty(),"New engineering source is not visible");
    for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
        QMouseEvent event(type,QPointF(position),QPointF(engineering->viewport()->mapToGlobal(position)),Qt::LeftButton,
            type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(engineering->viewport(),&event);application.processEvents();
    }
    check(tab.current_directory()==tables,"Clicking updated engineering source did not open its current version directory");
    auto* files=tab.findChild<QTreeWidget*>("fileManagerFiles");check(files&&files->topLevelItemCount()==1,"Updated library contents are missing from File Manager");
    check(files->topLevelItem(0)->text(0)=="Fasteners","Updated library metadata is not displayed");
    const auto native_tables=QDir::toNativeSeparators(tables);
    check(found.front()->toolTip().endsWith(QLatin1Char('\n')+native_tables),
        "Updated source is marked unavailable or has the wrong current-version path");
    check(!QFileInfo::exists(root+"/config/lib/03-ENGINEERING-TABLES"),"Engineering tables were copied into user data");
    check(QFileInfo::exists(personal+"/08-BEARINGS/0000-index/metadata.ini")&&
          !QFileInfo::exists(personal+"/08-BEARINGS/product.prtz"),"First open did not install only starter categories");
    group->setChecked(true);application.processEvents();
    tab.navigate(personal+"/08-BEARINGS");application.processEvents();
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
    write_file(personal+"/08-BEARINGS/0000-index/metadata.ini","[Directory]\nLabel\\en=Private\n");
    tab.reload_settings(settings);application.processEvents();
    check(zima::app::localized_directory_label(personal+"/08-BEARINGS","en")=="Private"&&
          QFileInfo(personal+"/08-BEARINGS/My supplier").isDir(),"Refreshing replaced custom manufacturer content");
    std::cout<<"Actual File Manager click opened a newly installed factory library with older shared settings\n";
}
