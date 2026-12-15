#include "directory_prototypes.hpp"
#include "file_manager_filters.hpp"
#include <QComboBox>
void verify_directory_prototypes(QApplication& application) {
    QTemporaryDir temp;check(temp.isValid(),"Cannot create prototype fixture");
    const auto root=temp.filePath("work"),prototypes=temp.filePath("prototypes"),templates=temp.filePath("metadata");
    const auto prototype=prototypes+"/Project";QDir().mkpath(prototype+"/Parts/0000-index");QDir().mkpath(root+"/0000-index");QDir().mkpath(templates);
    touch(prototype+"/Parts/example.prtz");
    const auto header=prototype+"/0000-index/metadata.ini";
    {QSettings m(header,QSettings::IniFormat);
        m.setValue("Directory/Id","prototype-root");
        m.setValue("Directory/Label","Default");
        m.setValue("Directory/Label/cs","Technický projekt");
        m.setValue("Directory/Label/en","Engineering project");
        m.setValue("Directory/Label\\de","Technisches Projekt");
        m.setValue("Directory/AutoIndex",true);
        m.sync();}
    {QSettings m(prototype+"/Parts/0000-index/metadata.ini",QSettings::IniFormat);m.setValue("Directory/Id","prototype-child");m.setValue("Directory/Label/cs","Díly");m.sync();}
    const auto template_file=templates+"/test.ini";
    {QSettings m(template_file,QSettings::IniFormat);m.setValue("Directory/Id","must-not-copy");m.setValue("Directory/Parameters",QStringList{"material"});
        for(const auto& lang:{"cs","en","de","fr","ru"})m.setValue(QString("Parameters/material/Label/%1").arg(lang),QString("Material-%1").arg(lang));m.sync();}
    {QSettings m(root+"/0000-index/metadata.ini",QSettings::IniFormat);m.setValue("Directory/Id","destination-id");m.setValue("Directory/Parameters",QStringList{"note"});m.setValue("Parts/Part/material/en","S355");m.sync();}
    const auto bytes=[](const QString& file){QFile f(file);check(f.open(QIODevice::ReadOnly),"Cannot read fixture");return f.readAll();};
    const auto original_template=bytes(template_file),original_metadata=bytes(root+"/0000-index/metadata.ini");
    const auto original_header=bytes(header);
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
    const QStringList languages{"cs","en","de","fr","ru","pl","it"};
    const auto created=root+"/New project";
    {QSettings m(created+"/0000-index/metadata.ini",QSettings::IniFormat);
        check(!m.value("Directory/Id").toString().isEmpty()&&m.value("Directory/Id")!="prototype-root"&&
            m.value("Directory/AutoIndex").toBool(),"Prototype identity or options lost");
        check(m.value("Directory/Label")=="New project"&&m.value("Directory/Label\\de")=="New project",
            "Generic or legacy prototype name retained");
        for(const auto& lang:languages)
            check(m.value("Directory/Label/"+lang)=="New project"&&
                zima::app::localized_directory_label(created,lang)=="New project","Prototype label replaced the entered name");}
    check(bytes(header)==original_header&&zima::app::localized_directory_label(created+"/Parts","cs")=="Díly",
        "Renaming a clone changed its source or child label");
    const auto factory=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
        "../../config/file-manager/directory-prototypes/Engineering project");
    check(zima::app::localized_directory_label(factory,"pl")=="Projekt techniczny"&&
          zima::app::localized_directory_label(factory,"it")=="Progetto tecnico","Missing prototype translations");
    const QString project="ZE-Žluťoučký 01";
    zima::app::create_directory_from_prototype(root,project,factory);
    const auto clone=root+"/"+project;
    check(QDir(clone).entryList(QDir::Dirs|QDir::NoDotAndDotDot,QDir::Name)==
        QStringList{"0000-index","doc","export","import","pdf"},"Engineering project directory layout changed");
    for(const auto& lang:languages)
        check(zima::app::localized_directory_label(clone,lang)==project,"Factory clone lost the project name");
    for(const auto& child:QStringList{"doc","export","import","pdf"}) {
        const auto path=clone+"/"+child;
        for(const auto& key:QStringList{"Directory/IncludeParameters","Directory/IncludeThumbnails"}) {
            const auto links=zima::app::directory_includes(path,key);
            QStringList expected{path};
            if(child=="export"||child=="pdf")expected.push_back(clone);
            check(links.error.isEmpty()&&links.directories==expected,"Prototype references escaped the new project");
        }
    }
    const auto visible=zima::app::directory_file_filter(clone,{"0000-index"});
    for(const auto& file:QStringList{"run_proe.bat","run_proe.sh","config.pro","config.win.1","drawing.dtl"}) {
        check(!visible(file)&&!visible(file.toUpper()),"Private startup file visible in a project");
        if(QFileInfo::exists(factory+"/"+file))
            check(bytes(factory+"/"+file)==bytes(clone+"/"+file),"Local Pro/E startup file changed");
    }
    check(!visible("0000-index")&&visible("notes.sh")&&visible("other.bat")&&visible("board.pro")&&
          visible("config.pro.bak")&&zima::app::directory_file_filter(clone+"/doc",{})("config.pro"),
          "Prototype filters affected unrelated names or subfolders");
    {QSettings m(clone+"/0000-index/metadata.ini",QSettings::IniFormat);
        const QStringList parameters{"nazev","norma","polotovar","material","mnozstvi","hmotnost",
                                     "kreslil","schvalil","verze","datum"};
        check(m.value("Directory/Parameters").toStringList()==parameters&&
              !m.childGroups().contains("Parts")&&!m.childGroups().contains("Files"),
              "Missing project columns or unexpected source records");
        for(const auto& id:parameters)for(const auto& lang:languages)
            check(!m.value("Parameters/"+id+"/Label/"+lang).toString().trimmed().isEmpty(),
                  "Missing localized prototype column");
    }
    const auto logo="/0000-index/logo-text.png";
    check(!QImage(clone+logo).isNull()&&bytes(clone+logo)==bytes(factory+logo),"Missing project logo");
    const auto wait=[&](auto ready){
        QElapsedTimer timer;timer.start();
        while(!ready()&&timer.elapsed()<10000){application.processEvents();QThread::msleep(10);}
        return ready();
    };
    for(const auto& lang:languages){
        const auto title=project+", "+lang+" & 01";
        {QSettings m(clone+"/0000-index/metadata.ini",QSettings::IniFormat);
            m.setValue("Directory/Label/"+lang,title);m.sync();}
        if(lang=="en")check(QFile::copy(clone+logo,clone+"/0000-index/01.png"),"Preview fixture failed");
        auto local=settings;local.language=lang;local.file_manager.default_view="overview";
        zima::app::FileManagerTab browser(local,root);browser.resize(980,670);browser.show();
        browser.navigate(clone);
        auto* web=browser.findChild<QWebEngineView*>("fileManagerOverviewWeb");
        check(web&&wait([&]{return web->title()==title;})&&web->url().fileName()=="index_"+lang+".html",
              "The overview did not load the localized project name");
        const QString ready=QStringLiteral(
            "document.querySelector('h1').textContent===document.title && "
            "document.querySelector('header img').naturalWidth>0 && "
            "document.body.scrollWidth<=innerWidth && "
            "(document.documentElement.lang==='cs' ? !document.querySelector('main p').hidden : "
            "document.querySelector('#preview').naturalWidth>0)");
        check(wait([&]{
            auto result=std::make_shared<QVariant>();
            web->page()->runJavaScript(ready,[result](const QVariant& value){*result=value;});
            return wait([&]{return result->isValid();})&&result->toBool();
        }),"Missing project branding, preview or empty state");
    }
    zima::app::create_directory_from_prototype(root,"Plain",{});
    check(!QFileInfo::exists(root+"/Plain/0000-index"),"Empty directory creation now adds metadata");
    zima::app::create_directory_from_prototype(root,"From plain",root+"/Plain");
    {QSettings m(root+"/From plain/0000-index/metadata.ini",QSettings::IniFormat);
        check(m.value("Directory/Label/it")=="From plain","Unlabelled prototype lost the entered name");}
    bool collision=false;try{zima::app::create_directory_from_prototype(root,"New project",prototype);}catch(const std::exception&){collision=true;}
    check(collision&&QFileInfo::exists(root+"/New project/Parts/example.prtz"),"Collision changed an existing folder");
    bool recursive=false;try{zima::app::create_directory_from_prototype(prototype,"recursive",prototype);}catch(const std::exception&){recursive=true;}
    check(recursive&&!QFileInfo::exists(prototype+"/recursive"),"Prototype copied into itself");
    const auto open=[&] {
        auto* sources=open_source_group(manager);
        QTimer::singleShot(0,[&]{auto* menu=manager.findChild<QMenu*>("fileManagerSourceMenu");check(menu,"Prototype source menu missing");menu->findChild<QAction*>("fileManagerSourceProperties")->trigger();menu->close();});
        sources->customContextMenuRequested(source_point(sources,0));flush();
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
