        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_RACK_ONLY")) {
            create=window.findChild<QAction*>("mechRackGearAction");check(create&&create->isEnabled(),"Rack command missing");
            const auto baseline=state();const auto calls=kernel::body_calculation_count.load();
            create->trigger();flush();auto* dialog=editor();
            check(dialog&&dialog->windowType()==Qt::SubWindow&&dialog->pending_value().mech_gear.kind==document::gear_geometry::Kind::Rack,
                "Rack did not use shared Properties");
            check(!dialog->findChild<QWidget*>("gear_helix_angle")&&!dialog->findChild<QWidget*>("gear_shift")&&
                !dialog->findChild<QWidget*>("gearPairCalculation"),"Rack exposes rotary gear inputs");
            dialog->findChild<QSpinBox*>("gear_teeth")->setValue(8);
            check(std::abs(dialog->findChild<QDoubleSpinBox*>("gear_rack_length")->value()-16*std::numbers::pi)<.001,
                "Rack length does not follow tooth count and module");
            dialog->findChild<QDoubleSpinBox*>("gear_rim_thickness")->setValue(8);flush();
            check(!view->transient_edges().empty(),"Rack authored preview missing");
            dialog->reject();flush();check(state()==baseline&&kernel::body_calculation_count.load()==calls,"Rack draft or Cancel changed/calculated the document");
            create->trigger();flush();dialog=editor();dialog->findChild<QSpinBox*>("gear_teeth")->setValue(8);
            auto* table=dialog->findChild<QTableWidget*>("primitiveReferenceTable");
            click(table->viewport(),table->visualItemRect(table->item(0,1)).center());
            QTreeWidgetItem* origin=nullptr;
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==origin_id){origin=*it;break;}
            check(origin,"Rack Body Origin missing");for(auto* p=origin->parent();p;p=p->parent())p->setExpanded(true);
            tree->scrollToItem(origin);flush();click(tree->viewport(),tree->visualItemRect(origin).center());
            check(document::placement_references_use_whole_origin(dialog->pending_value().placement.references),"Rack whole-Origin entry failed");
            check(dialog->set_inline_parameter_value("placement:reference_offset:0",4)&&dialog->set_inline_parameter_value("placement:rotation_z",17),
                "Rack numeric placement unavailable");flush();
            const auto id=dialog->container_id();const auto placement=dialog->pending_value().placement;
            check(kernel::body_calculation_count.load()==calls,"Rack placement calculated material");
            QElapsedTimer timer;timer.start();dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!editor(),"Rack creation failed");std::cout<<"Rack GUI creation_ms="<<timer.elapsed()<<std::endl;
            const auto save=[&]{window.findChild<QAction*>("saveDocumentAction")->trigger();flush();return document::PartDocument::load(file);};
            auto saved=save();check(saved.reference_errors.empty()&&saved.find_container(id)&&saved.find_container(id+":blank")&&
                !saved.find_container(id+":pattern")&&saved.find_container(id)->placement==placement,"Rack did not retain ordinary native extrusion/placement");
            const auto reopen=[&]{QTreeWidgetItem* row=nullptr;
                for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==id){row=*it;break;}
                check(row,"Rack Tree row missing");window.show_tree_item_properties(row);flush();check(editor(),"Rack edit missing");return editor();};
            auto before=state();auto count=kernel::body_calculation_count.load();dialog=reopen();
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!editor()&&state()==before&&kernel::body_calculation_count.load()==count,"Unchanged rack OK changed/calculated geometry");
            dialog=reopen();dialog->findChild<QSpinBox*>("gear_teeth")->setValue(9);dialog->reject();flush();
            check(state()==before&&kernel::body_calculation_count.load()==count,"Rack edit Cancel changed/calculated geometry");
            dialog=reopen();dialog->findChild<QSpinBox*>("gear_teeth")->setValue(9);
            dialog->findChild<QDoubleSpinBox*>("gear_cutter_radius")->setValue(.2);
            dialog->findChild<QDoubleSpinBox*>("side0_length")->setValue(7);
            dialog->findChild<QDoubleSpinBox*>("side1_length")->setValue(3);
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Rack edit failed");
            window.findChild<QAction*>("undoAction")->trigger();flush();check(save().find_container(id)->mech_gear.teeth==8,"Rack Undo failed");
            window.findChild<QAction*>("redoAction")->trigger();flush();window.findChild<QAction*>("regeneratePartAction")->trigger();flush();
            saved=save();check(saved.reference_errors.empty()&&saved.find_container(id)->mech_gear.teeth==9&&!view->mesh().triangles.empty(),"Rack Redo/regeneration failed");
            before=state();dialog=reopen();dialog->findChild<QDoubleSpinBox*>("gear_cutter_radius")->setValue(10);
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(editor()&&state()==before,"Invalid rack committed on first OK");
            count=kernel::body_calculation_count.load();dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!editor()&&kernel::body_calculation_count.load()==count&&save().reference_errors.contains(id),"Rack second failed OK recalculated or lost definition");
            window.findChild<QAction*>("undoAction")->trigger();flush();check(save().reference_errors.empty(),"Rack failed-draft Undo lost valid geometry");
            before=state();count=kernel::body_calculation_count.load();
            const std::array languages{"cs","en","de","fr","ru"};
            const std::array names{"Přímý ozubený hřeben","Straight gear rack","Geradverzahnte Zahnstange","Crémaillère à denture droite","Прямозубая рейка"};
            const std::array labels{"Tloušťka základny pod patou zubu","Base thickness below the root","Grundkörperdicke unter dem Zahnfuß","Épaisseur de la base sous le pied de dent","Толщина основания под впадиной зуба"};
            QTemporaryDir settings_directory;check(settings_directory.isValid(),"Rack language directory missing");
            for(unsigned i=0;i<languages.size();++i) {
                QSettings settings(settings_directory.path()+"/config.ini",QSettings::IniFormat);settings.setValue("Application/Language",languages[i]);
                settings.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));settings.sync();
                apply_application_translations(application,ApplicationSettings::load(settings_directory.path()));flush();
                check(create->text()==QString::fromUtf8(names[i]),"Rack action translation stale");
                dialog=reopen();bool found=false;for(auto* label:dialog->findChildren<QLabel*>())if(label->text()==QString::fromUtf8(labels[i]))found=true;
                check(found,"Rack base label translation wrong");
                dialog->reject();flush();
            }
            check(state()==before&&kernel::body_calculation_count.load()==count,"Rack language changes modified/calculated document");
            check(window.grab().save(QString::fromStdString((directory/"rack-result.png").string())),"Rack screenshot failed");
            std::cout<<"PASS rack GUI creation, placement, draft/Cancel, unchanged OK, edits, Undo/Redo, save, regeneration, failure recovery and five languages.\n";
            return 0;
        }
