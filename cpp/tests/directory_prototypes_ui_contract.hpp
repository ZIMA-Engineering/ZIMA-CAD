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
    settings.base_config_path=temp.filePath("config/config.ini");
    const QString sheet_logo="/0000-index/company-logo.svg";
    touch(prototype+sheet_logo);
    settings.file_manager.sources.push_back({"custom-test","Work",root,root,true,false,false});
    settings.resolved_paths["DirectoryPrototypes"]=prototypes;settings.resolved_paths["MetadataPrototypes"]=templates;
    zima::app::FileManagerTab manager(settings,root);manager.resize(1200,850);manager.show();application.processEvents();
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    auto* create=manager.findChild<QPushButton*>("fileManagerNewDirectory");check(create&&create->isEnabled(),"Prototype creation unavailable");
    create->click();flush();auto* naming=manager.findChild<QDialog*>("pathNameDialog");check(naming,"Prototype naming missing");
    auto* choices=naming->findChild<QComboBox*>("fileManagerDirectoryPrototype");
    check(choices&&choices->count()==2&&choices->currentData().toString().isEmpty(),"Empty folder is not the default");
    choices->setCurrentIndex(1);naming->findChild<QLineEdit*>("pathName")->setText("New project");
    naming->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
    check(bytes(root+"/New project/Parts/example.prtz")==bytes(prototype+"/Parts/example.prtz"),"Native prototype bytes changed");
    {QSettings m(root+"/New project/Parts/0000-index/metadata.ini",QSettings::IniFormat);check(m.value("Directory/Id")!="prototype-child","Cloned directory reused prototype identity");}
    const QStringList languages{"cs","en","de","fr","ru","pl","it"};
    const auto created=root+"/New project";
    check(bytes(created+sheet_logo)==bytes(prototype+sheet_logo),"Unrelated template logo changed");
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
    check(QFileInfo(clone+"/0000-index/thumbnails").isDir()&&
          QDir(clone+"/0000-index/thumbnails").entryList(QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden).isEmpty(),
          "New project should have an empty thumbnails folder");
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
    const auto shared=settings.default_company_logo();
    const auto stock=bytes(":/zima/branding/lockup-light.svg");
    check(shared==temp.filePath("config/branding/company-logo.svg")&&bytes(shared)==stock&&
          bytes(clone+sheet_logo).replace("\r\n","\n")==QByteArray(stock).replace("\r\n","\n"),
          "Fresh installation or template lost the ZIMA-CAD logo");
    const auto custom=bytes(":/zima/branding/ZIMA-Engineering.svg");
    {QFile file(shared);check(file.open(QIODevice::WriteOnly)&&file.write(custom)==custom.size(),"Default logo is not editable");}
    auto branded=settings;
    branded.resolved_paths["DirectoryPrototypes"]=QFileInfo(factory).absolutePath();
    const auto make_project=[&](const QString& name,const QString& selected){
        branded.file_manager.company_logo=selected;
        zima::app::FileManagerTab files(branded,root);files.resize(1120,760);files.show();flush();
        files.findChild<QPushButton*>("fileManagerNewDirectory")->click();flush();
        auto* dialog=files.findChild<QDialog*>("pathNameDialog");check(dialog,"New project dialog missing");
        auto* box=dialog->findChild<QComboBox*>("fileManagerDirectoryPrototype");
        const int row=box->findText("Engineering project");check(row>0,"Factory project is unavailable or preselected");
        box->setCurrentIndex(row);dialog->findChild<QLineEdit*>("pathName")->setText(name);
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        return root+"/"+name;
    };
    const auto personal=make_project("Personal",{});
    check(bytes(personal+sheet_logo)==custom&&bytes(shared)==custom,"User logo was reset or not copied");
    const auto selected=temp.filePath("Žluté logo.PNG");
    check(QFile::copy(factory+logo,selected),"Cannot create custom logo fixture");
    const auto raster=make_project("Raster",selected);
    check(bytes(raster+"/0000-index/company-logo.png")==bytes(selected)&&!QFileInfo::exists(raster+sheet_logo)&&
          bytes(raster+logo)==bytes(factory+logo)&&QFile::remove(selected),"Explicit PNG did not override the shared SVG");
    check(bytes(make_project("Unavailable",selected)+sheet_logo)==custom,"Missing logo bypassed the default");
    const auto webp=temp.filePath("logo.webp");
    {QFile file(webp);const auto pixel=QByteArray::fromBase64("UklGRiIAAABXRUJQVlA4IBYAAAAwAQCdASoBAAEADsD+JaQAA3AAAAAA");
        check(file.open(QIODevice::WriteOnly)&&file.write(pixel)==pixel.size(),"Cannot create WebP fixture");}
    const auto web_project=make_project("WebP",webp);
    check(bytes(web_project+"/0000-index/company-logo.webp")==bytes(webp),"WebP was not copied");
    for(const auto& ext:QStringList{"jpg","jpeg"}){
        const auto jpeg=temp.filePath("company."+ext);
        check(QImage(factory+logo).save(jpeg,"JPEG")&&
              bytes(make_project(ext,jpeg)+"/0000-index/company-logo."+ext)==bytes(jpeg),"JPEG logo changed");
    }
    {QFile file(shared);check(file.open(QIODevice::WriteOnly)&&file.write(stock)==stock.size(),"Cannot change shared logo");}
    const auto explicit_svg=temp.filePath("Chosen.SVG");
    check(QFile::copy(personal+sheet_logo,explicit_svg)&&bytes(make_project("Chosen",explicit_svg)+sheet_logo)==custom&&
          bytes(personal+sheet_logo)==custom&&bytes(factory+sheet_logo)==bytes(clone+sheet_logo),
          "Changing the logo affected another project or its template");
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
            "getComputedStyle(document.body).backgroundColor==='rgb(255, 255, 255)' && "
            "getComputedStyle(document.querySelector('h1')).fontSize==='30px' && "
            "document.querySelector('#logo').currentSrc.endsWith('/company-logo.svg') && "
            "document.querySelector('#logo').naturalWidth>0 && document.querySelector('#logo').height===40 && "
            "document.body.scrollWidth<=innerWidth && "
            "(document.documentElement.lang==='cs' ? (document.querySelector('#preview').hidden && "
            "!document.querySelector('#preview').hasAttribute('src') && !document.querySelector('main').textContent.trim()) : "
            "document.querySelector('#preview').naturalWidth>0)");
        const auto inspect=[&](const QString& script){
            auto result=std::make_shared<QVariant>();
            web->page()->runJavaScript(script,[result](const QVariant& value){*result=value;});
            return wait([&]{return result->isValid();})&&result->toBool();
        };
        check(wait([&]{return inspect(ready);}),"Missing project branding, preview or empty state");
        if(lang=="cs"){
            for(const auto* theme:{"light","dark","light"}){
                local.theme=theme;zima::app::apply_application_appearance(application,local);
                check(wait([&]{return inspect(ready+" && document.documentElement.dataset.zimaTheme==='"+
                                              local.theme+"'");}),"Project sheet changed contrast on theme switch");
            }
            browser.navigate(raster);
            check(wait([&]{return web->title()=="Raster"&&inspect(
                "document.querySelector('#logo').currentSrc.endsWith('/company-logo.png') && "
                "document.querySelector('#logo').naturalWidth===32");}),"Project retained an external logo dependency");
            browser.navigate(web_project);
            check(wait([&]{return web->title()=="WebP"&&inspect(
                "document.querySelector('#logo').currentSrc.endsWith('/company-logo.webp') && "
                "document.querySelector('#logo').naturalWidth===1");}),"WebEngine did not display the WebP logo");
        }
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
    const auto properties=[&](zima::app::FileManagerTab& owner) {
        auto* sources=open_source_group(owner);
        QTimer::singleShot(0,[&]{auto* menu=owner.findChild<QMenu*>("fileManagerSourceMenu");check(menu,"Prototype source menu missing");menu->findChild<QAction*>("fileManagerSourceProperties")->trigger();menu->close();});
        sources->customContextMenuRequested(source_point(sources,0));flush();
        auto* d=owner.findChild<QDialog*>("fileManagerDirectoryEditor");check(d,"Directory Properties missing");return d;
    };
    const auto open=[&]{return properties(manager);};
    auto* dialog=open();dialog->findChild<QPushButton*>("fileManagerLoadMetadataTemplate")->click();
    auto* table=dialog->findChild<QTableWidget*>("fileManagerDirectoryParameters");
    check(table&&table->rowCount()==3&&table->item(1,2)->text()=="material"&&table->item(2,2)->text().isEmpty(),
          "Template did not merge definitions before the insertion row");
    dialog->findChild<QTabWidget*>("fileManagerDirectoryPropertiesTabs")->setCurrentIndex(2);flush();
    auto* up=dialog->findChild<QPushButton*>("fileManagerDirectoryParameterUp");
    auto* down=dialog->findChild<QPushButton*>("fileManagerDirectoryParameterDown");
    auto order=[&](int row){return table->cellWidget(row,0)->findChild<QCheckBox*>();};
    auto remove=[&](int row){return table->cellWidget(row,1)->findChild<QPushButton*>();};
    check(up&&down&&!up->isEnabled()&&!down->isEnabled()&&!table->cellWidget(2,0)&&
          remove(0)->isVisible()&&!remove(2)->isVisible(),"Prompt and move control state");
    const auto edit=[&](int row,int column,const QString& text){
        const auto point=table->visualRect(table->model()->index(row,column)).center();
        QTest::mouseClick(table->viewport(),Qt::LeftButton,Qt::NoModifier,point);application.processEvents();
        auto* editor=table->findChild<QLineEdit*>();
        check(editor&&editor->isVisible(),"One click did not open a parameter editor");
        editor->selectAll();QTest::keyClicks(editor,text);QTest::keyClick(editor,Qt::Key_Return);flush();
    };
    edit(2,1,"finish");
    check(table->item(2,2)->text()=="finish","Editing the insertion row did not commit the ID");
    check(table->rowCount()==4,"Green arrow did not create exactly one new row");
    check(remove(2)->isVisible()&&!remove(3)->isVisible(),"New row has incorrect remove control");
    order(2)->click();
    check(up->isEnabled()&&!down->isEnabled(),"Last row ordering");
    up->click();flush();
    check(order(1)->isChecked()&&!order(2)->isChecked()&&table->item(1,2)->text()=="finish"&&
          table->item(2,4)->text()=="Material-en","Moving the row lost a label or selection");
    order(0)->click();
    check(!order(1)->isChecked()&&!up->isEnabled()&&down->isEnabled(),"Ordering must select only one row");
    edit(1,4,"Finish");
    check(order(0)->isChecked(),"Editing selected a row for ordering");
    down->click();flush();remove(0)->click();flush();
    check(table->rowCount()==3&&table->item(0,2)->text()=="note"&&order(0)->isChecked()&&
          !up->isEnabled(),"Removing a preceding row lost the selected identity");
    remove(0)->click();flush();
    check(!up->isEnabled()&&!down->isEnabled(),"Removing the ordered row left stale controls");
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
    const auto index=personal+"/0000-index", thumbs=index+"/thumbnails";
    const auto photo=thumbs+"/Náhled 1.jpg", other=thumbs+"/Preview.png", replacement=thumbs+"/New.png";
    QImage sample(320,180,QImage::Format_RGB32);sample.fill(Qt::darkCyan);
    check(sample.save(photo,"JPEG")&&sample.save(other,"PNG"),"Image fixtures missing");
    QImage portrait(120,240,QImage::Format_RGB32);portrait.fill(Qt::darkYellow);
    check(portrait.save(replacement,"PNG"),"Portrait fixture missing");
    const auto capture=qEnvironmentVariable("ZIMA_VERIFY_DIRECTORY_CAPTURE");
    const auto real_image=qEnvironmentVariable("ZIMA_TEST_PROJECT_THUMBNAIL");
    if(!real_image.isEmpty())check(QFile::copy(real_image,thumbs+"/Sample.jpg"),"Cannot copy sample");
    const auto original_sheet=bytes(index+"/index_cs.html"),original_data=bytes(index+"/metadata.ini");
    auto options=settings;options.language="cs";options.theme="dark";
    options.file_manager.default_view="overview";
    options.file_manager.sources={{"custom-test","Personal",personal,personal,true,false,false}};
    {QSettings ini(temp.filePath("config.ini"),QSettings::IniFormat);ini.setValue("Application/Language","cs");ini.sync();}
    zima::app::apply_application_translations(application,zima::app::ApplicationSettings::load(temp.path()));
    zima::app::apply_application_appearance(application,options);
    zima::app::FileManagerTab page(options,personal,personal);page.resize(1320,940);page.show();flush();
    auto* web=page.findChild<QWebEngineView*>("fileManagerOverviewWeb");
    check(web&&wait([&]{return web->title()=="Personal";}),"Personal project sheet missing");
    // JPEG and PNG can share the same dimensions. Wait for the requested
    // file to finish loading before accepting its size after a reload.
    const auto displayed=[&](const QString& target,int width) {
        return wait([&]{
            auto ready=std::make_shared<QVariant>();
            web->page()->runJavaScript(QStringLiteral(
                "(() => {const image=document.querySelector('#preview');"
                "return !!image && image.complete && !image.hidden && image.currentSrc.endsWith('/%1')"
                " && image.naturalWidth===%2;})()").arg(QFileInfo(target).fileName()).arg(width),
                                       [ready](const QVariant& data){*ready=data;});
            return wait([&]{return ready->isValid();})&&ready->toBool();
        });
    };
    const auto appearance=[&]{
        auto* d=properties(page);
        auto* tabs=d->findChild<QTabWidget*>("fileManagerDirectoryPropertiesTabs");
        tabs->setCurrentIndex(1);flush();
        check(!d->findChild<QLabel*>("fileManagerDirectoryLogoPreview")->pixmap().isNull(),"Tree icon not previewed");
        return d;
    };
    const auto browse=[&](QDialog* d,const QString& path,const QString& start) {
        bool opened=false,correct=false;
        int ticks=0;
        QTimer timer;timer.setInterval(25);
        QObject::connect(&timer,&QTimer::timeout,d,[&]{
            auto* picker=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
            if(!picker)return;
            if(++ticks>80){picker->reject();return;}
            if(opened)return;
            auto* list=picker->findChild<QListView*>("listView");
            if(ticks<7)return;
            opened=true;
            correct=picker->directory().absolutePath()==start && list && list->isVisible() &&
                list->viewMode()==QListView::IconMode && list->iconSize().width()>=100;
            if(!capture.isEmpty()&&path==photo)picker->grab().save(capture+"/chooser.png");
            if(path.isEmpty()){picker->reject();return;}
            const auto rootIndex=list->rootIndex();
            const auto hit=list->model()->match(list->model()->index(0,0,rootIndex),
                Qt::DisplayRole,QFileInfo(path).fileName(),1,Qt::MatchExactly);
            if(hit.isEmpty()){opened=false;return;}
            list->scrollTo(hit.front());
            QTest::mouseClick(list->viewport(),Qt::LeftButton,Qt::NoModifier,list->visualRect(hit.front()).center());
            QMetaObject::invokeMethod(picker,"accept",Qt::QueuedConnection);
        });
        timer.start();d->findChild<QPushButton*>("fileManagerDirectoryPreviewBrowse")->click();timer.stop();flush();
        check(opened&&correct,"Image grid did not start in the project thumbnail folder");
        if(!path.isEmpty())check(d->findChild<QLineEdit*>("fileManagerDirectoryPreview")->text()==path,
                                  "Image selection failed");
    };
    const auto close=[&](QDialog* d,QDialogButtonBox::StandardButton button) {
        QPointer<QDialog> alive=d;d->findChild<QDialogButtonBox*>()->button(button)->click();flush();
        check(!alive||!alive->isVisible(),"Directory dialog unexpectedly stayed open");
    };
    auto* cover=appearance();
    auto* picture=cover->findChild<QLabel*>("fileManagerDirectoryImagePreview");
    auto* mode=cover->findChild<QComboBox*>("fileManagerDirectoryLogoMode");
    check(picture&&picture->pixmap().isNull(),"New project has an unexpected cover");
    mode->setCurrentIndex(0);
    check(cover->findChild<QLabel*>("fileManagerDirectoryLogoPreview")->pixmap().isNull()&&
          cover->findChild<QPushButton*>("fileManagerDirectoryPreviewBrowse")->isEnabled(),"Cover tied to tree logo");
    mode->setCurrentIndex(2);
    browse(cover,photo,thumbs);
    check(picture->pixmap().height()>46&&std::abs(picture->pixmap().width()*9-picture->pixmap().height()*16)<20,
          "Project preview is missing or distorted");
    if(!real_image.isEmpty())browse(cover,thumbs+"/Sample.jpg",thumbs);
    if(!capture.isEmpty()){
        cover->grab().save(capture+"/appearance.png");
        auto* tabs=cover->findChild<QTabWidget*>("fileManagerDirectoryPropertiesTabs");
        tabs->setCurrentIndex(2);flush();cover->grab().save(capture+"/parameters.png");tabs->setCurrentIndex(1);
    }
    for(const auto* theme:{"light","dark","light"}) {
        options.theme=theme;zima::app::apply_application_appearance(application,options);flush();
        check(!picture->pixmap().isNull()&&!cover->findChild<QLabel*>("fileManagerDirectoryLogoPreview")->pixmap().isNull(),
              "Changing theme lost the image preview");
    }
    close(cover,QDialogButtonBox::Cancel);
    check(!QFileInfo::exists(index+"/01.jpg")&&bytes(index+"/metadata.ini")==original_data,"Cancel wrote project data");
    for(const auto& path:{photo,other,replacement}) {
        auto* d=appearance();browse(d,path,thumbs);close(d,QDialogButtonBox::Ok);
        const auto target=index+"/01."+QFileInfo(path).suffix();
        check(bytes(target)==bytes(path),"OK did not preserve the original project cover bytes");
        check(displayed(target,QImageReader(path).size().width()),"HTML did not show the current project cover");
        if(path!=photo)check(!QFileInfo::exists(index+"/01.jpg"),"Prior JPEG masks the selected PNG");
    }
    check(bytes(index+"/index_cs.html")==original_sheet&&bytes(index+"/metadata.ini")==original_data&&
          bytes(personal+sheet_logo)==custom,"Cover-only edit changed HTML, metadata or company logo");
    check(QFile::copy(photo,index+"/01_cs.jpg")&&QFile::copy(photo,index+"/01_de.jpg"),"Localized fixture");
    cover=appearance();browse(cover,other,thumbs);close(cover,QDialogButtonBox::Ok);
    check(bytes(index+"/01_cs.png")==bytes(other)&&bytes(index+"/01_de.jpg")==bytes(photo)&&
          bytes(index+"/01.png")==bytes(replacement),"Localized cover edit escaped its language");
    cover=appearance();browse(cover,replacement,thumbs);
    check(QFile::remove(replacement),"Missing-source fixture");
    cover->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
    check(cover->isVisible()&&bytes(index+"/01_cs.png")==bytes(other),"Failed replacement lost old cover");
    close(cover,QDialogButtonBox::Cancel);
    check(QDir(index).rename("thumbnails","saved-thumbnails"),"Cannot test fallback");
    cover=appearance();browse(cover,{},index);close(cover,QDialogButtonBox::Cancel);
    std::cout<<"Directory prototype copy/collision/identity and metadata merge/Cancel/OK/localization passed\n";
}
