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
            auto* view=window.viewer_;
            const auto click=[&](QPointF p,Qt::MouseButton b){
                for(auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
                    QMouseEvent e(type,p,view->mapToGlobal(p),type==QEvent::MouseMove?Qt::NoButton:b,
                        type==QEvent::MouseButtonPress?b:Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(view,&e);
                }
                flush();
            };
            std::map<std::string,QPointF> clicks;
            const auto pick=[&](const std::string& id){
                if(!clicks.contains(id)){
                    for(int y=8;y<view->height()&&!clicks.contains(id);y+=6)
                        for(int x=8;x<view->width()&&!clicks.contains(id);x+=6){
                            const auto hits=view->selection_candidates_at(QPointF(x,y));
                            if(!hits.empty()&&hits.front().owner_id==id)clicks[id]=QPointF(x,y);
                        }
                }
                check(clicks.contains(id),"Missing Sketch View target");
                click(clicks.at(id),Qt::LeftButton);
            };
            const auto pick_both=[&]{
                for(const auto& sk:assembly_doc.sketches)pick(sk.id);
            };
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
                check(tree&&modes&&rows&&tree->topLevelItemCount()==3&&tree->topLevelItem(1)->text(0)==settings.qt_translations.value("Profiles"),"Missing frame controls");
                check(modes->tabText(0)==settings.qt_translations.value("Network"),"Untranslated frame tab");
                check(dialog->findChild<QLabel*>("frameMixedSources")->text()==settings.qt_translations.value(
                    "This frame combines assembly and skeleton sketches. Check that they lie in the same plane."),"Untranslated mixed-source notice");
                pick_both();
                flush();
                check(tree->topLevelItem(0)->childCount()==4&&tree->topLevelItem(1)->childCount()==4&&tree->topLevelItem(2)->childCount()==4&&rows->rowCount()==0,"Network mismatch");
                auto* plan=dialog->findChild<QWidget*>("framePlan");
                auto* section=dialog->findChild<QComboBox*>("frameSection");
                auto* joints=dialog->findChild<QComboBox*>("frameJoint");
                auto* correction=dialog->findChild<QDoubleSpinBox*>("frameFirst");
                auto* whole=dialog->findChild<QComboBox*>("frameAllSection");
                auto* all=dialog->findChild<QPushButton*>("frameAssignAll");
                auto* back=dialog->findChild<QPushButton*>("frameBack");
                auto* detail=dialog->findChild<QWidget*>("frameDetail");
                auto* gap=dialog->findChild<QDoubleSpinBox*>("frameGap");
                auto* side_a=dialog->findChild<QDoubleSpinBox*>("frameGapA");
                auto* side_b=dialog->findChild<QDoubleSpinBox*>("frameGapB");
                check(plan&&section&&joints&&correction&&section->count()>1&&whole&&all&&back&&detail&&gap&&side_a&&side_b,
                    "Missing frame editors");
                check(whole->isVisible()&&all->isVisible()&&!back->isVisible()&&!detail->isVisible()&&
                    back->text()==settings.qt_translations.value("Back to overview"),"Missing localized overview");
                const auto snapshot=[&](const char* name){
                    flush();
                    check(dialog->grab().save(QString::fromStdWString((directory/(std::string(language)+name+".png")).wstring())),"Frame capture failed");
                };
                snapshot("-network");
                auto plan_click=[&](QPointF offset){
                    const auto p=QPointF(plan->rect().center())+offset;
                    for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
                        QMouseEvent event(type,p,plan->mapToGlobal(p),Qt::LeftButton,
                            type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                        QApplication::sendEvent(plan,&event);
                    }
                    flush();
                };
                const auto scale=[&](int extra){
                    return std::min((plan->width()-48.)/(400+extra),(plan->height()-48.)/(300+extra));
                };
                plan_click({11,-150*scale(0)-11});
                check(modes->currentIndex()==1&&rows->currentRow()==1&&section->isVisible()&&
                    !joints->isVisible()&&!correction->isVisible(),"Network number missed its profile editor");
                check(detail->isVisible()&&back->isVisible()&&!all->isVisible(),"Individual editor still offers global tools");
                snapshot("-profile");
                const int start=section->currentIndex();
                const auto other=rows->item(0,1)->text();
                section->setCurrentIndex((start+1)%section->count());flush();
                check(rows->item(0,1)->text()==other&&rows->item(1,1)->text()==section->currentText()&&
                    tree->topLevelItem(1)->child(1)->text(0).contains(section->currentText()),"Wrong profile updated");
                section->setCurrentIndex(start);flush();
                plan_click({200*scale(40),0});
                check(rows->currentRow()==3&&tree->currentItem()==tree->topLevelItem(1)->child(3),"Solved profile missed");
                plan_click({-200*scale(40),-150*scale(40)});
                check(joints->isVisible()&&!section->isVisible()&&!correction->isVisible()&&
                    tree->currentItem()->parent()==tree->topLevelItem(2)&&tree->currentItem()->data(0,Qt::UserRole)==joints->currentData(),
                    "Node selection lost");
                check(gap->isVisible()&&side_a->isVisible()&&side_b->isVisible(),"Missing mitre fields");
                gap->setValue(4.);
                check(side_a->value()==2.&&side_b->value()==2.,"Mitre did not split evenly");
                side_a->setValue(.75);
                check(gap->value()==2.75&&side_b->value()==2.,"First gap moved second profile");
                side_b->setValue(2.25);
                check(gap->value()==3.&&side_a->value()==.75,"Second gap moved first profile");
                snapshot("-node");
                gap->setValue(0.);
                plan_click({-90*scale(40),-150*scale(40)});
                check(rows->rowCount()==4&&rows->currentRow()==1&&correction->isVisible()&&!section->isVisible()&&
                    !joints->isVisible(),"Member editor lost");
                snapshot("-member");
                correction->setValue(3.125);
                back->click();flush();
                check(modes->currentIndex()==0&&whole->isVisible()&&!back->isVisible()&&!tree->currentItem(),
                    "Back did not clear the selection");
                whole->setCurrentIndex((start+1)%whole->count());all->click();flush();
                for(int i=0;i<4;++i)check(tree->topLevelItem(1)->child(i)->text(0).contains(whole->currentText()),"Global profile skipped a member");
                whole->setCurrentIndex(start);all->click();flush();
                plan_click({-90*scale(40),-150*scale(40)});
                check(correction->isVisible()&&correction->value()==3.125,"Global assignment lost an end correction");
                correction->setValue(0.);
                plan_click({0,0});
                check(modes->currentIndex()==0&&all->isVisible(),"Empty space did not restore overview");
                tree->setCurrentItem(tree->topLevelItem(0)->child(1));flush();
                modes->setCurrentIndex(2);
                dialog->findChild<QPushButton*>("frameFind")->click();
                dialog->findChild<QPushButton*>("frameUse")->click();
                check(rows->item(0,3)->text()==rows->item(1,3)->text()&&
                      rows->item(2,3)->text()==rows->item(3,3)->text()&&rows->item(0,3)->text()!=rows->item(3,3)->text(),"Pair assignment lost");
                snapshot("-pairs");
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
            pick_both();
            dialog->findChild<QTabWidget*>("frameModes")->setCurrentIndex(2);
            dialog->findChild<QPushButton*>("frameFind")->click();
            dialog->findChild<QPushButton*>("frameUse")->click();
            save_frame(dialog);
            auto& session=owner->session;
            check(session.document().frames.size()==1&&session.document().components.size()==4,"Four frame occurrences expected");
            auto frame=session.document().frames.front();
            check(frame.positions.size()==4&&frame.positions[1].master==frame.positions[0].occurrence,"Lost master identity");
            const auto check_frame_tree=[&](bool grouped){
                int groups=0,occurrences=0;
                for(QTreeWidgetItemIterator it(window.tree_);*it;++it){
                    const auto role=(*it)->data(0,Qt::UserRole+3);
                    if(role=="assembly-frame")++groups;
                    if(role!="part-occurrence")continue;
                    ++occurrences;
                    auto* parent=(*it)->parent();
                    check((parent->data(0,Qt::UserRole+3)=="assembly-frame")==grouped,"Incorrect member parent");
                    if(grouped)check(parent->data(0,Qt::UserRole).toString().toStdString()==frame.id&&
                        (*it)->data(0,Qt::UserRole).toString().toStdString()==frame.positions.at(parent->indexOfChild(*it)).occurrence,
                        "Grouped member lost its position");
                }
                check(groups==int(grouped)&&occurrences==4,"Lost or duplicate frame rows");
            };
            check_frame_tree(true);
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
            dialog->findChild<QTreeWidget*>("frameSources")->setCurrentItem(
                dialog->findChild<QTreeWidget*>("frameSources")->topLevelItem(2)->child(0));
            dialog->findChild<QDoubleSpinBox*>("frameGap")->setValue(2.);
            dialog->findChild<QDoubleSpinBox*>("frameGapA")->setValue(.5);
            dialog->findChild<QTabWidget*>("frameModes")->setCurrentIndex(2);
            dialog->findChild<QPushButton*>("frameFind")->click();
            dialog->findChild<QPushButton*>("frameUse")->click();
            save_frame(dialog);
            check(session.document().frames.front().gaps.size()==1&&session.document().components.size()==4&&
                std::filesystem::exists(file01),"Editing lost components or overwrote previous parts");
            const auto asymmetric=session.document().frames.front();
            check(asymmetric.gaps[0].distance==1.5,"Total gap lost");
            const auto split_file=directory/"split-frame.asmz";
            session.document().save(split_file);
            check(assembly::AssemblyDocument::load(split_file).frames.front()==asymmetric,"Asymmetric gap lost after save");
            dialog=open_frame(frame.id);
            auto* source=dialog->findChild<QTreeWidget*>("frameSources");
            source->setCurrentItem(source->topLevelItem(2)->child(0));flush();
            check(dialog->findChild<QDoubleSpinBox*>("frameGapA")->value()==.5&&
                dialog->findChild<QDoubleSpinBox*>("frameGapB")->value()==1.,"Reopened gap switched profiles");
            const auto edited_revision=session.revision();
            save_frame(dialog);
            check(session.revision()==edited_revision,"Asymmetric gap caused unchanged confirmation to rewrite frame");
            check(session.undo()&&session.document().frames.front()==frame,"Frame edit undo failed");
            check(session.redo()&&session.document().frames.front()==asymmetric&&session.undo(),"Frame edit redo failed");
            window.dissolve_frame(frame.id);flush();
            check(session.document().frames.empty()&&session.document().components.size()==4,"Dissolve removed components");
            check_frame_tree(false);
            check(session.undo()&&session.document().frames.front()==frame,"Dissolve undo failed");
            window.refresh_scene();flush();check_frame_tree(true);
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
            // A closed Skeleton can supply the entire layout. A normal Part
            // with the same Sketch name and geometry must not be offered.
            auto fixture=assembly::AssemblyDocument::create_default();
            auto local=sketcher::Sketch::create_default();local.plane_auto=false;
            auto layout_feature=document::PartDocument::create_sketch_container();
            local.owner_container_id=layout_feature.id;
            (void)local.add_segment(130,20,130,420);
            fixture.sketches.push_back(local);fixture.sketch_containers.push_back(layout_feature);
            fixture.history_order.push_back({assembly::AssemblyDocument::HistoryKind::Sketch,layout_feature.id});
            std::vector<std::string> extras;
            for(int x:{230,330}){
                auto extra=sketcher::Sketch::create_default();extra.plane_auto=false;
                auto owner=document::PartDocument::create_sketch_container();
                extra.owner_container_id=owner.id;
                (void)extra.add_segment(x,20,x,420);
                fixture.sketches.push_back(extra);fixture.sketch_containers.push_back(owner);
                fixture.history_order.push_back({assembly::AssemblyDocument::HistoryKind::Sketch,owner.id});
                extras.push_back(extra.id);
            }
            std::vector<std::string> sketches;
            for(bool skeleton:{false,true}){
                auto part=document::PartDocument::create_default();
                auto sketch=sketcher::Sketch::create_default();sketch.plane_auto=false;
                (void)sketch.add_segment(0,0,400,0);
                auto feature=document::PartDocument::create_feature_container(sketch.id);
                feature.feature.type=document::FeatureType::Sketch;feature.name="Layout 01";
                sketch.owner_container_id=feature.id;
                sketches.push_back(sketch.id);
                part.history={feature};part.sketches={sketch};
                document::BodyHistoryGraph graph;(void)graph.create_body("Layout");
                graph.insert({document::PartHistoryKind::Feature,feature.id});
                part.set_body_history(graph);part.resolve_constructions();
                const auto path=directory/(skeleton?"00_SKELETON.prtz":"ordinary.prtz");
                const auto calculated=window.kernel_.evaluate_history(part.kernel_operations());
                part.save(path,calculated);
                auto component=assembly::AssemblyDocument::create_part_occurrence("Layout",part.document_id,
                    path,document::component_source(part,calculated));
                component.placement.x=35;component.placement.y=20;component.placement.rotation_z=90;
                fixture.history_order.push_back({assembly::AssemblyDocument::HistoryKind::Component,component.occurrence_id});
                fixture.components.push_back(std::move(component));
            }
            const auto layout_path=directory/"skeleton-layout.asmz";fixture.save(layout_path);
            check(window.open_document_path(QString::fromStdWString(layout_path.wstring())),"Cannot open Skeleton layout");flush();
            auto* layout=window.workspace_.open_assembly(fixture.document_id);
            check(layout,"Missing Skeleton layout document");
            const auto preview_calls=kernel::body_calculation_count.load();
            dialog=open_frame({});
            clicks.clear();
            auto* tree=dialog->findChild<QTreeWidget*>("frameSources");
            auto* refs=dialog->findChild<QTableWidget*>("frameSketchReferences");
            auto* mixed=dialog->findChild<QLabel*>("frameMixedSources");
            check(refs&&refs->rowCount()==1&&tree->topLevelItem(0)->childCount()==0,"Automatic frame selection");
            const auto filter=view->candidate_filter();
            viewer::ViewerCandidate other;
            other.kind=viewer::CandidateKind::SketchSegment;other.owner_id=sketches[0];
            other.instance_path=assembly::InstancePath{{fixture.components[0].occurrence_id}}.encoded();
            check(filter&&!filter(other),"Normal Part accepted as a frame source");
            const int empty_height=dialog->height();
            const auto width=dialog->width();
            const auto entry_visible=[&]{
                const int r=refs->rowCount()-1;
                return refs->viewport()->rect().intersects(refs->visualItemRect(refs->item(r,2)))&&
                    refs->cellWidget(r,1)->findChild<QLabel*>()->isVisible();
            };
            check(entry_visible(),"Missing initial arrow");
            pick(sketches[1]);
            check(dialog->height()>empty_height&&dialog->width()==width&&entry_visible(),"Frame reference row did not grow");
            check(refs->rowCount()==2&&refs->item(0,2)->text().contains("00_SKELETON.prtz")&&
                refs->item(0,2)->text().contains("Layout 01")&&!mixed->isVisible(),"Wrong Skeleton source");
            pick(sketches[1]);check(refs->rowCount()==2,"Duplicate frame source");
            click(clicks.at(sketches[1]),Qt::MiddleButton);
            other.owner_id=sketches[1];
            other.instance_path=assembly::InstancePath{{fixture.components[1].occurrence_id}}.encoded();
            check(!dialog->isHidden()&&refs->rowCount()==2&&!view->candidate_filter()(other)&&entry_visible(),
                "Middle click did not finish frame input");
            const auto arm=[&](int row){
                const auto p=refs->visualItemRect(refs->item(row,2)).center();
                for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
                    QMouseEvent event(type,p,refs->viewport()->mapToGlobal(p),Qt::LeftButton,
                        type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(refs->viewport(),&event);
                }
                flush();
            };
            auto eye=[&](){return refs->cellWidget(0,3)->findChild<QToolButton*>();};
            eye()->click();flush();check(eye()->isChecked()&&refs->rowCount()==2,"Inspection changed the selection");
            eye()->click();flush();
            arm(0);pick(local.id);
            check(refs->rowCount()==2&&refs->item(0,2)->text().contains("skeleton-layout.asmz"),"Source replacement failed");
            pick(sketches[1]);
            check(mixed->isVisible()&&refs->rowCount()==3&&tree->topLevelItem(0)->childCount()==2,"Mixed layout failed");
            dialog->grab().save(QString::fromStdWString((directory/"mixed.png").wstring()));
            pick(extras[0]);
            const auto full_height=dialog->height();
            check(entry_visible()&&window.rect().contains(dialog->geometry()),"Frame grew outside the window");
            pick(extras[1]);
            check(refs->rowCount()==5&&entry_visible()&&dialog->height()==full_height,"Frame list did not scroll");
            for(int row:{3,2}){refs->cellWidget(row,1)->findChild<QPushButton*>()->click();flush();}
            refs->cellWidget(0,1)->findChild<QPushButton*>()->click();flush();
            check(!mixed->isVisible()&&tree->topLevelItem(0)->childCount()==1,"Removed Sketch still in layout");
            refs->cellWidget(0,1)->findChild<QPushButton*>()->click();flush();
            check(refs->rowCount()==1&&tree->topLevelItem(0)->childCount()==0&&entry_visible()&&dialog->height()==empty_height,"Skeleton still in layout");
            pick(sketches[1]);
            check(tree->topLevelItem(0)->childCount()==1&&kernel::body_calculation_count.load()==preview_calls,
                "Skeleton selection did not produce a lightweight layout");
            save_frame(dialog);
            auto& history=layout->session;
            const auto plan=history.document().frames.at(0);
            const auto& member=plan.positions.at(0);
            check(plan.positions.size()==1&&std::hypot(member.first.x-35,member.first.y-20,member.first.z)<1.e-7&&
                std::hypot(member.last.x-35,member.last.y-420,member.last.z)<1.e-7,"Lost Skeleton placement");
            const auto saved_layout=directory/"skeleton-layout-saved.asmz";
            history.document().save(saved_layout);
            check(assembly::AssemblyDocument::load(saved_layout).frames.at(0)==plan,"Skeleton layout round trip failed");
            check(history.undo()&&history.document().components.size()==2&&history.redo(),"Skeleton layout Undo/Redo failed");
            const auto unchanged=history.revision(),unchanged_calls=kernel::body_calculation_count.load();
            save_frame(open_frame(plan.id));
            check(history.revision()==unchanged&&kernel::body_calculation_count.load()==unchanged_calls,
                "Skeleton re-selection recalculated an unchanged frame");
            std::cout<<"Frame preview, matching, corrections, persistence, changes, undo, dissolve and translations passed\n";
            return 0;
