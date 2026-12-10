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
            auto* header=window.findChild<QWidget*>("sketchTreeConfirmation");
            auto* tree_ok=window.findChild<QToolButton*>("sketchTreeOk");
            auto* tree_cancel=window.findChild<QToolButton*>("sketchTreeCancel");
            auto* view_ok=window.findChild<QToolButton*>("sketchViewOk");
            auto* view_cancel=window.findChild<QToolButton*>("sketchViewCancel");
            auto* finish=window.findChild<QAction*>("finishSketchAction");
            auto* cancel=window.findChild<QAction*>("cancelSketchAction");
            const auto loaded=ApplicationSettings::load(settings.path());
            check(header&&header->isVisible()&&tree_ok&&tree_cancel&&view_ok&&view_cancel,"Sketch confirmation controls missing");
            check(tree->headerItem()->text(0)==loaded.qt_translations.value("SKETCHER")&&!tree->headerItem()->icon(0).isNull(),"Sketch heading not localized or missing its icon");
            check(tree_ok->defaultAction()==finish&&view_ok->defaultAction()==finish&&tree_cancel->defaultAction()==cancel&&view_cancel->defaultAction()==cancel,"Confirmation routes differ between View and Tree");
            check(!toolbar->actions().contains(finish)&&!toolbar->actions().contains(cancel),"Old right-panel confirmations remain");
            check(view_ok->isVisible()&&view_cancel->isVisible()&&view_ok->size()==QSize(64,64),"View confirmation size/visibility changed");
            check(tree_cancel->isEnabled()==cancel->isEnabled()&&view_cancel->isEnabled()==cancel->isEnabled(),"Cancel availability changed");
            auto* view=view_ok->parentWidget();
            check(view->rect().contains(view_ok->geometry())&&view->rect().contains(view_cancel->geometry()),"View buttons exceed the canvas");
            auto* guidance=window.findChild<QWidget*>("vladimirGuidanceOverlay");
            check(!guidance||!guidance->geometry().intersects(view_ok->geometry()),"Confirmation overlaps guidance");
            const QPoint gap(view_ok->geometry().right()+5,view_ok->geometry().center().y());
            check(view->childAt(gap)==nullptr,"Confirmation steals navigation between buttons");
            const auto calculations=kernel::body_calculation_count.load();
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
            // Exercise the real persistent preference and its Cancel path.
            for(bool enabled:{false,true}) {
                window.findChild<QAction*>("globalSettingsAction")->trigger();flush();
                auto* dialog=dynamic_cast<GlobalSettingsDialog*>(window.findChild<QDialog*>("globalSettingsDialog"));
                check(dialog,"Cannot open Settings during Sketch editing");
                auto* toggle=dialog->findChild<QCheckBox*>("globalSketchViewConfirmation");
                check(toggle&&toggle->text()==loaded.qt_translations.value("Show Sketcher confirmation in the View"),"Overlay preference not localized");
                toggle->setChecked(enabled);dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                check(view_ok->isVisible()==enabled&&view_cancel->isVisible()==enabled&&tree_ok->isVisible(),"Overlay setting hid Tree actions or failed to update live");
                check(ApplicationSettings::load(settings.path()).sketch_view_confirmation==enabled,"Overlay preference did not persist");
            }
            window.findChild<QAction*>("globalSettingsAction")->trigger();flush();
            auto* settings_dialog=dynamic_cast<GlobalSettingsDialog*>(window.findChild<QDialog*>("globalSettingsDialog"));
            settings_dialog->findChild<QCheckBox*>("globalSketchViewConfirmation")->setChecked(false);
            settings_dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            check(view_ok->isVisible()&&ApplicationSettings::load(settings.path()).sketch_view_confirmation,"Settings Cancel changed the overlay preference");
            const auto sizes=window.findChild<QSplitter*>("documentSplitter")->sizes();
            window.findChild<QSplitter*>("documentSplitter")->setSizes({280,900});flush();
            check(header->rect().contains(tree_ok->geometry())&&header->rect().contains(tree_cancel->geometry()),"Narrow Tree clips confirmation actions");
            window.findChild<QSplitter*>("documentSplitter")->setSizes(sizes);flush();
            check(kernel::body_calculation_count.load()==calculations&&run("documents")==revision,"Presentation invoked geometry calculation or changed history");
            window.grab().save(QString::fromStdString((directory/(std::string("sketch-toolbar-")+language+"-"+theme+".png")).string()));
            auto* confirmation=QString::fromLatin1(theme)=="dark"?view_ok:tree_ok;
            const QPointF point=confirmation->rect().center();
            QMouseEvent press(QEvent::MouseButtonPress,point,confirmation->mapToGlobal(point.toPoint()),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(confirmation,&press);
            QMouseEvent release(QEvent::MouseButtonRelease,point,confirmation->mapToGlobal(point.toPoint()),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(confirmation,&release);flush();
            check(!view_ok->isVisible()&&!header->isVisible(),"Confirmation did not leave Sketch editing");
            if(auto* editor=window.findChild<QDialog*>("sketchPropertiesDialog"))editor->reject();flush();
            std::cout<<"Sketch toolbar "<<language<<' '<<theme<<": 18 transitions, synchronous/deferred alignment and unchanged document passed\n";
        }
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
