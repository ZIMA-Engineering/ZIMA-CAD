            std::filesystem::create_directories(directory);
            window.resize(1500,1000);window.show();flush();
            auto assembly_doc=assembly::AssemblyDocument::create_default();
            for(int i=0;i<2;++i){
                auto sketch=sketcher::Sketch::create_default();
                auto feature=document::PartDocument::create_sketch_container();
                sketch.owner_container_id=feature.id;
                sketch.name="S"+std::to_string(i+1);
                if(i==0){
                    (void)sketch.add_segment(0,0,400,0);
                    (void)sketch.add_segment(0,300,400,300);
                }else{
                    (void)sketch.add_segment(0,0,0,300);
                    (void)sketch.add_segment(400,0,400,300);
                }
                assembly_doc.sketches.push_back(sketch);
                assembly_doc.sketch_containers.push_back(feature);
                assembly_doc.history_order.push_back({assembly::AssemblyDocument::HistoryKind::Sketch,feature.id});
            }
            const auto file=directory/"planar-frame.asmz";assembly_doc.save(file);
            check(window.open_document_path(QString::fromStdWString(file.wstring())),"Cannot open frame example");flush();
            auto* owner=window.workspace_.open_assembly(window.workspace_.active_document_id());
            check(owner,"Assembly unavailable");
            const auto revision=owner->session.revision();
            const auto calls=kernel::body_calculation_count.load();
            for(const auto* language:{"cs","en","de","fr","ru","it","pl"}){
                QTemporaryDir dir;check(dir.isValid(),"Missing isolated language settings");
                QSettings ini(dir.filePath("config.ini"),QSettings::IniFormat);
                ini.setValue("Application/Language",QString::fromLatin1(language));
                ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));ini.sync();
                const auto settings=ApplicationSettings::load(dir.path());
                apply_application_translations(application,settings);
                auto* action=window.findChild<QAction*>("frameLayoutAction");
                check(action&&action->isEnabled(),"Frame action unavailable");
                action->trigger();flush();
                auto* dialog=window.findChild<QDialog*>("frameLayoutDialog");
                check(dialog,"No frame dialog");
                auto* tree=dialog->findChild<QTreeWidget*>("frameSources");
                auto* modes=dialog->findChild<QTabWidget*>("frameModes");
                auto* rows=dialog->findChild<QTableWidget*>("framePositions");
                check(tree&&modes&&rows&&tree->topLevelItemCount()==3&&tree->topLevelItem(0)->childCount()==2,"Missing frame controls");
                check(modes->tabText(0)==settings.qt_translations.value("Network"),"Untranslated frame tab");
                for(int i=0;i<2;++i)tree->topLevelItem(0)->child(i)->setCheckState(0,Qt::Checked);
                flush();
                check(tree->topLevelItem(1)->childCount()==4&&tree->topLevelItem(2)->childCount()==4&&rows->rowCount()==0,"Network mismatch");
                tree->setCurrentItem(tree->topLevelItem(1)->child(1));
                modes->setCurrentIndex(1);flush();
                check(rows->rowCount()==4&&rows->currentRow()==1,"Member selection lost");
                auto* joints=dialog->findChild<QComboBox*>("frameJoint");
                tree->setCurrentItem(tree->topLevelItem(2)->child(2));
                check(joints&&joints->currentIndex()==2,"Node selection lost");
                const auto capture=[&](const char* view){
                    flush();
                    check(dialog->grab().save(QString::fromStdWString((directory/(std::string(language)+view+".png")).wstring())),"Frame capture failed");
                };
                capture("-joints");
                modes->setCurrentIndex(2);
                dialog->findChild<QPushButton*>("frameFind")->click();
                dialog->findChild<QPushButton*>("frameUse")->click();
                check(rows->item(0,3)->text()==rows->item(1,3)->text()&&
                      rows->item(2,3)->text()==rows->item(3,3)->text()&&rows->item(0,3)->text()!=rows->item(3,3)->text(),"Pair assignment lost");
                capture("-pairs");
                modes->setCurrentIndex(1);dialog->findChild<QDoubleSpinBox*>("frameFirst")->setValue(10.);
                modes->setCurrentIndex(2);
                check(rows->item(1,4)->text()==settings.qt_translations.value("Mismatch"),"Changed leg still matched");
                auto* master=dialog->findChild<QComboBox*>("frameMaster");
                master->setCurrentIndex(0);master->activated(0);
                check(rows->item(1,3)->text()!=rows->item(0,3)->text(),"Unpair failed");
                dialog->reject();flush();
                check(owner->session.revision()==revision&&kernel::body_calculation_count.load()==calls,"Frame preview modified the document");
            }
            auto open_frame=[&](std::string id){
                window.show_frame_layout(id);flush();
                auto* dialog=window.findChild<QDialog*>("frameLayoutDialog");
                check(dialog,"Frame editor did not open");
                return dialog;
            };
            auto save_frame=[&](QDialog* dialog){
                QPointer<QDialog> alive=dialog;
                dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                check(!alive||!alive->isVisible(),"Frame confirmation failed");
            };
            auto* dialog=open_frame({});
            auto* selection=dialog->findChild<QTreeWidget*>("frameSources")->topLevelItem(0);
            for(int i:{0,1})selection->child(i)->setCheckState(0,Qt::Checked);
            dialog->findChild<QTabWidget*>("frameModes")->setCurrentIndex(2);
            dialog->findChild<QPushButton*>("frameFind")->click();
            dialog->findChild<QPushButton*>("frameUse")->click();
            save_frame(dialog);
            auto& session=owner->session;
            check(session.document().frames.size()==1&&session.document().components.size()==4,"Four frame occurrences expected");
            auto frame=session.document().frames.front();
            check(frame.positions.size()==4&&frame.positions[1].master==frame.positions[0].occurrence,"Lost master identity");
            const auto& parts=session.document().components;
            check(parts[0].source_path==parts[1].source_path&&parts[2].source_path==parts[3].source_path&&
                parts[0].source_path!=parts[2].source_path,"Wrong number of generated files");
            const auto file01=parts[0].source_path;
            for(int i:{0,2}){
                std::vector<kernel::BodyResult> boundaries;
                auto part=document::PartDocument::load(parts[i].source_path,&boundaries);
                check(part.constructions.size()==2&&part.document_id==parts[i].source_document_id,"Member lost its editable planes");
                check(!boundaries.empty()&&boundaries.back().volume>0.,"Empty member");
                const auto recalculated=window.kernel_.evaluate_history(part.kernel_operations());
                check(std::abs(boundaries.back().volume-recalculated.back().volume)<1.e-5,"Regeneration changed a cut");
            }
            session.document().save(directory/"saved.asmz");
            const auto restored=assembly::AssemblyDocument::load(directory/"saved.asmz");
            check(restored.frames==session.document().frames&&restored.components.size()==4,"Frame round trip failed");
            check(session.undo()&&session.document().frames.empty()&&session.document().components.empty(),"Frame undo failed");
            check(session.redo()&&session.document().frames.front()==frame,"Frame redo failed");
            const auto before=session.revision(),count=kernel::body_calculation_count.load();
            save_frame(open_frame(frame.id));
            check(session.revision()==before&&kernel::body_calculation_count.load()==count,"Unchanged OK recalculated a frame");
            dialog=open_frame(frame.id);
            dialog->findChild<QTabWidget*>("frameModes")->setCurrentIndex(1);
            dialog->findChild<QDoubleSpinBox*>("frameGap")->setValue(2.);
            dialog->findChild<QTabWidget*>("frameModes")->setCurrentIndex(2);
            dialog->findChild<QPushButton*>("frameFind")->click();
            dialog->findChild<QPushButton*>("frameUse")->click();
            save_frame(dialog);
            check(session.document().frames.front().gaps.size()==1&&session.document().components.size()==4&&
                std::filesystem::exists(file01),"Editing lost components or overwrote previous parts");
            check(session.undo()&&session.document().frames.front()==frame,"Frame edit undo failed");
            window.dissolve_frame(frame.id);flush();
            check(session.document().frames.empty()&&session.document().components.size()==4,"Dissolve removed components");
            check(session.undo()&&session.document().frames.front()==frame,"Dissolve undo failed");
            auto changed=session.document();
            std::ranges::reverse(changed.sketches[0].segments);
            (void)changed.sketches[0].add_segment(0,600,400,600);
            session.commit(std::move(changed));
            dialog=open_frame(frame.id);
            save_frame(dialog);
            check(session.document().components.size()==5&&session.document().frames.front().positions[0]==frame.positions[0],
                "New segment stole a frame position");
            changed=session.document();
            changed.sketches[0].segments.erase(changed.sketches[0].segments.begin());
            session.commit(std::move(changed));
            const auto lost=session.revision();
            dialog=open_frame(frame.id);
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(session.revision()==lost&&session.document().components.size()==5,"Missing segment moved a member");
            dialog->reject();flush();
            std::cout<<"Frame preview, matching, corrections, persistence, changes, undo, dissolve and translations passed\n";
            return 0;
