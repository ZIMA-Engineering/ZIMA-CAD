Q_NEVER_INLINE static int verify_modeled_thread_ui(QApplication& application,
        AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    try {
        const auto check=[](bool value,const char* message){if(!value)throw std::runtime_error(message);};
        const auto flush=[] {QApplication::processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QApplication::processEvents();};
        const auto run=[&](const char* command,commands::Json arguments=commands::Json::object()) {
            auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",arguments}}.dump()));
            if(!result.ok)throw std::runtime_error(result.message);flush();return result;
        };
        window.showMaximized();flush();
        for(const std::string kind:{"shaft","opening","hole"}) {
            const auto name="modeled-ui-"+kind;
            run("new",{{"type","part"},{"name",name}});
            const auto make=[&](const char* command,commands::Json args){return run(command,std::move(args));};
            std::string stock;
            if(kind=="shaft")stock=test::circular_commands(make,{{"radius_mm",5},{"height_mm",9}}).data.at("container");
            else stock=test::rectangular_commands(make,{{"length_mm",20},{"width_mm",20},{"height_mm",20}}).data.at("container");
            run("save");const auto part=document::PartDocument::load(directory/(name+".prtz"));
            const auto prefix=kind=="shaft"?"shaft_thread":kind;
            commands::Json arguments;
            if(kind=="shaft")arguments={{"cylinder",{{"owner",stock},{"key",test::profile_key(part,stock,"side")}}},
                {"start",{{"owner",stock},{"key",test::profile_key(part,stock,"z_min")}}},
                {"designation","M10"},{"length_mm",4},{"runout_enabled",false}};
            else if(kind=="opening")arguments={{"type","metric"},{"designation","M10"},{"bore_length_mm",9},
                {"thread_length_mm",4},{"runout_pitch_factor",0},{"chamfer_enabled",false},
                {"drill_point_enabled",false},{"placement",{{"z",-10}}}};
            else arguments={{"type","metric"},{"diameter_mm",8.376},{"bore_length_mm",9},{"thread_length_mm",4},
                {"thread_pitch_mm",1.5},{"thread_diameter_mm",10},{"entrance_chamfer_mm",0},
                {"drill_point_enabled",false},{"placement",{{"z",-10}}}};
            const auto id=run((prefix+".create").c_str(),arguments).data.at("container").get<std::string>();
            const auto get=[&]{return run((prefix+".get").c_str(),{{"container",id}}).data;};
            const auto open=[&] {
                auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
                for(QTreeWidgetItemIterator it(tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole).toString().toStdString()==id&&(*it)->data(0,Qt::UserRole+3)=="part-container"){row=*it;break;}
                check(row,"Modeled thread Tree row missing");window.show_tree_item_properties(row);flush();
                auto* field=window.findChild<QCheckBox*>(kind=="shaft"?"shaftThreadModeled":"threadModeled");
                check(field&&field->isVisible()&&field->isEnabled(),"Modeled thread checkbox missing");
                return field;
            };
            const auto close=[&](QCheckBox* field,bool commit) {
                QWidget* owner=field;while(owner&&!qobject_cast<QDialog*>(owner))owner=owner->parentWidget();
                auto* dialog=qobject_cast<QDialog*>(owner);check(dialog,"Thread properties owner missing");
                QPointer<QDialog> alive=dialog;
                auto* buttons=dialog->findChild<QDialogButtonBox*>();check(buttons,"Thread confirmation controls missing");
                buttons->button(commit?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();
                QElapsedTimer timer;timer.start();
                while(alive&&alive->isVisible()&&timer.elapsed()<60000){flush();QThread::msleep(5);}
                check(!alive||!alive->isVisible(),"Thread confirmation did not complete");flush();
            };
            const auto original=get();
            auto* field=open();const auto calls=kernel::body_calculation_count.load();
            field->click();flush();check(get()==original,"Draft thread checkbox changed the document");
            check(kernel::body_calculation_count==calls,"Draft thread checkbox calculated a solid");
            close(field,false);check(get()==original,"Cancel changed the thread definition");
            field=open();const auto unchanged_calls=kernel::body_calculation_count.load();
            close(field,true);check(get()==original&&kernel::body_calculation_count==unchanged_calls,"Unchanged thread OK recalculated or committed");
            field=open();field->click();close(field,true);
            check(get().at("modeled")==true,"Thread OK did not persist modeled mode");
            run("undo");check(get().at("modeled")==false,"Modeled thread Undo failed");
            run("redo");check(get().at("modeled")==true,"Modeled thread Redo failed");run("save");
            QTemporaryDir settings_directory;check(settings_directory.isValid(),"Cannot isolate translation settings");
            const std::array<const char*,5> languages{"cs","en","de","fr","ru"};
            const std::array<const char*,5> labels{"Skutečná geometrie závitu","Modeled thread","Modelliertes Gewinde","Filetage modélisé","Моделируемая резьба"};
            for(std::size_t i=0;i<languages.size();++i) {
                QSettings config(settings_directory.filePath("config.ini"),QSettings::IniFormat);
                config.setValue("Application/Language",languages[i]);
                config.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));config.sync();
                apply_application_translations(application,ApplicationSettings::load(settings_directory.path()));flush();
                field=open();check(field->isChecked()&&field->text()==QString::fromUtf8(labels[i]),"Thread checkbox state or translation differs");
                close(field,false);
            }
            std::cout<<kind<<" modeled thread GUI draft/Cancel/OK/Undo/Redo/five languages passed"<<std::endl;
        }
        return 0;
    }catch(const std::exception& e){std::cerr<<"Modeled thread UI: "<<e.what()<<std::endl;return 1;}
}
