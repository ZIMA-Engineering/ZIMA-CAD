#pragma once

inline void verify_work_examples(QApplication& application) {
    auto settings=zima::app::ApplicationSettings::load();
    const auto source=std::ranges::find(settings.file_manager.sources,QString("documentation"),&zima::app::FileManagerSource::id);
    check(source!=settings.file_manager.sources.end()&&source->factory&&source->read_only,"Work examples factory source missing");
    const auto root=source->resolved_path+"/work-examples",leaf=root+"/01-FAN";
    check(QFileInfo::exists(leaf+"/01-blade.prtz")&&QFileInfo::exists(leaf+"/02-fan.prtz"),"Native work examples missing");
    const auto wait=[&](auto predicate){QElapsedTimer timer;timer.start();while(!predicate()&&timer.elapsed()<15000){application.processEvents();QThread::msleep(10);}check(predicate(),"Work examples UI timed out");};
    zima::app::FileManagerTab manager(settings,root,leaf);manager.resize(1200,850);manager.show();
    auto* web=manager.findChild<QWebEngineView*>("fileManagerOverviewWeb");
    auto* views=manager.findChild<QTabWidget*>("fileManagerViews");
    auto* files=manager.findChild<QTreeWidget*>("fileManagerFiles");
    bool loaded=false;QObject::connect(web,&QWebEngineView::loadFinished,&manager,[&](bool ok){loaded=ok;});
    QString opened;manager.open_file_requested=[&](const QString& path){opened=path;};
    for(const auto* language:{"cs","en","de","fr","ru"}) {
        loaded=false;settings.language=language;manager.reload_settings(settings);views->setCurrentIndex(0);
        wait([&]{return loaded&&web->url().toLocalFile()==leaf+"/0000-index/index_"+language+".html";});
        struct State {bool done{};QVariant value;};auto state=std::make_shared<State>();
        web->page()->runJavaScript("document.documentElement.lang",[state](const QVariant& v){state->value=v;state->done=true;});
        wait([&]{return state->done;});check(state->value.toString()==language,"Wrong example guide language");
        views->setCurrentIndex(1);unsigned found{};
        for(int i=0;i<files->topLevelItemCount();++i) {
            auto* item=files->topLevelItem(i);const auto name=item->text(0);
            if(name!="01-blade.prtz"&&name!="02-fan.prtz")continue;
            opened.clear();files->itemDoubleClicked(item,0);
            check(opened==leaf+"/"+name,"Native example did not open from Files");++found;
        }
        check(found==2,"Files did not expose both native examples");
    }
    std::cout<<"Work examples: factory root, five localized HTML guides and native Files opening passed\n";
}
