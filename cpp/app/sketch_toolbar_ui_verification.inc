static int verify_sketch_toolbar_ui(QApplication& application,const std::filesystem::path& directory) {
    try {
        const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        for(const char* language:{"cs","en","de","fr","ru"})for(const char* theme:{"dark","light"}) {
            QTemporaryDir settings(QString::fromStdString((directory/"toolbar-XXXXXX").string()));
            check(settings.isValid(),"Toolbar settings directory unavailable");
            QSettings config(settings.filePath("config.ini"),QSettings::IniFormat);
            config.setValue("Application/Language",language);config.setValue("Application/Theme",theme);config.sync();
            AssemblyWorkspaceWindow window(settings.path());window.resize(1366,900);window.show();flush();
            auto part=document::PartDocument::create_default();auto sketch=sketcher::Sketch::create_default();
            auto feature=document::PartDocument::create_sketch_container();sketch.owner_container_id=feature.id;
            sketch.add_rectangle(0,0,40,20);part.history={feature};part.sketches={sketch};
            document::BodyHistoryGraph graph;const auto body=graph.create_body("Body");graph.insert({document::PartHistoryKind::Feature,feature.id});
            part.set_body_history(graph);part.resolve_constructions();
            const auto path=std::filesystem::path(settings.path().toStdString())/"toolbar.prtz";part.save(path);
            check(window.open_document_path(QString::fromStdString(path.string())),"Toolbar fixture could not open");flush();
            const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
                auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",args}}.dump()));
                if(!result.ok)throw std::runtime_error(result.message);flush();return result.data;
            };
            run("body.activate",{{"body",body}});
            auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==sketch.id&&(*it)->data(0,Qt::UserRole+3)=="part-sketch"){row=*it;break;}
            check(row,"Toolbar Sketch row missing");window.show_tree_item_properties(row);flush();
            auto* open=window.findChild<QPushButton*>("sketchOpenButton");check(open,"Toolbar Sketch editor missing");open->click();flush();
            auto* toolbar=window.findChild<QToolBar*>("toolsToolbar");check(toolbar,"Tools toolbar missing");
            const auto revision=run("documents");
            std::optional<std::pair<int,int>> geometry;
            const auto verify=[&] {
                std::optional<std::pair<int,int>> bounds;
                for(auto* action:toolbar->actions())if(auto* button=qobject_cast<QToolButton*>(toolbar->widgetForAction(action))) {
                    check(button->minimumWidth()==button->maximumWidth(),"Toolbar published a command before fixing its width");
                    if(!button->isVisible())continue;
                    const std::pair size{button->mapTo(&window,QPoint{}).x(),button->width()};
                    if(bounds)check(size==*bounds,"Toolbar command left edges or widths differ");else bounds=size;
                }
                check(bounds.has_value(),"Toolbar has no commands");
                if(geometry)check(bounds==geometry,"Sketch commands moved horizontally while switching tools");else geometry=bounds;
            };
            verify();
            for(int repeat=0;repeat<3;++repeat)for(const char* name:{"sketchSegmentAction","sketchCircleAction","sketchRectangleAction","sketchUniversalDimensionAction","sketchExternalReferenceAction","viewSelectionAction"}) {
                auto* action=window.findChild<QAction*>(name);check(action&&action->isEnabled(),"Toolbar test command unavailable");
                action->trigger();
                // Check synchronously as well as after the event queue: the
                // old queued width correction passed only the latter check.
                verify();flush();verify();
            }
            check(run("documents")==revision,"Tool selection modified the Sketch document");
            window.grab().save(QString::fromStdString((directory/(std::string("sketch-toolbar-")+language+"-"+theme+".png")).string()));
            window.findChild<QAction*>("finishSketchAction")->trigger();flush();
            if(auto* editor=window.findChild<QDialog*>("sketchPropertiesDialog"))editor->reject();flush();
            std::cout<<"Sketch toolbar "<<language<<' '<<theme<<": 18 transitions, synchronous/deferred alignment and unchanged document passed\n";
        }
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
