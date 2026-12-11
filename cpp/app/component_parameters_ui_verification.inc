// Source parameters are edited without activating or regenerating the Assembly.
Q_NEVER_INLINE static int verify_component_parameters_ui(QApplication& application,
    AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    try {
        const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        window.showMaximized();flush();
        const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
            std::cout<<"Component parameter check: "<<command<<std::endl;
            const auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",args}}.dump()));
            if(!result.ok)throw std::runtime_error(result.code+": "+result.message);
            flush();return result.data;
        };
        const auto context=[&]{return run("context");};
        const auto seed=[&](const char* value){run("document.parameters.set",{{"parameters",commands::Json::array({{{"key","SOURCE_TEST"},{"values",{{"",value}}}}})}});};
        run("new",{{"type","part"},{"name","parameters-part"}});
        const auto part=context().at("active_document").get<std::string>();
        zima::test::gui_rectangular_profile(window,10,20,30);seed("part value");run("save");
        run("new",{{"type","assembly"},{"name","parameters-subassembly"}});
        const auto sub=context().at("active_document").get<std::string>();
        run("component.insert",{{"source",part}});run("component.insert",{{"source",part}});seed("assembly value");run("save");
        run("new",{{"type","assembly"},{"name","parameters-top"}});
        const auto top=context().at("active_document").get<std::string>();
        const auto sub_path=run("component.insert",{{"source",sub}}).at("instance_path").get<std::string>();run("save");
        std::string part_path;
        const auto components=run("component.list",{{"recursive",true}});
        for(const auto& row:components.at("items"))
            if(row.at("kind")=="part"){part_path=row.at("instance_path");break;}
        check(!part_path.empty(),"Nested parameter source missing");
        run("close",{{"document",part}});run("close",{{"document",sub}});
        auto* tree=window.findChild<QTreeWidget*>("documentTree");
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());
        check(tree&&view,"Parameter verification View/Tree missing");
        const auto unchanged_context=[&] {
            const auto value=context();
            check(value.at("active_document")==top&&value.at("displayed_document")==top,
                "Component parameters activated their source or replaced the displayed Assembly");
        };
        QString expected_parameter_label;
        const auto open=[&](const std::string& path,bool from_view) {
            std::cout<<"Component parameter menu: "<<(from_view?"View":"Tree")<<std::endl;
            QTreeWidgetItem* item{};
            for(QTreeWidgetItemIterator it(tree);*it;++it)
                if((*it)->data(0,Qt::UserRole+1).toString().toStdString()==path&&
                    ((*it)->data(0,Qt::UserRole+3)=="part-occurrence"||(*it)->data(0,Qt::UserRole+3)=="assembly-occurrence")){item=*it;break;}
            check(item,"Parameter occurrence missing from Tree");
            for(auto* parent=item->parent();parent;parent=parent->parent())parent->setExpanded(true);
            tree->clearSelection();tree->setCurrentItem(item);tree->scrollToItem(item);flush();
            bool selected=false;QTimer timeout;timeout.setSingleShot(true);
            QObject::connect(&timeout,&QTimer::timeout,&window,[&]{for(auto* menu:window.findChildren<QMenu*>())if(menu->isVisible())menu->close();});
            QTimer::singleShot(0,&window,[&]{
                for(auto* menu:window.findChildren<QMenu*>())if(menu->isVisible())
                    for(auto* action:menu->actions())if(action->objectName()=="componentParametersAction"&&action->isEnabled()) {
                        if(!expected_parameter_label.isEmpty()&&action->text()!=expected_parameter_label){menu->close();return;}
                        selected=true;menu->setActiveAction(action);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);return;
                    }
            });
            timeout.start(5000);
            if(from_view) {
                view->confirm_occurrence(path);const QPointF at(view->width()/2,view->height()/2);
                QMouseEvent event(QEvent::MouseButtonPress,at,QPointF(view->mapToGlobal(at.toPoint())),Qt::RightButton,Qt::RightButton,Qt::NoModifier);
                QApplication::sendEvent(view,&event);
            } else tree->customContextMenuRequested(tree->visualItemRect(item).center());
            timeout.stop();flush();check(selected,"Component Parameters context action missing");
            auto* dialog=window.findChild<QDialog*>("documentParametersDialog");
            check(dialog&&dialog->isVisible(),"Component Parameters dialog did not open");
            unchanged_context();return dialog;
        };
        for(const bool from_view:{false,true}) {
            const auto id=from_view?sub:part;
            const auto path=from_view?sub_path:part_path;
            const auto initial=from_view?"assembly value":"part value";
            const auto get=[&]{return run("document.parameters.get",{{"document",id}}).at("parameters").at(0).at("values").at("");};
            const auto calculations=kernel::body_calculation_count.load();
            const auto scene=view->base_mesh_revision();
            auto* dialog=open(path,from_view);
            auto* table=dialog->findChild<QTableWidget*>("documentParametersTable");
            check(table&&table->item(0,4)&&table->item(0,4)->text()==initial,"Parameters opened the wrong source");
            table->item(0,4)->setText("cancelled");dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            check(get()==initial,"Component parameter Cancel changed the source");
            dialog=open(path,from_view);dialog->findChild<QTableWidget*>("documentParametersTable")->item(0,4)->setText("edited source");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(get()=="edited source","Component parameter OK did not edit the source");unchanged_context();
            dialog=open(path,from_view);dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(get()=="edited source","Unchanged component parameter OK changed the source");
            check(view->base_mesh_revision()==scene&&kernel::body_calculation_count.load()==calculations,
                "Component parameters republished or recalculated Assembly geometry");
            run("activate",{{"document",id}});run("undo");check(get()==initial,"Source parameter Undo failed");
            run("redo");check(get()=="edited source","Source parameter Redo failed");run("save");
            if(from_view)check(assembly::AssemblyDocument::load(directory/"parameters-subassembly.asmz").user_parameters.at("SOURCE_TEST")=="edited source","Assembly parameters did not persist");
            else check(document::PartDocument::load(directory/"parameters-part.prtz").user_parameters.at("SOURCE_TEST")=="edited source","Part parameters did not persist");
            run("activate",{{"document",top}});
        }
        QTemporaryDir settings_directory;check(settings_directory.isValid(),"Parameter language directory missing");
        const auto calculations=kernel::body_calculation_count.load(),scene=view->base_mesh_revision();
        for(const auto* language:{"cs","en","de","fr","ru"}) {
            QSettings settings(settings_directory.path()+"/config.ini",QSettings::IniFormat);settings.setValue("Application/Language",language);
            settings.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));settings.sync();
            const auto translated=ApplicationSettings::load(settings_directory.path());
            apply_application_translations(application,translated);flush();
            expected_parameter_label=translated.qt_translations.value(QString::fromUtf8("Parametry"));
            check(!expected_parameter_label.isEmpty(),"Parameter translation missing");
            for(const bool from_view:{false,true}) {
                auto* dialog=open(from_view?sub_path:part_path,from_view);
                dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            }
        }
        check(kernel::body_calculation_count.load()==calculations&&view->base_mesh_revision()==scene,
            "Parameter language checks republished/calculated the Assembly");
        std::cout<<"Component Parameters: nested Part Tree and subassembly View, source ownership, Cancel/OK, no calculation, Undo/Redo and native persistence passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
