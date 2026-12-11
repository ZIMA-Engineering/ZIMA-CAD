        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FACE_MILLED_ONLY")) {
            const bool bevel=qEnvironmentVariable("ZIMA_VERIFY_FACE_MILLED_ONLY")=="bevel";
            create=window.findChild<QAction*>(bevel?"mechSpiralBevelGearAction":"mechHypoidGearAction");
            check(create&&create->isEnabled(),"Face-milled command missing");
            const auto baseline=state();auto count=kernel::body_calculation_count.load();QElapsedTimer timer;timer.start();
            create->trigger();flush();auto* dialog=editor();
            check(dialog&&dialog->windowType()==Qt::SubWindow,"Face-milled gear did not use shared Properties");
            std::cout<<"Face-milled GUI opening_ms="<<timer.elapsed()<<std::endl;
            auto* member=dialog->findChild<QComboBox*>("gear_face_milled_wheel");check(member,"Pair member field missing");
            check(!dialog->findChild<QWidget*>("gear_shift")&&!dialog->findChild<QWidget*>("gearPairCalculation"),"Face-milled command exposes cylindrical profile inputs");
            const auto initial=dialog->pending_value().mech_gear;
            member->setCurrentIndex(1);flush();check(dialog->pending_value().mech_gear.teeth==initial.mating_teeth&&
                dialog->pending_value().mech_gear.mating_teeth==initial.teeth,"Member change did not retain the tooth ratio");
            member->setCurrentIndex(0);dialog->findChild<QDoubleSpinBox*>("gear_helix_angle")->setValue(-initial.helix_degrees);flush();
            check(!view->transient_edges().empty(),"Face-milled authoring preview missing");
            dialog->reject();flush();check(state()==baseline&&kernel::body_calculation_count.load()==count,"Face-milled draft/Cancel changed or calculated material");
            create->trigger();flush();dialog=editor();
            auto* table=dialog->findChild<QTableWidget*>("primitiveReferenceTable");check(table&&table->item(0,1),"Face-milled placement entry missing");
            click(table->viewport(),table->visualItemRect(table->item(0,1)).center());QTreeWidgetItem* origin=nullptr;
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==origin_id){origin=*it;break;}
            check(origin,"Face-milled Body Origin missing");for(auto* p=origin->parent();p;p=p->parent())p->setExpanded(true);
            tree->scrollToItem(origin);flush();click(tree->viewport(),tree->visualItemRect(origin).center());
            check(document::placement_references_use_whole_origin(dialog->pending_value().placement.references),"Face-milled whole-Origin entry failed");
            check(dialog->set_inline_parameter_value("placement:reference_offset:0",4)&&dialog->set_inline_parameter_value("placement:rotation_z",17),
                "Face-milled numeric placement unavailable");flush();
            const auto id=dialog->container_id();const auto placement=dialog->pending_value().placement;
            check(kernel::body_calculation_count.load()==count,"Face-milled reference preview calculated material");
            timer.restart();dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!editor()&&!view->mesh().triangles.empty(),"Face-milled creation failed");
            std::cout<<"Face-milled GUI creation_ms="<<timer.elapsed()<<std::endl;
            const auto save=[&]{check(window.execute_console_command("save").ok,"Face-milled Save failed");return document::PartDocument::load(file);};
            auto saved=save();check(saved.reference_errors.empty()&&saved.find_container(id)->placement==placement&&
                saved.find_container(id+":blank")&&!saved.find_container(id+":pattern"),"Face-milled native ownership/placement did not persist");
            const auto reopen=[&]{QTreeWidgetItem* row=nullptr;
                for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==id){row=*it;break;}
                check(row,"Face-milled Tree row missing");window.show_tree_item_properties(row);flush();check(editor(),"Face-milled edit unavailable");return editor();};
            auto before=state();count=kernel::body_calculation_count.load();dialog=reopen();
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!editor()&&state()==before&&kernel::body_calculation_count.load()==count,"Unchanged face-milled OK committed or calculated material");
            dialog=reopen();dialog->findChild<QDoubleSpinBox*>("gear_face_mill_radius")->setValue(80);dialog->reject();flush();
            check(state()==before&&kernel::body_calculation_count.load()==count,"Face-milled edit Cancel changed the model");
            dialog=reopen();dialog->findChild<QDoubleSpinBox*>("gear_helix_angle")->setValue(-initial.helix_degrees);
            if(bevel)dialog->findChild<QDoubleSpinBox*>("side0_length")->setValue(3);
            else dialog->findChild<QComboBox*>("gear_face_milled_wheel")->setCurrentIndex(1);
            timer.restart();dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Face-milled changed OK failed");
            std::cout<<"Face-milled GUI edit_ms="<<timer.elapsed()<<std::endl;
            window.findChild<QAction*>("undoAction")->trigger();flush();check(save().find_container(id)->mech_gear.helix_degrees>0,"Face-milled Undo failed");
            window.findChild<QAction*>("redoAction")->trigger();flush();window.findChild<QAction*>("regeneratePartAction")->trigger();flush();
            saved=save();check(saved.reference_errors.empty()&&saved.find_container(id)->mech_gear.helix_degrees<0&&
                saved.find_container(id)->mech_gear.face_milled_wheel==!bevel,"Face-milled Redo/regeneration failed");
            before=state();dialog=reopen();dialog->findChild<QDoubleSpinBox*>("side1_length")->setValue(10000);
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(editor()&&state()==before,"Invalid face-milled width committed on first OK");
            count=kernel::body_calculation_count.load();dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!editor()&&kernel::body_calculation_count.load()==count&&save().reference_errors.contains(id),"Face-milled failed confirmation lost private/cached behavior");
            window.findChild<QAction*>("undoAction")->trigger();flush();check(save().reference_errors.empty(),"Face-milled failed-draft Undo lost valid geometry");
            before=state();count=kernel::body_calculation_count.load();
            const std::array languages{"cs","en","de","fr","ru"};
            const std::array bevel_names{"Kuželové kolo se zakřivenými zuby","Spiral bevel gear","Spiralkegelrad","Roue conique à denture spirale","Коническое колесо с круговыми зубьями"};
            const std::array hypoid_names{"Hypoidní ozubené kolo","Hypoid gear","Hypoidzahnrad","Roue hypoïde","Гипоидное зубчатое колесо"};
            const std::array labels{"Poloměr frézovací hlavy","Face mill radius","Messerkopfradius","Rayon de la tête de fraisage","Радиус зуборезной головки"};
            QTemporaryDir settings_directory;check(settings_directory.isValid(),"Face-milled language directory missing");
            for(unsigned i=0;i<languages.size();++i) {
                QSettings settings(settings_directory.path()+"/config.ini",QSettings::IniFormat);settings.setValue("Application/Language",languages[i]);
                settings.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));settings.sync();
                apply_application_translations(application,ApplicationSettings::load(settings_directory.path()));flush();
                check(create->text()==QString::fromUtf8(bevel?bevel_names[i]:hypoid_names[i]),"Face-milled action translation stale");
                dialog=reopen();bool found=false;for(auto* label:dialog->findChildren<QLabel*>())if(label->text()==QString::fromUtf8(labels[i]))found=true;
                check(found,"Face-milled cutter radius label translation wrong");dialog->reject();flush();
            }
            check(state()==before&&kernel::body_calculation_count.load()==count,"Face-milled language changes changed/calculated the document");
            view->fit_all();flush();check(window.grab().save(QString::fromStdString((directory/"face-milled-result.png").string())),"Face-milled capture failed");
            std::cout<<"PASS face-milled GUI creation, placement, preview, Cancel, unchanged/changed OK, Undo/Redo, regeneration, Save, failed confirmation and five languages."<<std::endl;
            return 0;
        }
