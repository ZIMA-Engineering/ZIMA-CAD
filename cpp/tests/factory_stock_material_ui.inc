void verify_factory_stock_materials(QApplication& application) {
    QTemporaryDir preferences;check(preferences.isValid(),"Missing private File Manager preferences");
    const auto factory=QFileInfo("config").absoluteFilePath();
    const QString stocks=factory+"/lib/03-ENGINEERING-TABLES/15-SEMI-FINISHED";
    const auto settle=[&]{QElapsedTimer timer;timer.start();while(timer.elapsed()<250){application.processEvents();QThread::msleep(5);}};
    QString modal_failure;
    QTimer modal_guard;
    QObject::connect(&modal_guard,&QTimer::timeout,[&] {
        if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            modal_failure=box->text();box->reject();
        }
    });
    modal_guard.start(50);
    for(const auto* language:{"cs","en","de","fr","ru"}) {
        zima::app::ApplicationSettings settings;settings.language=language;
        settings.config_path=preferences.filePath(QString(language)+".ini");
        settings.local_config_path=settings.config_path;
        settings.base_config_path=factory+"/config.ini";settings.file_manager.default_view="files";
        const auto materials=factory+"/materials";
        settings.file_manager.sources={{"stock","Stock",stocks,stocks,true,false,false},
            {"materials","Materials",materials,materials,true,false,false}};
        std::cout<<"Factory File Manager language="<<language<<" opening\n";
        zima::app::FileManagerTab tab(settings,preferences.path());tab.resize(1200,750);tab.show();
        const auto inspect=[&](const QString& folder,int count,const QStringList& keys,const QString& metadata_root) {
            std::cout<<"Factory File Manager folder="<<folder.toStdString()<<'\n';
            tab.navigate(folder);settle();auto* files=tab.findChild<QTreeWidget*>("fileManagerFiles");
            if(!modal_failure.isEmpty())throw std::runtime_error(modal_failure.toStdString());
            check(files&&files->topLevelItemCount()==count,"Factory File Manager omitted or duplicated native entries");
            QSettings labels(metadata_root+"/0000-index/metadata.ini",QSettings::IniFormat);
            QStringList headings;for(int column=0;column<files->columnCount();++column)headings.push_back(files->headerItem()->text(column));
            for(const auto& key:keys) {
                const auto expected=labels.value("Parameters/"+key+"/Label/"+language).toString();
                check(!expected.isEmpty()&&headings.contains(expected),"Factory metadata heading is missing or untranslated");
            }
            return files;
        };
        auto* stock=inspect(stocks+"/16-HOLLOW-SECTIONS/01-SHS",76,{"name","standard","stock","material","quantity","mass"},stocks);
        const auto image=stock->topLevelItem(0)->data(0,Qt::UserRole+4).toString();
        check(!image.isEmpty()&&QImage(image).size()==QSize(320,240)&&!stock->topLevelItem(0)->icon(1).isNull(),"File Manager did not discover/display the native thumbnail");
        inspect(factory+"/materials/07_wood/solid_timber",4,{"MATERIAL_NAME","MASS_DENSITY","CONDITION","SOURCE_URL"},factory+"/materials/07_wood/solid_timber");
        inspect(factory+"/materials/07_wood/wood_based_panels",1,{"MATERIAL_NAME","MASS_DENSITY","CONDITION","SOURCE_URL"},factory+"/materials/07_wood/wood_based_panels");
        inspect(factory+"/materials/04_plastics/polystyrenes",6,{"MATERIAL_NAME","MASS_DENSITY","CONDITION","SOURCE_URL"},factory+"/materials/04_plastics/polystyrenes");
    }
    std::cout<<"Factory stock/material File Manager: row counts, inherited CAD columns, thumbnail source and five-language labels passed\n";
}
