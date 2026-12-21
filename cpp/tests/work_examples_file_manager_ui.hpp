#pragma once

inline void verify_work_examples(QApplication& application) {
    auto settings=zima::app::ApplicationSettings::load();
    const auto source=std::ranges::find(settings.file_manager.sources,QString("documentation"),&zima::app::FileManagerSource::id);
    check(source!=settings.file_manager.sources.end()&&source->factory&&source->read_only,"Work examples factory source missing");
    const auto root=source->resolved_path+"/work-examples";
    const auto wait=[&](auto predicate){QElapsedTimer timer;timer.start();while(!predicate()&&timer.elapsed()<15000){application.processEvents();QThread::msleep(10);}check(predicate(),"Work examples UI timed out");};
    {
    zima::app::FileManagerTab manager(settings,source->resolved_path,source->resolved_path);manager.resize(1200,850);manager.show();
    auto* web=manager.findChild<QWebEngineView*>("fileManagerOverviewWeb");
    auto* views=manager.findChild<QTabWidget*>("fileManagerViews");
    auto* files=manager.findChild<QTreeWidget*>("fileManagerFiles");
    bool loaded=false;QObject::connect(web,&QWebEngineView::loadFinished,&manager,[&](bool ok){loaded=ok;});
    const auto javascript=[&](const QString& code){
        struct State{bool done{};QVariant value;};auto state=std::make_shared<State>();
        web->page()->runJavaScript(code,[state](const QVariant& value){state->value=value;state->done=true;});
        wait([&]{return state->done;});return state->value;
    };
    QString opened;manager.open_file_requested=[&](const QString& path){opened=path;};
    for(const auto* language:{"cs","en","de","fr","ru"}) {
        settings.language=language;loaded=false;manager.reload_settings(settings);manager.navigate(source->resolved_path);views->setCurrentIndex(0);
        wait([&]{return loaded&&web->url().toLocalFile()==source->resolved_path+"/0000-index/index_"+language+".html";});
        auto* tree=manager.findChild<QTreeView*>("fileManagerSourceTree_documentation");
        check(tree,"Guide category Tree missing");wait([&]{return tree->model()->rowCount(tree->rootIndex())>=6;});
        check(tree->model()->rowCount(tree->rootIndex())==6,"Guides Tree must show exactly six top-level categories");
        check(javascript("document.querySelectorAll('.guide-category').length").toInt()==6,"Guide landing page categories missing");
        loaded=false;javascript("document.querySelector('a[href*=\"0300-part/\"]').click()");
        wait([&]{return loaded&&manager.current_directory()==source->resolved_path+"/0300-part";});
        check(javascript("document.querySelectorAll('.guide-category').length").toInt()==9,"Part guide groups missing");
        loaded=false;javascript("document.querySelector('a[href*=\"02-modeling/\"]').click()");
        wait([&]{return loaded&&manager.current_directory()==source->resolved_path+"/0300-part/02-modeling";});
        loaded=false;javascript("document.querySelector('a[href*=\"/command-fillet/\"]').click()");
        wait([&]{return loaded&&manager.current_directory()==source->resolved_path+"/command-fillet";});
        check(javascript("document.documentElement.lang").toString()==language,"Guide navigation lost application language");
        opened.clear();javascript("document.querySelector('a[href$=\"CUBES-FILLETS.prtz\"]').click()");
        wait([&]{return opened==source->resolved_path+"/command-fillet/CUBES-FILLETS.prtz";});
        views->setCurrentIndex(1);bool found=false;
        for(int i=0;i<files->topLevelItemCount();++i)if(files->topLevelItem(i)->text(0)=="CUBES-FILLETS.prtz")found=true;
        check(found,"Guide link did not refresh the Files tab with the native Fillet example");
    }
    }
    for(const auto& group:std::vector<std::pair<QString,QStringList>>{
            {"05-SPHERICAL-4R",{"Spherical-4R.asmz","Base.prtz","Crank.prtz","Coupler.prtz","Rocker.prtz",
                                "Pin-A.prtz","Pin-B.prtz","Pin-C.prtz","Pin-D.prtz"}},
            {"06-VALVE-TRAIN",{"Valve-Train.asmz","ArcCam.prtz","Roller.prtz","Valve.prtz","Guide.prtz","Spring.prtz"}},
            {"07-ARCH-BRIDGE",{"Arch-Bridge.prtz"}},
            {"10-CFD",{"NACA-0012-8m.prtz"}},
            {"08-WANKEL",{"Wankel.asmz","Housing.prtz","Eccentric.prtz","Rotor.prtz"}},
            {"09-WANKEL-GEARED",{"Wankel-Geared.asmz","Housing.prtz","Eccentric.prtz","Rotor.prtz","Pinion.prtz"}},
            {"01-FAN",{"01-blade.prtz","02-fan.prtz"}},
            {"02-COMMANDS",{"01-extrusion.prtz","02-extrusion.prtz","03-extrusion.prtz",
                "04-edge-treatment.prtz","05-edge-treatment.prtz","06-edge-treatment.prtz",
                "07-curved-sweep.prtz","08-three-section-blend.prtz","09-curve-network-bowl.prtz"}},
            {"../command-fillet",{"CUBES-FILLETS.prtz"}}}) {
    const auto leaf=QDir::cleanPath(root+"/"+group.first);
    for(const auto& name:group.second)check(QFileInfo::exists(leaf+"/"+name),"Native work example missing");
    zima::app::FileManagerTab manager(settings,source->resolved_path,leaf);manager.resize(1200,850);manager.show();
    auto* web=manager.findChild<QWebEngineView*>("fileManagerOverviewWeb");
    auto* views=manager.findChild<QTabWidget*>("fileManagerViews");
    auto* files=manager.findChild<QTreeWidget*>("fileManagerFiles");
    bool loaded=false;QObject::connect(web,&QWebEngineView::loadFinished,&manager,[&](bool ok){loaded=ok;});
    QString opened;manager.open_file_requested=[&](const QString& path){opened=path;};
    for(const auto* language:{"cs","en","de","fr","ru","it","pl"}) {
        loaded=false;settings.language=language;manager.reload_settings(settings);views->setCurrentIndex(0);
        wait([&]{return loaded&&web->url().toLocalFile()==leaf+"/0000-index/index_"+language+".html";});
        struct State {bool done{};QVariant value;};auto state=std::make_shared<State>();
        web->page()->runJavaScript("document.documentElement.lang",[state](const QVariant& v){state->value=v;state->done=true;});
        wait([&]{return state->done;});check(state->value.toString()==language,"Wrong example guide language");
        views->setCurrentIndex(1);unsigned found{};
        for(int i=0;i<files->topLevelItemCount();++i) {
            auto* item=files->topLevelItem(i);const auto name=item->text(0);
            if(!group.second.contains(name))continue;
            if(group.first=="05-SPHERICAL-4R"||group.first=="06-VALVE-TRAIN"||group.first=="07-ARCH-BRIDGE"||
               group.first=="08-WANKEL"||group.first=="09-WANKEL-GEARED"||group.first=="10-CFD") {
                const auto label=zima::app::localized_directory_label(leaf,language);
                check(!label.isEmpty()&&label!=group.first,"Missing native example directory label");
                const auto preview=item->data(0,Qt::UserRole+4).toString();
                check(preview==zima::app::document_thumbnail_path(leaf+"/"+name)&&
                      !item->icon(zima::app::file_preview_column).isNull(),"Missing native example preview");
                check(files->columnCount()>=6&&!item->text(5).isEmpty(),"Native example component label missing");
                if(QString(language)=="cs"&&name=="Wankel.asmz")
                    check(label=="Wankelův motor"&&item->text(5)==label,"Incorrect Czech Wankel label");
                if(QString(language)=="cs"&&name=="Valve.prtz")
                    check(label=="Vačka s ventilem a pružinou"&&item->text(5)=="Ventil s vidlicí","Incorrect Czech valve labels");
                if(QString(language)=="cs"&&name=="Arch-Bridge.prtz")
                    check(label=="Prostorový obloukový most"&&item->text(5)==label,"Incorrect Czech bridge label");
                if(QString(language)=="cs"&&name=="Crank.prtz")
                    check(label=="Sférický čtyřčlen"&&item->text(5)=="Klika","Incorrect Czech mechanism labels");
            }
            opened.clear();files->itemDoubleClicked(item,0);
            check(opened==leaf+"/"+name,"Native example did not open from Files");++found;
        }
        check(found==group.second.size(),"Files did not expose all native examples");
        if(group.first=="05-SPHERICAL-4R"&&QString(language)=="cs"&&qEnvironmentVariableIsSet("ZIMA_EXAMPLE_PREVIEW")){
            application.processEvents();
            check(manager.grab().save(qEnvironmentVariable("ZIMA_EXAMPLE_PREVIEW")),"Cannot capture example list");
        }
    }
    }
    std::cout<<"Work examples, localized previews and native document opening passed\n";
}
