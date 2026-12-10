static int verify_import_origin_ui(QApplication& application,const std::filesystem::path& directory) {
    try {
        const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        const auto source=qEnvironmentVariable("ZIMA_VERIFY_IMPORT_ORIGIN_SOURCE",
            "build/verification/import-origin-box-1208.prtz");
        std::vector<kernel::BodyResult> calculated;
        const auto fixture=document::PartDocument::load(std::filesystem::u8path(source.toStdString()),&calculated);
        const auto feature=std::ranges::find(fixture.history,document::FeatureKind::ImportedStep,&document::HistoryContainer::feature_kind);
        check(feature!=fixture.history.end(),"Origin GUI fixture has no import");const auto id=feature->id;
        for(const auto* language:{"cs","en","de","fr","ru"}) {
            QTemporaryDir settings_dir;check(settings_dir.isValid(),"Origin GUI settings failed");
            QSettings ini(settings_dir.filePath("config.ini"),QSettings::IniFormat);
            ini.setValue("Application/Language",QString::fromLatin1(language));
            ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));ini.sync();
            auto settings=ApplicationSettings::load(settings_dir.path());apply_application_translations(application,settings);
            AssemblyWorkspaceWindow window(QString::fromStdWString(directory.wstring()),settings_dir.path());
            window.resize(1400,950);window.show();
            const auto path=directory/(std::string("import-origin-")+language+".prtz");fixture.save(path,calculated);
            check(window.open_document_path(QString::fromStdWString(path.wstring())),"Origin GUI fixture failed to open");flush();
            const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
                auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",args}}.dump()));
                if(!result.ok)throw std::runtime_error(result.message);flush();return result.data;
            };
            run("body.activate",{{"body",fixture.body_owner_for_object(id)->scope.id}});
            const auto invoke=[&](bool cancel) {
                auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
                for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==id&&(*it)->data(0,Qt::UserRole+3)=="part-container"){row=*it;break;}
                check(row,"Origin GUI import row missing");tree->setCurrentItem(row);tree->scrollToItem(row);flush();bool invoked=false;
                QTimer::singleShot(0,&window,[&] {
                    auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
                    auto* action=menu->findChild<QAction*>("transformImportedToOriginAction");
                    if(!action||!action->isEnabled()||action->text()!=settings.qt_translations.value("Transform to origin")||
                        action->toolTip()!=settings.qt_translations.value("Keep the geometry in place and reset its placement relative to the Body origin.")||action->icon().pixmap(24,24).isNull()){menu->close();return;}
                    menu->setActiveAction(action);invoked=true;
                    if(cancel) {menu->grab().save(QString::fromStdWString((directory/(std::string("origin-menu-")+language+"-"+settings.theme.toStdString()+".png")).wstring()));menu->close();return;}
                    QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);
                });
                tree->customContextMenuRequested(tree->visualItemRect(row).center());flush();
                check(invoked,"Localized Transform to origin action is missing or disabled");
            };
            const auto revision=run("documents");const auto count=kernel::body_calculation_count.load();
            for(const auto* theme:{"light","dark","light"}) {
                settings.theme=QString::fromLatin1(theme);apply_application_appearance(application,settings);flush();invoke(true);
                check(run("documents")==revision&&kernel::body_calculation_count.load()==count,"Opening origin menu changed the document or calculated geometry");
            }
            QElapsedTimer timer;timer.start();invoke(false);
            std::cout<<"Transform to origin GUI language="<<language<<" complete_ms="<<timer.nsecsElapsed()/1e6<<std::endl;
            run("save");const auto saved=document::PartDocument::load(path);
            check(saved.find_container(id)->placement==document::Placement{},"Origin menu did not reset placement");
            check(saved.appearance==fixture.appearance&&saved.history.size()==fixture.history.size(),"Origin menu changed appearance or history count");
            const auto done=run("documents");const auto done_count=kernel::body_calculation_count.load();invoke(false);
            check(run("documents")==done&&kernel::body_calculation_count.load()==done_count,"Repeated context command was not a no-op");
            run("undo");run("save");check(document::PartDocument::load(path).find_container(id)->placement==feature->placement,"Origin GUI Undo lost placement");
            run("redo");run("save");check(document::PartDocument::load(path).find_container(id)->placement==document::Placement{},"Origin GUI Redo lost reset");
            window.grab().save(QString::fromStdWString((directory/(std::string("origin-result-")+language+".png")).wstring()));
            window.close();flush();
        }
        std::cout<<"Transform to origin GUI: all five languages, Light/Dark/Light, context dismissal, execution, no-op, Undo/Redo and native persistence passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
