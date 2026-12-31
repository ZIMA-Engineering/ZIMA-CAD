            std::filesystem::create_directories(directory);
            window.resize(1500,1000);window.show();flush();
            auto assembly_doc=assembly::AssemblyDocument::create_default();
            for(int i=0;i<2;++i){
                auto sketch=sketcher::Sketch::create_default();
                auto feature=document::PartDocument::create_sketch_container();
                sketch.owner_container_id=feature.id;
                sketch.name="S"+std::to_string(i+1);
                if(i==0&&qEnvironmentVariableIsSet("ZIMA_VERIFY_FRAME_DIVISION")){
                    (void)sketch.add_segment(0,0,13200,0);
                    (void)sketch.add_arc(6600,5000,3600,5000,9600,5000,false,1.e-6,true);
                }else if(i==0){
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
            const auto example=qEnvironmentVariable("ZIMA_VERIFY_FRAME_EXAMPLE");
            if(!example.isEmpty())assembly_doc=assembly::AssemblyDocument::load(std::filesystem::path(example.toStdWString()));
            else if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FRAME_FEATURE")){
                auto& sk=assembly_doc.sketches.front();
                auto f=document::PartDocument::create_feature_container(sk.id);
                f.feature.type=document::FeatureType::Sketch;
                f.combine_mode=document::CombineMode::Subtract;
                sk.owner_container_id=f.id;
                assembly_doc.sketch_containers.erase(assembly_doc.sketch_containers.begin());
                assembly_doc.cuts.push_back({f,{}});
                assembly_doc.history_order.front()={assembly::AssemblyDocument::HistoryKind::Cut,f.id};
            }
            const auto file=directory/"planar-frame.asmz";assembly_doc.save(file);
            check(window.open_document_path(QString::fromStdWString(file.wstring())),"Cannot open frame example");flush();
            auto* owner=window.workspace_.open_assembly(window.workspace_.active_document_id());
            check(owner,"Assembly unavailable");
            // A linked edit can load another source into the workspace. Resolve
            // the owner anew and use the same multi-document history as the UI.
            struct FrameSession {
                workspace::Workspace& live;
                std::string id;
                assembly::AssemblySession& get() const{return live.open_assembly(id)->session;}
                const assembly::AssemblyDocument& document() const{return get().document();}
                std::uint64_t revision() const{return get().revision();}
                std::uint64_t data_generation() const{return get().data_generation();}
                void commit(assembly::AssemblyDocument doc) const{get().commit(std::move(doc));}
                bool undo() const{return workspace::step_document_history(live,id,workspace::HistoryDirection::Undo);}
                bool redo() const{return workspace::step_document_history(live,id,workspace::HistoryDirection::Redo);}
            };
            const auto tree_suppression=[&](const std::string& id,bool suppress){
                bool chosen=false;
                QString failure;
                QTimer drive;drive.setInterval(10);
                QObject::connect(&drive,&QTimer::timeout,[&]{
                    if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){
                        failure=box->text();box->accept();
                    }else if(auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());menu&&!chosen){
                        for(auto* action:menu->actions())if(action->objectName()=="componentSuppressionAction"&&
                                action->text()==window.tr(suppress?"Potlačit":"Obnovit")){
                            chosen=true;menu->setActiveAction(action);
                            QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                            QApplication::sendEvent(menu,&enter);return;
                        }
                        menu->close();
                    }
                });
                drive.start();
                window.show_component_context_menu(assembly::InstancePath{{id}}.encoded(),window.mapToGlobal(QPoint(90,200)));
                flush();drive.stop();
                if(!failure.isEmpty())throw std::runtime_error(failure.toStdString());
                const auto* part=window.workspace_.open_assembly(assembly_doc.document_id)->session.document().find_occurrence(id);
                check(chosen&&part&&part->suppressed==suppress,"Tree suppression failed");
            };
            const auto check_branch=[&](QDialog* dialog,int row,Qt::CheckState expected,bool toggle){
                auto* tree=dialog->findChild<QTreeWidget*>("frameSources");
                auto* item=tree->topLevelItem(0)->child(row);
                check(item->data(0,Qt::CheckStateRole).isValid()&&item->checkState(0)==expected,
                    "Members list lost activity");
                if(!toggle)return;
                tree->scrollToItem(item);flush();
                const auto r=tree->visualItemRect(item);
                const auto p=QPoint(tree->isRightToLeft()?r.right()-8:r.left()+8,r.center().y());
                for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
                    QMouseEvent event(type,p,tree->viewport()->mapToGlobal(p),Qt::LeftButton,
                        type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(tree->viewport(),&event);
                }
                flush();
                check(item->checkState(0)==(expected==Qt::Checked?Qt::Unchecked:Qt::Checked),"Member list click failed");
            };
            const auto member_check=[&](QDialog* dialog,int row,Qt::CheckState expected,bool toggle){
                check_branch(dialog,row,expected,false);
                auto* table=dialog->findChild<QTableWidget*>("framePositions");
                check(table&&table->columnCount()==11&&table->horizontalHeader()->visualIndex(10)==1&&
                    table->horizontalHeaderItem(10)->text()==window.tr("Aktivní"),"Missing active column");
                auto* cell=table->cellWidget(row,10);
                auto* box=cell?cell->findChild<QCheckBox*>():nullptr;
                check(box&&box->isVisible()&&box->checkState()==expected&&
                    box->toolTip()==window.tr("Suppress or restore this member in the assembly tree. For a divided member this affects all pieces."),
                    "Wrong frame activity");
                if(!toggle)return;
                const auto p=box->rect().center();
                for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
                    QMouseEvent event(type,p,box->mapToGlobal(p),Qt::LeftButton,
                        type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(box,&event);
                }
                flush();
                check(table->isVisible()&&box->isChecked()==(expected!=Qt::Checked),"Activity click opened editor or failed");
            };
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
            auto choose40=[&](QDialog* dialog,bool rhs=false,bool tube=false,bool editing=false){
                auto* whole=dialog->findChild<QComboBox*>("frameAllSection");
                auto* button=dialog->findChild<QToolButton*>("frameBrowseAll");
                check(whole&&(editing||(whole->count()==0&&whole->currentIndex()==-1))&&button&&button->isVisible()&&button->isEnabled(),
                    "A new frame preselected stock or hid the File Manager");
                {
                    button->click();flush();
                    auto* picker=dynamic_cast<ComponentFileDialog*>(window.findChild<QDialog*>("frameStockPicker"));
                    check(picker,"No file manager before first profile");
                    for(const auto& source:window.application_settings_.file_manager.sources)
                        if(source.enabled&&source.id=="engineering_tables")
                            picker->browser()->navigate(QDir(source.resolved_path).filePath(tube?"15-SEMI-FINISHED/08-TUBES/01-STRUCTURAL":rhs?"15-SEMI-FINISHED/16-HOLLOW-SECTIONS/02-RHS":"15-SEMI-FINISHED/16-HOLLOW-SECTIONS/01-SHS"),false);
                    flush();
                    auto* files=picker->findChild<QTreeWidget*>("fileManagerFiles");
                    check(files,"No stock list");
                    for(int i=0;i<files->topLevelItemCount();++i)
                        if(files->topLevelItem(i)->text(0).startsWith(tube?"CHS-EN10219-generated":rhs?"RHS-EN10219-2-050x020x001.5-L200":"SHS-EN10219-2-040x040x003-L200")){
                            files->setCurrentItem(files->topLevelItem(i));flush();break;
                        }
                    picker->buttons()->button(QDialogButtonBox::Ok)->click();
                }
                flush();
                if(tube){
                    check(whole->count()==77&&whole->findText("CHS-EN10219 42.4x2.5")>=0&&whole->findText("CHS-EN10219 17.2x2")>=0,"Missing tube variants");
                    whole->setCurrentText("CHS-EN10219 42.4x2.5");flush();
                    return;
                }
                for(int i=0;i<whole->count();++i)check(whole->itemText(i).startsWith(rhs?"RHS ":"SHS "),"Mixed series");
                check(dialog->isEnabled()&&whole->currentText()==(rhs?"RHS 50×20×1.5":"SHS 40×40×3"),"Explicit section selection failed");
            };
            // Exercise the real Assembly tree, not the dialog's network tree.
            if(!qEnvironmentVariableIsSet("ZIMA_VERIFY_FRAME_COPIES")&&!qEnvironmentVariableIsSet("ZIMA_VERIFY_FRAME_FILES")){
                const auto before=owner->session.revision();
                const bool route=qEnvironmentVariableIsSet("ZIMA_VERIFY_ROUTE_LAYOUT");
                const auto start_filter=view->selection_filter();
                window.selection_filter_combo_->setCurrentIndex(int(viewer::SelectionFilter::Faces));flush();
                window.show_frame_layout({},route);flush();
                auto* d=window.findChild<QDialog*>(route?"routeLayoutDialog":"frameLayoutDialog");
                auto* refs=d?d->findChild<QTableWidget*>("frameSketchReferences"):nullptr;
                check(refs&&refs->rowCount()==1,"Expected an empty source list");
                const auto tree_pick=[&](const std::string& id,const char* role){
                    auto* t=window.tree_;
                    QTreeWidgetItem* row=nullptr;
                    for(QTreeWidgetItemIterator it(t);*it;++it)if((*it)->data(0,Qt::UserRole+3).toString()==role&&
                            (*it)->data(0,Qt::UserRole).toString().toStdString()==id){row=*it;break;}
                    check(row,"Missing assembly sketch row");
                    for(auto* parent=row->parent();parent;parent=parent->parent())parent->setExpanded(true);
                    t->scrollToItem(row);flush();
                    const QPointF pos=t->visualItemRect(row).center();
                    for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
                        QMouseEvent e(type,pos,t->viewport()->mapToGlobal(pos),Qt::LeftButton,
                            type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                        QApplication::sendEvent(t->viewport(),&e);
                    }
                    flush();
                };
                const auto& a=assembly_doc.sketches.front();
                const auto& b=assembly_doc.sketches.back();
                const auto* role=assembly_doc.find_cut(a.owner_container_id)?"assembly-cut":"assembly-sketch-container";
                tree_pick(a.owner_container_id,role);
                check(refs->rowCount()==2,"Assembly sketch container not selected");
                tree_pick(a.id,"assembly-sketch");
                check(refs->rowCount()==2,"Duplicate assembly sketch selection");
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FRAME_DIVISION")){
                    const auto choose=[&](int expected,int mode){
                        auto* box=d->findChild<QComboBox*>("frameStockDivision");
                        check(box&&box->count()==3&&box->currentIndex()==expected,"Frame division not restored");
                        box->setCurrentIndex(mode);flush();
                    };
                    const auto accept=[&]{
                        QPointer<QDialog> pending=d;
                        d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                        if(pending)throw std::runtime_error("Frame division failed: "+d->findChild<QLabel*>("frameStatus")->text().toStdString());
                    };
                    choose40(d);d->findChild<QPushButton*>("frameAssignAll")->click();flush();
                    choose(0,1);accept();
                    FrameSession session{window.workspace_,assembly_doc.document_id};
                    const auto equal=session.document().frames.at(0);
                    check(equal.division&&equal.division->equal&&equal.division->runs.size()==2&&
                        equal.positions.size()==5&&session.document().components.size()==5,"Wrong equal cut count");
                    auto open=[&]{
                        window.show_frame_layout(equal.id);flush();
                        d=window.findChild<QDialog*>("frameLayoutDialog");
                        check(d,"Cannot edit divided frame");
                    };
                    const auto generation=session.data_generation();
                    open();choose(1,2);member_check(d,0,Qt::Checked,true);d->reject();flush();
                    open();choose(1,1);member_check(d,0,Qt::Checked,true);member_check(d,0,Qt::Unchecked,true);accept();
                    check(generation==session.data_generation(),"Cancel or unchanged OK committed a divided frame");
                    open();check_branch(d,0,Qt::Checked,true);member_check(d,0,Qt::Unchecked,false);accept();
                    const auto activity=[&](const auto& doc,bool suppressed){
                        for(int i=0;i<5;++i){
                            const auto& id=equal.positions[i].occurrence;
                            const auto* c=doc.find_occurrence(id);
                            check(c&&c->visible&&c->suppressed==(suppressed&&i<3)&&
                                c->source_path==session.document().find_occurrence(id)->source_path,"Wrong divided member suppression");
                        }
                    };
                    check(session.document().frames.at(0)==equal,"Suppressing a free run rewrote its stock");
                    activity(session.document(),true);
                    session.document().save(file);
                    activity(assembly::AssemblyDocument::load(file),true);
                    check(session.undo(),"Activity Undo failed");activity(session.document(),false);
                    check(session.redo(),"Activity Redo failed");activity(session.document(),true);
                    open();member_check(d,0,Qt::Unchecked,true);accept();activity(session.document(),false);
                    tree_suppression(equal.positions[1].occurrence,true);
                    open();member_check(d,0,Qt::PartiallyChecked,false);
                    check_branch(d,0,Qt::PartiallyChecked,true);accept();activity(session.document(),false);
                    open();choose(1,2);accept();
                    const auto full=session.document().frames.at(0);
                    check(full.division&&!full.division->equal&&full.positions.size()==5,"Wrong full length count");
                    for(std::size_t i=0;i<5;++i)check(full.positions[i].occurrence==equal.positions[i].occurrence,"Lost piece identity");
                    session.document().save(file);
                    const auto cold=assembly::AssemblyDocument::load(file);
                    check(cold.frames.at(0)==full&&cold.components.size()==5,"Cold frame division failed");
                    open();choose(2,0);accept();
                    check(!session.document().frames.at(0).division&&session.document().components.size()==2,"Stale frame pieces");
                    check(session.undo()&&session.document().frames.at(0)==full&&
                          session.undo()&&session.document().frames.at(0)==equal&&
                          session.redo()&&session.document().frames.at(0)==full,"Frame division Undo/Redo");
                    // Finish the history action as the desktop does before
                    // measuring the next command's effect on the document.
                    window.refresh_tabs();window.refresh_scene();flush();
                    // Pick the actual group. One presence column must cover
                    // both design members and all five manufactured pieces.
                    const auto revision=session.data_generation();
                    const auto frame_name=window.tr("Frame structure %1").arg(1);
                    for(bool save:{false,true}){
                        document::FamilyTable draft;
                        draft.instances={{"A",{}},{"B",{}}};
                        window.edit_family_table_for_document(session.document().document_id,draft);flush();
                        auto* family=dynamic_cast<FamilyTableDialog*>(window.properties_dialog_);
                        check(family,"Family dialog unavailable for a frame");
                        auto* grid=family->findChild<QTableWidget*>("familyTableTable");
                        window.tree_->clearSelection();flush();
                        tree_pick(full.id,"assembly-frame");
                        check(grid&&grid->columnCount()==6&&grid->item(0,4)&&grid->item(0,4)->text()==frame_name,
                              "Family Tree pick did not bind the whole frame");
                        for(bool inspect:{true,false}){
                            auto* eye=grid->cellWidget(0,5)->findChild<QAbstractButton*>();
                            check(eye&&eye->isEnabled(),"Frame inspection unavailable");
                            eye->click();flush();
                            const auto refs=family->inspected_references();
                            check(inspect?(refs.size()==1&&refs.front()==document::FamilyColumn{"frame",full.id,{}}):refs.empty(),
                                  "Group inspection lost the frame identity");
                        }
                        for(int row:{1,2}){
                            auto* choice=qobject_cast<QComboBox*>(grid->cellWidget(row,4));
                            check(choice&&choice->count()==3,"Missing frame presence choices");
                            choice->setCurrentIndex(choice->findData(row==1?"yes":"no"));
                        }
                        flush();
                        check(family->grab().save(QString::fromStdWString((directory/"frame-family.png").wstring())),
                              "Frame Family dialog capture failed");
                        if(!save){
                            family->reject();flush();
                            check(session.data_generation()==revision,"Cancelled frame binding committed");
                        }else{
                            family->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                            const auto table=document::parse_family_table(session.document().family_table);
                            check(table.columns.size()==1&&table.bindings.begin()->second==document::FamilyColumn{"frame",full.id,{}}&&
                                  table.instances.size()==2&&table.instances[1].values.at(table.columns.front())=="no",
                                  "Group presence not saved by OK");
                        }
                    }
                    const auto parent=session.document().document_id;
                    for(const auto& row:{"B","A"}){
                        const auto key=workspace::open_family_instance(window.workspace_,window.kernel_,parent,row,false);
                        const auto& variant=window.workspace_.open_assembly(key)->session.document();
                        check(variant.frames.at(0)==full&&variant.components.size()==5,"Lost divided frame in variant");
                        for(const auto& p:full.positions){
                            const auto* c=variant.find_occurrence(p.occurrence);
                            check(c&&c->suppressed==(row[0]=='B'),"Incorrect presence from group column");
                        }
                    }
                    std::cout<<"Straight and circular frame division, edit, Cancel, unchanged OK, persistence, Undo/Redo and Family Table passed"<<std::endl;
                    return 0;
                }
                if(!route){
                    d->reject();flush();
                    window.selection_filter_combo_->setCurrentIndex(int(start_filter));flush();
                    const auto verify_preselection=[&]{
                        window.findChild<QAction*>("frameLayoutAction")->trigger();flush();
                        d=window.findChild<QDialog*>("frameLayoutDialog");
                        refs=d?d->findChild<QTableWidget*>("frameSketchReferences"):nullptr;
                        check(refs&&refs->rowCount()==2,"Frame preselection lost");
                        d->reject();flush();
                    };
                    tree_pick(a.owner_container_id,role);verify_preselection();
                    window.tree_->clearSelection();view->clear_selection();
                    window.selection_filter_combo_->setCurrentIndex(int(viewer::SelectionFilter::Faces));flush();
                    window.show_frame_layout();flush();
                    d=window.findChild<QDialog*>("frameLayoutDialog");
                    refs=d->findChild<QTableWidget*>("frameSketchReferences");
                    clicks.clear();pick(a.id);
                    check(refs->rowCount()==2,"Frame sketch click failed");
                    d->reject();flush();
                    window.selection_filter_combo_->setCurrentIndex(int(start_filter));flush();
                    pick(a.id);verify_preselection();
                    window.tree_->clearSelection();view->clear_selection();
                    window.selection_filter_combo_->setCurrentIndex(int(viewer::SelectionFilter::Faces));flush();
                    window.show_frame_layout();flush();
                    d=window.findChild<QDialog*>("frameLayoutDialog");
                    refs=d->findChild<QTableWidget*>("frameSketchReferences");
                    pick(a.id);
                    if(!example.isEmpty()){
                        auto* members=d->findChild<QTreeWidget*>("frameSources")->topLevelItem(0);
                        check(members->childCount()==int(a.segments.size()+a.arcs.size()),"Lost frame members");
                        std::cout<<"Frame sketch selected, members "<<members->childCount()<<std::endl;
                        check(owner->session.revision()==before,"Frame selection edited source");
                        choose40(d);d->findChild<QPushButton*>("frameAssignAll")->click();flush();
                        QPointer<QDialog> pending=d;
                        d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                        if(pending)throw std::runtime_error(d->findChild<QLabel*>("frameStatus")->text().toStdString());
                        const auto& built=owner->session.document();
                        check(built.frames.size()==1&&built.components.size()==7,"Real frame output");
                        built.save(file);
                        const auto cold=assembly::AssemblyDocument::load(file);
                        check(cold.frames.front().positions.size()==7,"Frame lost members");
                        check(owner->session.undo()&&owner->session.redo(),"Frame Undo/Redo");
                        return 0;
                    }
                }
                tree_pick(b.id,"assembly-sketch");
                check(refs->rowCount()==3,"Missing second assembly sketch");
                d->reject();flush();
                check(view->selection_filter()==viewer::SelectionFilter::Faces,"Lost previous selection filter");
                window.show_frame_layout({},route);flush();
                d=window.findChild<QDialog*>(route?"routeLayoutDialog":"frameLayoutDialog");
                refs=d?d->findChild<QTableWidget*>("frameSketchReferences"):nullptr;
                pick_both();flush();
                check(refs&&refs->rowCount()==3,"Assembly sketch view selection filtered out");
                d->reject();flush();
                window.selection_filter_combo_->setCurrentIndex(int(start_filter));flush();
                clicks.clear();
                check(owner->session.revision()==before,"Source selection mutated Assembly");
                std::cout<<"Assembly sketch tree and view selection passed"<<std::endl;
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FRAME_FEATURE"))return 0;
            }
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ROUTE_LAYOUT")){
                FrameSession session{window.workspace_,assembly_doc.document_id};
                auto mixed=session.document();
                auto path=assembly::AssemblyDocument::create_construction(document::ConstructionKind::Curve3D);
                for(const auto point:{kernel::Vec3{200,0,0},kernel::Vec3{200,200,0}}){
                    auto child=document::create_owned_point(path.id);child.origin=point;
                    path.curve_points.push_back(child);
                }
                mixed.constructions.push_back(path);
                mixed.insert_history_entry(assembly::AssemblyDocument::HistoryKind::Construction,path.id);
                session.commit(std::move(mixed));window.refresh_scene();flush();
                auto* action=window.findChild<QAction*>("routeLayoutAction");
                check(action&&action->isEnabled(),"Missing route action");
                const auto dialog=[&]{
                    auto* d=window.findChild<QDialog*>("routeLayoutDialog");
                    check(d&&d->isVisible(),"Missing route editor");
                    return d;
                };
                const auto confirm=[&](QDialog* d){
                    QPointer<QDialog> alive=d;
                    d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                    check(!alive||!alive->isVisible(),"Route not committed");
                };
                for(const auto* language:{"en","de","fr","ru","it","pl","cs"}){
                    QTemporaryDir dir;
                    QSettings ini(dir.filePath("config.ini"),QSettings::IniFormat);
                    ini.setValue("Application/Language",QString::fromLatin1(language));
                    ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));ini.sync();
                    const auto settings=ApplicationSettings::load(dir.path());
                    apply_application_translations(application,settings);
                    window.rebuild_application_toolbar();
                    action->trigger();flush();
                    auto* d=dialog();
                    check(action->text()==settings.qt_translations.value("Route")&&
                        d->findChild<QCheckBox*>("routeOpenTees")->text()==settings.qt_translations.value("Open tee branches")&&
                        d->findChild<QCheckBox*>("routeElbow")->text()==settings.qt_translations.value("Elbow EN 10253-1 (3D)")&&
                        d->findChild<QDoubleSpinBox*>("routeMaximum")->specialValueText()==settings.qt_translations.value("From profile"),
                        "Missing route translation");
                    d->reject();flush();
                }
                {
                    const auto revision=session.revision();
                    action->trigger();flush();
                    auto* route=dialog();choose40(route,false,true);
                    route->findChild<QComboBox*>("frameAllSection")->setCurrentText("CHS-EN10219 133x4");flush();
                    pick_both();
                    auto* tree=route->findChild<QTreeWidget*>("frameSources");
                    auto* corners=tree->topLevelItem(1);
                    check(corners&&corners->childCount()==4,"Expected four tube corners for clearance check");
                    const auto solves=kernel::body_calculation_count.load();
                    const auto* message=route->findChild<QLabel*>("frameStatus");
                    for(int i=0;i<4;++i){
                        tree->setCurrentItem(corners->child(i));flush();
                        route->findChild<QCheckBox*>("routeElbow")->click();flush();
                    }
                    check(message&&message->text().contains("62 mm"),"Missing 62 mm elbow overlap warning");
                    auto* runs=tree->topLevelItem(0);
                    check(runs&&runs->childCount()==4&&runs->child(2)->text(0).contains("−62 mm")&&
                          runs->child(3)->text(0).contains("−62 mm")&&!runs->child(0)->text(0).contains("−"),
                          "Missing or incorrect individual overlap markings");
                    route->grab().save(QString::fromStdWString((directory/"elbow-short.png").wstring()));
                    route->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                    check(dialog()==route&&message->text().contains("62 mm"),"Failed elbow confirmation closed");
                    route->findChild<QCheckBox*>("routeElbow")->click();flush();
                    check(runs->child(2)->text(0).contains("−62 mm")&&!runs->child(3)->text(0).contains("−"),
                          "Elbow edit did not clear the resolved shortage");
                    route->reject();flush();
                    check(kernel::body_calculation_count.load()==solves&&session.revision()==revision&&
                          session.document().components.empty(),"Elbow check changed material or history");
                }
                {
                    action->trigger();flush();
                    auto* route=dialog();choose40(route,false,true);
                    route->findChild<QComboBox*>("frameAllSection")->setCurrentText("CHS-EN10219 42.4x2.6");flush();
                    pick_both();
                    auto* tree=route->findChild<QTreeWidget*>("frameSources");
                    auto* corners=tree->topLevelItem(1);
                    check(corners&&corners->childCount()==4,"Expected four tube corners");
                    const auto solves=kernel::body_calculation_count.load();
                    for(int i:{0,1}){
                        tree->setCurrentItem(corners->child(i));flush();
                        auto* toggle=route->findChild<QCheckBox*>("routeElbow");
                        check(toggle&&toggle->isVisible()&&!toggle->isChecked(),"Missing elbow choice");
                        toggle->click();flush();
                    }
                    check(kernel::body_calculation_count.load()==solves,"Elbow draft calculated material");
                    route->grab().save(QString::fromStdWString((directory/"elbow-draft.png").wstring()));
                    confirm(route);
                    const auto frame=session.document().frames.at(0);
                    check(frame.route&&frame.route->elbows.size()==2&&frame.positions.size()==6&&
                        session.document().components.size()==6,"Missing elbow Parts");
                    const auto example=directory/"route-elbows.asmz";
                    session.document().save(example);
                    check(assembly::AssemblyDocument::load(example).frames.front()==frame,"Lost elbow bindings");
                    const auto revision=session.revision();const auto calls=kernel::body_calculation_count.load();
                    window.show_frame_layout(frame.id);flush();
                    auto* reopened=dialog();
                    auto* savedTree=reopened->findChild<QTreeWidget*>("frameSources");
                    savedTree->setCurrentItem(savedTree->topLevelItem(1)->child(0));flush();
                    auto* toggle=reopened->findChild<QCheckBox*>("routeElbow");
                    check(toggle&&toggle->isChecked(),"Elbow edit lost selection");
                    toggle->click();flush();reopened->reject();flush();
                    window.show_frame_layout(frame.id);flush();confirm(dialog());
                    check(session.revision()==revision&&kernel::body_calculation_count.load()==calls,
                          "Elbow cancel or unchanged OK recalculated");
                    check(session.undo()&&session.document().frames.empty()&&session.redo()&&
                          session.document().frames.front()==frame&&session.undo(),"Elbow undo or redo");
                    window.refresh_scene();flush();clicks.clear();
                }
                {
                    action->trigger();flush();
                    auto* route=dialog();choose40(route,false,true);pick_both();flush();
                    const auto choose_run=[&](QDialog* editor){
                        auto* t=editor->findChild<QTreeWidget*>("frameSources");
                        t->setCurrentItem(t->topLevelItem(0)->child(0));flush();
                    };
                    choose_run(route);
                    auto* add=route->findChild<QPushButton*>("routeAddSet");
                    check(add&&add->isVisible(),"Missing flange set command");
                    const auto calls=kernel::body_calculation_count.load();
                    add->click();flush();
                    auto* drill=route->findChild<QComboBox*>("routeSetDrilling");
                    check(drill&&drill->count()==2&&drill->itemData(1).toInt()==4,"Invalid DN32 drilling choices");
                    drill->setCurrentIndex(1);
                    route->findChild<QDoubleSpinBox*>("routeSetStation")->setValue(120.);
                    route->findChild<QDoubleSpinBox*>("routeGasket")->setValue(2.5);
                    route->findChild<QDoubleSpinBox*>("routeSetRoll")->setValue(35.);
                    route->findChild<QComboBox*>("routeSetEnd")->setCurrentIndex(1);flush();
                    check(kernel::body_calculation_count.load()==calls&&view->transient_edges().size()>40,
                          "Missing lightweight flange set preview");
                    route->grab().save(QString::fromStdWString((directory/"flange-set.png").wstring()));
                    confirm(route);
                    const auto saved=session.document().frames.at(0);
                    auto* zebra=window.findChild<QAction*>("zebraAction");
                    check(zebra&&zebra->isCheckable()&&!zebra->isChecked(),"Missing Zebra");
                    const auto base=view->grabFramebuffer();
                    const auto mesh_revision=view->base_mesh_revision();
                    const auto count=kernel::body_calculation_count.load();
                    zebra->trigger();flush();
                    const auto stripes=view->grabFramebuffer();
                    check(!base.isNull()&&stripes!=base&&view->base_mesh_revision()==mesh_revision,
                        "Zebra did not change surface shading");
                    stripes.save(QString::fromStdWString((directory/"zebra.png").wstring()));
                    zebra->trigger();flush();
                    check(view->grabFramebuffer()==base&&kernel::body_calculation_count.load()==count,
                        "Zebra changed the scene or recalculated geometry");
                    check(saved.route&&saved.route->flange_sets.size()==1&&saved.positions.size()==8&&
                          session.document().components.size()==8,"Missing flange assembly");
                    const auto& item=saved.route->flange_sets.front();
                    auto fitting=*session.document().find_occurrence(item.occurrences[1]);
                    check(item.station_mm==120.&&item.installed_mm==2.5&&item.roll_degrees==35.&&
                          item.drilling==4&&item.endpoint==saved.route->runs[0].last_point,"Lost flange values");
                    const auto revision=session.revision(),solves=kernel::body_calculation_count.load();
                    window.show_frame_layout(saved.id);flush();
                    auto* edit=dialog();choose_run(edit);
                    check(edit->findChild<QDoubleSpinBox*>("routeGasket")->value()==2.5,"Lost gasket setting");
                    edit->findChild<QPushButton*>("routeRemoveSet")->click();flush();edit->reject();flush();
                    window.show_frame_layout(saved.id);flush();confirm(dialog());
                    check(session.revision()==revision&&kernel::body_calculation_count.load()==solves,
                          "Set cancel or unchanged OK recalculated");
                    check(session.undo()&&session.document().frames.empty()&&session.redo()&&
                          session.document().frames.at(0)==saved&&session.undo(),"Flange undo/redo failed");
                    window.refresh_scene();flush();clicks.clear();
                    std::cout<<"Route flange set passed"<<std::endl;
                    // Use a second, independent occurrence of a real two-port
                    // Part. Its own placement is the only one this Route drives.
                    auto custom=session.document();
                    fitting.occurrence_id=kernel::make_stable_id();
                    fitting.placement={85.,52.,87.,14.,55.,27.};
                    custom.components.push_back(fitting);custom.synchronize_history();
                    session.commit(std::move(custom));window.refresh_scene();flush();
                    action->trigger();flush();
                    auto* positioned=dialog();choose40(positioned,false,true);pick_both();flush();choose_run(positioned);
                    auto* include=positioned->findChild<QToolButton*>("routeFittings");
                    check(include&&include->menu()&&include->menu()->actions().size()==1,"No user fitting offered");
                    const auto before_station=kernel::body_calculation_count.load();
                    include->menu()->actions().front()->trigger();flush();
                    choose_run(positioned);
                    auto* bind=positioned->findChild<QCheckBox*>("routePositionFitting");
                    check(bind&&bind->isVisible()&&bind->isEnabled(),"Missing station controls");
                    bind->click();flush();
                    auto* stationDistance=positioned->findChild<QDoubleSpinBox*>("routeStationDistance");
                    check(stationDistance->isVisible(),"Missing fitting distance");
                    stationDistance->setValue(120.);flush();
                    positioned->findChild<QDoubleSpinBox*>("routeStationRoll")->setValue(25.);flush();
                    auto* stationPort=positioned->findChild<QComboBox*>("routeStationPort");
                    check(stationPort->count()==2,"Missing inlet selection");
                    stationPort->setCurrentIndex(1);stationPort->activated(1);flush();
                    const auto near_port=stationPort->currentText().toStdString();
                    positioned->grab().save(QString::fromStdWString((directory/"route-station.png").wstring()));
                    check(kernel::body_calculation_count.load()==before_station,"Fitting draft calculated material");
                    confirm(positioned);
                    const auto result=session.document().frames.at(0);
                    const auto& station=result.route->stations.at(0);
                    check(station.station_mm==120.&&station.roll_degrees==25.&&station.near_port==near_port&&
                          station.occurrence==fitting.occurrence_id,"Lost custom fitting inputs");
                    const auto station_pose=session.document().find_occurrence(fitting.occurrence_id)->placement;
                    check(station_pose!=fitting.placement,"Custom fitting did not move");
                    const auto at_station=session.revision();
                    window.show_frame_layout(result.id);flush();
                    auto* again=dialog();choose_run(again);
                    auto* distance=again->findChild<QDoubleSpinBox*>("routeStationDistance");
                    check(distance->isVisible()&&distance->value()==120.,"Station edit lost endpoint or distance");
                    distance->setValue(90.);flush();again->reject();flush();
                    window.show_frame_layout(result.id);flush();confirm(dialog());
                    check(session.revision()==at_station&&session.document().find_occurrence(fitting.occurrence_id)->placement==station_pose,
                          "Cancel or unchanged OK moved custom fitting");
                    check(session.undo()&&session.document().find_occurrence(fitting.occurrence_id)->placement==fitting.placement&&
                          session.redo()&&session.document().find_occurrence(fitting.occurrence_id)->placement==station_pose&&
                          session.undo()&&session.undo()&&session.document().components.empty(),"Station Undo/Redo failed");
                    window.refresh_scene();flush();clicks.clear();
                    std::cout<<"Route station passed"<<std::endl;
                }
                {
                    auto source=session.document();
                    auto spatial=assembly::AssemblyDocument::create_construction(document::ConstructionKind::Curve3D);
                    for(const auto point:{kernel::Vec3{30,55,0},kernel::Vec3{350,55,0},
                                          kernel::Vec3{350,255,0},kernel::Vec3{350,255,160}}){
                        auto child=document::create_owned_point(spatial.id);child.origin=point;
                        spatial.curve_points.push_back(child);
                    }
                    source.constructions.push_back(spatial);
                    source.insert_history_entry(assembly::AssemblyDocument::HistoryKind::Construction,spatial.id);
                    session.commit(std::move(source));window.refresh_scene();flush();clicks.clear();
                    action->trigger();flush();
                    auto* route=dialog();choose40(route,false,true);
                    route->findChild<QComboBox*>("frameAllSection")->setCurrentText("CHS-EN10219 42.4x2.6");flush();
                    pick(spatial.entity_id);flush();
                    auto* tree=route->findChild<QTreeWidget*>("frameSources");
                    auto* nodes=tree->topLevelItem(1);
                    check(nodes&&nodes->childCount()==4,"Missing spatial route nodes");
                    const auto calls=kernel::body_calculation_count.load();
                    int bends=0;
                    for(int i=0;i<nodes->childCount();++i){
                        tree->setCurrentItem(nodes->child(i));flush();
                        auto* toggle=route->findChild<QCheckBox*>("routeElbow");
                        if(toggle->isVisible()&&toggle->isEnabled()){
                            toggle->click();flush();++bends;
                        }
                    }
                    check(bends==2&&kernel::body_calculation_count.load()==calls,"Spatial elbow preview");
                    route->grab().save(QString::fromStdWString((directory/"spatial.png").wstring()));
                    confirm(route);
                    const auto saved=session.document().frames.at(0);
                    check(saved.positions.size()==5&&saved.route->elbows.size()==2&&
                        std::abs(saved.positions[1].reach[0]+saved.positions[1].reach[1]-104.)<1.e-7,
                        "Wrong length between elbows in separate planes");
                    check(session.undo()&&session.document().frames.empty()&&session.redo()&&
                          session.document().frames.at(0)==saved&&session.undo()&&session.undo(),"Spatial route Undo/Redo");
                    window.refresh_scene();flush();clicks.clear();
                    std::cout<<"Connected spatial tube elbows passed"<<std::endl;
                }
                {
                    auto source=session.document();
                    auto spatial=assembly::AssemblyDocument::create_construction(document::ConstructionKind::Curve3D);
                    spatial.curve_type=document::Curve3DType::InterpolatingSpline;
                    for(const auto point:{kernel::Vec3{30,55,0},kernel::Vec3{180,65,5},
                                          kernel::Vec3{350,55,25},kernel::Vec3{500,35,0}}){
                        auto child=document::create_owned_point(spatial.id);child.origin=point;
                        spatial.curve_points.push_back(child);
                    }
                    source.constructions.push_back(spatial);
                    source.insert_history_entry(assembly::AssemblyDocument::HistoryKind::Construction,spatial.id);
                    session.commit(std::move(source));window.refresh_scene();flush();clicks.clear();
                    action->trigger();flush();
                    auto* route=dialog();choose40(route,false,true);
                    route->findChild<QComboBox*>("frameAllSection")->setCurrentText("CHS-EN10219 42.4x2.6");flush();
                    const auto calls=kernel::body_calculation_count.load();
                    pick(spatial.entity_id);flush();
                    check(kernel::body_calculation_count.load()==calls,"Spline preview recalculated material");
                    route->grab().save(QString::fromStdWString((directory/"spline.png").wstring()));
                    confirm(route);
                    const auto saved=session.document().frames.at(0);
                    check(saved.positions.size()==1&&session.undo()&&session.document().frames.empty()&&
                          session.redo()&&session.document().frames.at(0)==saved&&session.undo()&&session.undo(),
                          "Spline route Undo/Redo");
                    window.refresh_scene();flush();clicks.clear();
                    std::cout<<"Spatial spline route passed"<<std::endl;
                }
                {
                    action->trigger();flush();
                    auto* route=dialog();choose40(route,false,true);
                    route->findChild<QComboBox*>("frameAllSection")->setCurrentText("CHS-EN10219 42.4x2.6");flush();
                    pick(assembly_doc.sketches.front().id);pick(path.entity_id);flush();
                    const auto calls=kernel::body_calculation_count.load();
                    auto* openings=route->findChild<QCheckBox*>("routeOpenTees");
                    check(openings&&openings->isVisible()&&!openings->isChecked(),"Tee opening default");
                    openings->click();flush();
                    check(calls==kernel::body_calculation_count.load(),"Tee preview calculated a body");
                    confirm(route);
                    const auto saved=session.document().frames.at(0);
                    check(saved.route->open_tees&&saved.positions.size()==3,"Missing tee");
                    const auto revision=session.revision();
                    window.show_frame_layout(saved.id);flush();
                    check(dialog()->findChild<QCheckBox*>("routeOpenTees")->isChecked(),"Tee lost on edit");
                    dialog()->findChild<QCheckBox*>("routeOpenTees")->click();
                    dialog()->reject();flush();
                    check(session.revision()==revision&&session.document().frames.at(0)==saved,"Tee Cancel");
                    check(session.undo()&&session.document().frames.empty()&&session.redo()&&
                          session.document().frames.at(0)==saved&&session.undo(),"Tee Undo/Redo");
                    window.refresh_scene();flush();clicks.clear();
                    std::cout<<"Tee opening switch passed"<<std::endl;
                }
                action->trigger();flush();
                auto* d=dialog();choose40(d,false,true);
                pick(assembly_doc.sketches.front().id);pick(path.entity_id);
                check(d->findChild<QTableWidget*>("frameSketchReferences")->rowCount()==3,"Missing route inputs");
                d->findChild<QDoubleSpinBox*>("routeMinimum")->setValue(80.);
                d->findChild<QDoubleSpinBox*>("routeMaximum")->setValue(240.);
                check(d->grab().save(QString::fromStdWString((directory/"route.png").wstring())),"Route capture failed");
                confirm(d);
                const auto saved=session.document().frames.at(0);
                check(saved.route&&saved.route->runs.size()==3&&saved.positions.size()==5&&
                    session.document().components.size()==5,"Route source and piece counts");
                check(std::abs(saved.positions[0].last.x-240.)<1.e-7&&
                    std::abs(saved.positions[1].first.x-240.)<1.e-7,"Wrong route split");
                session.document().save(directory/"route.asmz");
                check(assembly::AssemblyDocument::load(directory/"route.asmz").frames.front()==saved,"Route round trip");
                check(session.undo()&&session.document().frames.empty()&&session.redo()&&session.document().frames.at(0)==saved,
                    "Route Undo/Redo");
                const auto revision=session.revision();
                const auto calls=kernel::body_calculation_count.load();
                window.show_frame_layout(saved.id);flush();confirm(dialog());
                check(session.revision()==revision&&kernel::body_calculation_count.load()==calls,"Unchanged route recalculated");
                window.show_frame_layout(saved.id);flush();
                dialog()->findChild<QDoubleSpinBox*>("routeMaximum")->setValue(500.);
                confirm(dialog());
                const auto& shortened=session.document().frames.at(0);
                check(shortened.positions.size()==3&&session.document().components.size()==3&&
                    shortened.positions[0].occurrence==saved.positions[0].occurrence,"Old stock pieces survived");
                check(session.undo()&&session.document().frames.at(0)==saved&&session.redo(),"Route edit Undo/Redo");
                window.show_frame_layout(saved.id);flush();
                dialog()->findChild<QDoubleSpinBox*>("routeMinimum")->setValue(490.);
                dialog()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                check(dialog()->isVisible()&&!session.document().frames.at(0).unresolved,"First failure published");
                confirm(dialog());
                check(session.document().frames.at(0).unresolved&&session.document().components.size()==3&&session.undo(),
                    "Unresolved route did not retain Parts");
                window.refresh_scene();flush();
                using Mode=AssemblyWorkspaceWindow::ApplicationMode;
                window.set_active_application(Mode::Cfd);flush();
                auto* pipes=window.findChild<QAction*>("pipeNetworkAction");
                check(pipes&&pipes->isEnabled(),"Pipe CFD command missing");
                const auto editor=[&]{
                    auto* pipe=window.findChild<QDialog*>("pipeNetworkDialog");
                    check(pipe&&pipe->isVisible(),"Pipe editor missing");return pipe;
                };
                for(const auto* language:{"en","de","fr","ru","es","pt","zh","ja","ar","fa","he","tr","hi","it","pl","cs"}){
                    QTemporaryDir dir;
                    QSettings ini(dir.filePath("config.ini"),QSettings::IniFormat);
                    ini.setValue("Application/Language",QString::fromLatin1(language));
                    ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));ini.sync();
                    const auto settings=ApplicationSettings::load(dir.path());
                    apply_application_translations(application,settings);
                    window.rebuild_application_toolbar();
                    pipes->trigger();flush();
                    auto* pipe=editor();
                    auto* ends=pipe->findChild<QTableWidget*>("pipeEnds");
                    check(ends&&ends->rowCount()==5,"Pipe ends do not match Route");
                    check(pipes->text()==settings.qt_translations.value("Pipe network (1D)"),"Pipe locale");
                    auto* boundary=static_cast<QDoubleSpinBox*>(ends->cellWidget(0,2));
                    boundary->setValue(250.);
                    pipe->findChild<QPushButton*>("pipeCalculate")->click();flush();
                    check(ends->item(0,5)&&ends->item(0,5)->text()!="0","Pipe flow missing");
                    check(pipe->grab().save(QString::fromStdWString((directory/(std::string("pipe-")+language+".png")).wstring())),"Pipe capture failed");
                    boundary->setValue(125.);
                    check(!ends->item(0,5),"Stale pipe solution");
                    pipe->reject();flush();
                    check(session.document().cfd_studies.empty(),"Cancel saved pipe calculation");
                }
                pipes->trigger();flush();
                editor()->findChild<QCheckBox*>("pipeFem")->setChecked(true);
                confirm(editor());
                const auto fem=session.document().fem_studies;
                check(fem.size()==1&&fem[0].conditions.size()==3&&fem[0].sources.size()==3,"Missing pressure transfer");
                for(const auto& item:fem[0].conditions)check(!item.definition.references.empty()&&
                    item.definition.kind==document::FemConditionKind::Pressure,"Missing cylindrical target");
                const auto studies=session.document().cfd_studies;
                check(studies.size()==1&&studies[0].source==saved.id&&studies[0].kind=="pipe1d-v1","CFD route not saved");
                session.document().save(directory/"pipe.asmz");
                const auto after=assembly::AssemblyDocument::load(directory/"pipe.asmz");
                check(after.cfd_studies==studies&&after.fem_studies==fem,"Pipe round trip");
                check(session.undo()&&session.document().cfd_studies.empty()&&session.document().fem_studies.empty()&&session.redo()&&session.document().fem_studies==fem,"Pipe undo/redo");
                const auto before=session.revision();
                QTreeWidgetItem* entry=nullptr;
                for(QTreeWidgetItemIterator it(window.tree_);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="cfd-study")entry=*it;
                check(entry,"Pipe tree row missing");
                window.open_cfd_study(entry);flush();confirm(editor());
                check(session.revision()==before,"Unchanged pipe study created history");
                std::cout<<"Mixed sketch and 3D curve stock routing passed"<<std::endl;
                return 0;
            }
            if(const auto file=qEnvironmentVariable("ZIMA_VERIFY_FRAME_EDIT");!file.isEmpty()){
                check(window.open_document_path(file),"Cannot load dissolved frame");flush();
                const auto top=window.workspace_.active_document_id();
                const auto& origins=window.workspace_.open_assembly(top)->session.document().frame_copy_origins;
                check(!origins.empty(),"No dissolved copy");
                const auto [copy,original]=*origins.begin();
                const auto edit=[&](const std::string& expected,const QString& role){
                    const auto path=assembly::InstancePath{{copy}}.encoded();
                    QTreeWidgetItem* row=nullptr;
                    for(QTreeWidgetItemIterator it(window.tree_);*it;++it)
                        if((*it)->data(0,Qt::UserRole+3)=="part-occurrence"&&
                           (*it)->data(0,Qt::UserRole+1).toString().toStdString()==path)row=*it;
                    check(row,"Missing copy in Tree");
                    row->setExpanded(true);flush();
                    QTreeWidgetItem* entry=nullptr;
                    for(QTreeWidgetItemIterator it(window.tree_);*it;++it)
                        if((*it)->data(0,Qt::UserRole+3)==role&&
                           (*it)->data(0,Qt::UserRole+1).toString().toStdString()==path)entry=*it;
                    check(entry,"Missing passive member history");
                    window.edit_occurrence_history(entry);flush();
                    check(window.workspace_.active_occurrence_path()==assembly::InstancePath{{expected}}.encoded(),
                        "Wrong edit site for member history");
                    check(window.properties_dialog_,"No properties opened for copy");
                    window.properties_dialog_->close();flush();
                    window.deactivate_active_occurrence_for_test();flush();
                };
                edit(original,"passive-part-container");
                edit(original,"passive-part-construction");
                workspace::remove_component(window.workspace_,window.kernel_,top,original);
                window.refresh_scene();flush();
                edit(copy,"passive-part-container");
                std::cout<<"Dissolved copy: feature and plane editors at original and surviving site passed"<<std::endl;
                return 0;
            }
            if(const auto roof=qEnvironmentVariable("ZIMA_VERIFY_FRAME_ROOF");!roof.isEmpty()){
                // This optional test runs only on an isolated copy of a layout.
                check(window.open_document_path(roof),"Cannot load roof");flush();
                const auto root=window.workspace_.active_document_id();
                const auto layouts=workspace::frame::sketch_sources(window.workspace_,root);
                const int size=qEnvironmentVariableIsSet("ZIMA_VERIFY_FRAME_BRACE")?7:6;
                const auto sk=std::ranges::find_if(layouts,[&](const auto& s){return s.lines.size()==size;});
                check(sk!=layouts.end(),"Missing roof sketch");
                const auto before=window.workspace_.open_assembly(root)->session.document().frames;
                const auto repair=qEnvironmentVariableIsSet("ZIMA_VERIFY_FRAME_VEE")&&!before.empty();
                window.show_frame_layout(repair?before.front().id:std::string{});flush();
                auto* editor=window.findChild<QDialog*>("frameLayoutDialog");
                check(editor,"Missing roof dialog");
                if(!repair){pick(sk->sketch);choose40(editor,true);}
                auto* tree=editor->findChild<QTreeWidget*>("frameSources");
                const auto count=[&]{
                    std::set<std::string> ids;
                    for(const auto& e:view->transient_edges())ids.insert(e.reference.owner_id);
                    return ids.size();
                };
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FRAME_VEE")){
                    auto* stock=editor->findChild<QComboBox*>("frameAllSection");
                    const bool tubes=qEnvironmentVariableIsSet("ZIMA_VERIFY_FRAME_ARCH_TUBES");
                    const auto roll=qEnvironmentVariable("ZIMA_VERIFY_FRAME_BRACE_ROLL");
                    if(!roll.isEmpty()){
                        check(repair&&size==7&&!tubes,"Expected an existing seven-member RHS frame");
                        tree->setCurrentItem(tree->topLevelItem(0)->child(0));flush();
                        auto* table=editor->findChild<QTableWidget*>("frameEditorRows");
                        auto* angle=qobject_cast<QDoubleSpinBox*>(table->cellWidget(0,3));
                        angle->setValue(-12.);angle->setValue(roll.toDouble());flush();
                        editor->findChild<QPushButton*>("frameBack")->click();flush();
                    }else if(tubes)choose40(editor,false,true,true);
                    else{
                        stock->setCurrentText("RHS 60×20×2");flush();
                        check(stock->currentText()=="RHS 60×20×2","Missing RHS 60");
                    }
                    if(roll.isEmpty())editor->findChild<QPushButton*>("frameAssignAll")->click();
                    flush();
                    check(count()==size,"Missing V overview");
                    auto* joints=tree->topLevelItem(1);
                    auto lines=sk->lines;
                    if(repair){
                        const auto& positions=before.front().positions;
                        std::ranges::stable_sort(lines,{},[&](const auto& line){
                            return std::ranges::find(positions,line.source.segment,&assembly::FramePosition::segment)-positions.begin();
                        });
                    }
                    const auto layout=workspace::frame::prepare(lines);
                    int three=0;
                    editor->grab().save(QString::fromStdWString((directory/"network.png").wstring()));
                    for(int i=0;i<joints->childCount();++i){
                        const auto& node=layout.nodes.at(joints->child(i)->data(0,Qt::UserRole).toInt());
                        if(node.kind!=workspace::frame::Joint::Vee&&!node.brace)continue;
                        tree->setCurrentItem(joints->child(i));flush();
                        check(count()==3,"Missing V joint or brace wires");
                        if(node.brace&&!roll.isEmpty()){
                            auto* table=editor->findChild<QTableWidget*>("frameEditorRows");
                            if(std::ranges::find(node.sources,1u)!=node.sources.end()){
                                const int base=node.sources[0]==0?0:1;
                                auto* rail=qobject_cast<QComboBox*>(table->cellWidget(base,5));
                                auto* post=qobject_cast<QComboBox*>(table->cellWidget(1-base,5));
                                check(rail&&post&&rail->count()==4&&post->count()==4,"Missing corner section option");
                                rail->setCurrentIndex(1);flush();
                                check(post->currentIndex()==3,"Missing rolled butt cope on post");
                                post->setCurrentIndex(2);flush();
                                check(post->currentIndex()==2,"Cannot request planar butt");
                                post->setCurrentIndex(1);flush();
                                check(rail->currentIndex()==3,"Cannot reverse rolled butt");
                                post->setCurrentIndex(3);flush();
                                check(rail->currentIndex()==1,"Cannot restore extended base");
                            }
                            auto* cut=qobject_cast<QComboBox*>(table->cellWidget(2,5));
                            check(cut&&cut->currentIndex()==1,"No automatic section cope on corner brace");
                            cut->setCurrentIndex(0);flush();
                            check(cut->currentIndex()==0,"Cannot select straight brace cut");
                            cut->setCurrentIndex(1);flush();
                        }
                        ++three;
                        editor->grab().save(QString::fromStdWString((directory/(node.brace?"brace.png":"vee.png")).wstring()));
                    }
                    check(three==size-5,"Missing shared V or corner brace");
                    if(tubes){
                        int corners=0,tees=0;
                        for(int i=0;i<joints->childCount();++i){
                            const auto& node=layout.nodes.at(joints->child(i)->data(0,Qt::UserRole).toInt());
                            if(!node.through||!lines[*node.through].arc.sweep)continue;
                            tree->setCurrentItem(joints->child(i));flush();
                            auto* table=editor->findChild<QTableWidget*>("frameEditorRows");
                            int row=node.sources[0]==*node.through?1:0;
                            auto* cut=qobject_cast<QComboBox*>(table->cellWidget(row,5));
                            check(cut&&cut->count()==(node.corner_arc?3:2),"Incorrect arch choices");
                            if(node.corner_arc){
                                ++corners;
                                auto* peer=qobject_cast<QComboBox*>(table->cellWidget(1-row,5));
                                check(peer,"Cannot choose mitre from arch row");
                                peer->setCurrentIndex(1);flush();
                                check(cut->currentIndex()==2,"Mitre not synchronized");
                                cut->setCurrentIndex(0);flush();
                                check(peer->currentIndex()==0,"Through arch not restored");
                                cut->setCurrentIndex(2);flush();
                            }else{
                                ++tees;
                                cut->setCurrentIndex(1);flush();
                            }
                            qobject_cast<QDoubleSpinBox*>(table->cellWidget(row,6))->setValue(.75);
                            flush();
                        }
                        check(corners==2&&tees==2,"Missing arch corner or tee");
                        editor->grab().save(QString::fromStdWString((directory/"curved.png").wstring()));
                    }
                    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FRAME_COPE")){
                        for(int i=0;i<joints->childCount();++i){
                            const auto& node=layout.nodes.at(joints->child(i)->data(0,Qt::UserRole).toInt());
                            if(!node.through||node.kind!=workspace::frame::Joint::Tee)continue;
                            if(std::ranges::find(node.sources,2)==node.sources.end())continue;
                            tree->setCurrentItem(joints->child(i));flush();
                            auto* table=editor->findChild<QTableWidget*>("frameEditorRows");
                            int row=node.sources[0]==2?0:1;
                            qobject_cast<QDoubleSpinBox*>(table->cellWidget(row,3))->setValue(17.);
                            qobject_cast<QComboBox*>(table->cellWidget(row,5))->setCurrentIndex(1);
                            qobject_cast<QDoubleSpinBox*>(table->cellWidget(row,6))->setValue(.75);
                            flush();break;
                        }
                    }
                    editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                    FrameSession session{window.workspace_,root};
                    check(session.document().frames.size()==1&&!session.document().frames.front().unresolved,"V frame did not calculate");
                    const auto saved=session.document().frames.front();
                    if(!roll.isEmpty()){
                        check(saved.positions[0].roll_degrees==roll.toDouble(),"Lost base roll");
                        check(std::ranges::any_of(saved.positions[1].profile_gap_mm,[](auto gap){return bool(gap);}),
                            "Missing saved outer butt cope");
                        for(int i:{3,4,5})check(std::ranges::count(saved.positions[i].profile_gap_mm,0.)==1,
                            "Missing saved cope on diagonal or post");
                    }
                    check(saved.positions.size()==size&&saved.positions[0].section==(tubes?"CHS-EN10219 42.4x2.5":"RHS 60×20×2"),"Lost V material");
                    if(tubes){
                        const auto& arc=saved.positions.at(5);
                        check(arc.arc.sweep&&arc.slope[0]&&arc.slope[1],"Missing arch end planes");
                        for(int j:{2,4})check(std::ranges::count(saved.positions[j].profile_gap_mm,.75)==1,"Lost toroidal clearance");
                    }
                    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FRAME_COPE"))
                        check(saved.positions[2].roll_degrees==17.&&saved.positions[2].profile_gap_mm[0]==.75,"Lost V rotation or cope");
                    session.document().save(directory/"vee.asmz");
                    const auto reopened=assembly::AssemblyDocument::load(directory/"vee.asmz");
                    check(reopened.frames.size()==1&&reopened.frames.front()==saved,"V frame changed on reopen");
                    for(auto& p:saved.positions){
                        const auto* part=reopened.find_occurrence(p.occurrence);
                        check(part,"Missing reopened V position");
                        const auto source=document::PartDocument::load(part->source_path);
                        if(!roll.isEmpty() && &p==&saved.positions[1])
                            check(std::ranges::any_of(source.history,[](const auto& f){return f.combine_mode==document::CombineMode::Subtract;}),
                                "Missing native outer butt cutter");
                        if(!roll.isEmpty()&&(&p==&saved.positions[3]||&p==&saved.positions[4]))
                            check(std::ranges::count(source.history,document::CombineMode::Subtract,
                                [](const auto& f){return f.combine_mode;})>=2,"Missing native brace cutters");
                        auto result=window.kernel_.evaluate_history(source.kernel_operations());
                        check(!result.empty()&&result.back().volume>0.&&result.back().calculation_errors.empty(),"Invalid V member");
                    }
                    if(tubes||!roll.isEmpty()){
                        const auto rev=session.revision(),calls=kernel::body_calculation_count.load();
                        window.show_frame_layout(saved.id);flush();
                        window.findChild<QDialog*>("frameLayoutDialog")->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                        check(session.revision()==rev&&calls==kernel::body_calculation_count.load(),"Unchanged roof recalculated");
                    }
                    check(session.undo()&&session.document().frames==before&&session.redo()&&session.document().frames.at(0)==saved,"V undo failed");
                    // Explicit regeneration can replace the workspace sessions.
                    window.regenerate_active_document();flush();
                    const auto& updated=window.workspace_.open_assembly(root)->session.document();
                    check(updated.frames.size()==1&&updated.frames.front()==saved,"V changed on regeneration");
                    std::cout<<"Skeleton V: "<<size<<" regenerated members, shared joints="<<three<<", reopen, Undo/Redo passed"<<std::endl;
                    return 0;
                }
                check(count()==6,"Missing roof overview");
                tree->setCurrentItem(tree->topLevelItem(0)->child(5));flush();
                check(count()==1,"Selected roof did not isolate one wire");
                auto* fields=editor->findChild<QTableWidget*>("frameEditorRows");
                auto* turn=qobject_cast<QDoubleSpinBox*>(fields->cellWidget(0,3));
                check(turn,"No arc rotation");turn->setValue(90.);flush();
                editor->findChild<QPushButton*>("frameBack")->click();flush();
                check(count()==6,"Missing roof after roll");
                auto* joints=tree->topLevelItem(1);
                check(joints->childCount()==8,"Missing roof joints");
                for(int i=0;i<joints->childCount();++i){
                    tree->setCurrentItem(joints->child(i));flush();
                    check(fields->rowCount()==2&&count()==2&&view->extent_manipulators().size()==1&&
                        view->extent_manipulators().front().point_only,"Roof joint lost a wire or its active grip");
                }
                editor->findChild<QPushButton*>("frameBack")->click();flush();
                check(count()==6&&view->extent_manipulators().empty(),"Roof joint did not return to overview");
                editor->grab().save(QString::fromStdWString((directory/"roof.png").wstring()));
                editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                const auto& doc=window.workspace_.open_assembly(root)->session.document();
                check(doc.frames.size()==1&&!doc.frames.front().unresolved,"Roof failed");
                const auto frame=doc.frames.front();int cuts=0;
                for(const auto& row:frame.positions){
                    const auto* part=doc.find_occurrence(row.occurrence);
                    check(part&&row.section=="RHS 50×20×1.5","Missing roof material");
                    auto stock=document::PartDocument::load(part->source_path);
                    if(stock.history.size()==2&&stock.history.back().combine_mode==document::CombineMode::Subtract)++cuts;
                }
                check(cuts==4&&frame.positions.back().quarter_turn,"Missing one of four trims or rotation");
                doc.save(directory/"roof.asmz");
                check(assembly::AssemblyDocument::load(directory/"roof.asmz").frames.front()==frame,"Roof round trip failed");
                window.regenerate_active_document();flush();
                check(window.workspace_.open_assembly(root)->session.document().frames.front()==frame,"Roof regeneration changed positions");
                std::cout<<"Roof: 6 wires, a rotated arc, 4 curved cuts, save and regeneration passed"<<std::endl;
                return 0;
            }
            {
                auto create=[&](bool tube=false){
                    window.show_frame_layout({});flush();
                    auto* d=window.findChild<QDialog*>("frameLayoutDialog");
                    check(d,"Missing frame dialog");choose40(d,false,tube);return d;
                };
                auto confirm=[&](QDialog* d){
                    QPointer<QDialog> alive=d;
                    d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                    check(!alive||!alive->isVisible(),"Test frame not committed");
                };
                auto* rails=create();pick(assembly_doc.sketches.at(0).id);confirm(rails);
                auto* legs=create();clicks.clear();pick(assembly_doc.sketches.at(1).id);
                auto* fit=legs->findChild<QPushButton*>("frameFitAll");
                check(fit&&fit->isVisible(),"Independent end adjustment unavailable");
                const auto before=kernel::body_calculation_count.load();
                auto* list=legs->findChild<QTableWidget*>("framePositions");
                list->cellClicked(0,1);flush();
                auto* one=legs->findChild<QPushButton*>("frameFitOne");
                check(one&&one->isVisible(),"Single-member end adjustment unavailable");
                one->click();flush();
                auto* fields=legs->findChild<QTableWidget*>("frameEditorRows");
                for(int col:{4,5})check(std::abs(qobject_cast<QDoubleSpinBox*>(fields->cellWidget(0,col))->value()+20.)<1.e-6,
                    "Preview did not adjust both ends");
                legs->findChild<QPushButton*>("frameBack")->click();flush();
                fit->click();flush();
                check(kernel::body_calculation_count.load()==before,"End adjustment calculated geometry");
                confirm(legs);
                for(const auto& p:owner->session.document().frames.back().positions)
                    for(double x:p.corrections)check(std::abs(x+20.)<1.e-6,"Wrong frame face");
                check(owner->session.undo()&&owner->session.undo(),"Undo independent frames");
                window.refresh_scene();flush();clicks.clear();
                auto* pipes=create(true);pick_both();flush();
                check(!pipes->findChild<QPushButton*>("frameFitAll")->isVisible()&&
                      view->transient_edges().size()==24,"Unexpected tube network preview");
                confirm(pipes);
                const auto& tubes=owner->session.document().frames.back();
                check(tubes.positions.size()==4&&tubes.positions[0].section=="CHS-EN10219 42.4x2.5","Wrong stock after OK");
                const auto version=owner->session.revision(),calls_before=kernel::body_calculation_count.load();
                window.show_frame_layout(tubes.id);flush();
                confirm(window.findChild<QDialog*>("frameLayoutDialog"));
                check(owner->session.revision()==version&&kernel::body_calculation_count.load()==calls_before,
                    "Unchanged tube frame was rebuilt");
                check(owner->session.undo()&&owner->session.document().frames.empty(),"Undo tubes");
                window.refresh_scene();flush();clicks.clear();
                std::cout<<"Independent ends and round tube variants passed"<<std::endl;
            }
            const auto revision=owner->session.revision();
            const auto calls=kernel::body_calculation_count.load();
            for(const auto* language:{"en","de","fr","ru","es","pt","zh","ja","ar","fa","he","tr","hi","it","pl","cs"}){
                QTemporaryDir dir;check(dir.isValid(),"Missing isolated language settings");
                QSettings ini(dir.filePath("config.ini"),QSettings::IniFormat);
                ini.setValue("Application/Language",QString::fromLatin1(language));
                ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));ini.sync();
                const auto settings=ApplicationSettings::load(dir.path());
                apply_application_translations(application,settings);
                if(std::string_view(language)=="cs")
                    for(const char* label:{"Delete","Smazat","Odebrat"})
                        check(window.tr(label)==window.tr("Odstranit"),"Inconsistent Czech remove action");
                auto* action=window.findChild<QAction*>("frameLayoutAction");
                check(action&&action->isEnabled(),"Frame action unavailable");
                action->trigger();flush();
                auto* dialog=window.findChild<QDialog*>("frameLayoutDialog");
                check(dialog,"No frame dialog");
                auto* tree=dialog->findChild<QTreeWidget*>("frameSources");
                auto* modes=dialog->findChild<QTabWidget*>("frameModes");
                auto* rows=dialog->findChild<QTableWidget*>("framePositions");
                check(tree&&modes&&rows&&tree->topLevelItemCount()==2&&tree->topLevelItem(1)->text(0)==settings.qt_translations.value("Nodes"),"Missing frame controls");
                check(modes->tabText(0)==settings.qt_translations.value("Network"),"Untranslated frame tab");
                const auto* stock_modes=dialog->findChild<QComboBox*>("frameStockDivision");
                check(stock_modes&&stock_modes->count()==3&&stock_modes->itemText(0)==settings.qt_translations.value("No division")&&
                    stock_modes->itemText(1)==settings.qt_translations.value("Equal lengths")&&
                    stock_modes->itemText(2)==settings.qt_translations.value("Full lengths and remainder"),"Untranslated frame division");
                check(dialog->findChild<QLabel*>("frameMixedSources")->text()==settings.qt_translations.value(
                    "This frame combines assembly and skeleton sketches. Only connected members need a common plane."),"Untranslated mixed-source notice");
                for(const char* label:{"Delete","Delete this frame and its members from the assembly? The source sketches and part files will be kept.",
                        "Komponentu nelze odstranit","Komponentu používá závislý objekt nebo skica sestavy."}){
                    const auto value=settings.qt_translations.value(QString::fromUtf8(label));
                    check(!value.isEmpty()&&window.tr(label)==value,"Untranslated frame removal");
                }
                for(const char* label:{"Arc %1","Tangent joint",
                        "Aktivní","Suppressed","Suppress or restore this member in the assembly tree. For a divided member this affects all pieces.",
                        "Frame structure %1","Remove the frame from the Family Table first.","Edit the suppressed frame in the parent assembly.",
                        "Select a component or dimension, or select a whole frame in the assembly tree. No suppresses all its members. Yes preserves individual settings.",
                        "Up to nearest face",
                        "Ends with a matching face: %1",
                        "Copy distances to perpendicular faces of other frames at both ends. Run again after moving the frames.",
                        "Stock division","Division uses the maximum length from each profile’s Relations. Circular arcs are measured along the profile axis. Posts are trimmed to the curved profile.",
                        "Click a member, profile number or joint to edit it. Drag the purple point in the 3D view to adjust the height.",
                        "V joint","Copy of profile %1","Copy orientation","Original orientation","Swap ends","Turn over","Swap ends and turn over","Standard trim","Trim by section",
                        "Select a sketch in the tree or click its line or arc in the 3D view."}){
                    const auto value=settings.qt_translations.value(QString::fromUtf8(label));
                    check(!value.isEmpty()&&window.tr(label)==value,"Untranslated circular member");
                }
                auto* choose=dialog->findChild<QToolButton*>("frameBrowseAll");
                check(choose&&choose->text()==settings.qt_translations.value("Choose profile…"),"Missing localized stock selector");
                pick_both();flush();
                check(rows->rowCount()==0&&!modes->isTabEnabled(1),"Profiles created without choosing a section");
                if(std::string_view(language)=="cs"){
                    dialog->grab().save(QString::fromStdWString((directory/"cs-empty.png").wstring()));
                    choose->click();flush();
                    auto* picker=window.findChild<QDialog*>("frameStockPicker");
                    check(picker,"Empty stock browser unavailable");
                    picker->reject();flush();
                }
                tree->setCurrentItem(tree->topLevelItem(0)->child(1));flush();
                check(view->transient_edges().size()==1&&view->transient_edges()[0].points.front().y==300.,
                    "Missing line preview before section selection");
                choose40(dialog);
                check(tree->topLevelItem(0)->childCount()==4&&tree->topLevelItem(1)->childCount()==4&&rows->rowCount()==4,"Network mismatch");
                const auto full_preview=view->transient_edges().size();
                member_check(dialog,0,Qt::Checked,true);
                check(rows->item(0,7)->text()==settings.qt_translations.value("Suppressed")&&
                    view->transient_edges().size()<full_preview,"Suppressed wire remained in overview");
                check(rows->item(0,0)->foreground().color()==QColor(125,125,125),"Suppressed member lost its tree colour");
                if(std::string_view(language)=="cs")
                    check(dialog->grab().save(QString::fromStdWString((directory/"cs-suppressed.png").wstring())),"Suppressed frame capture failed");
                check_branch(dialog,0,Qt::Unchecked,true);
                member_check(dialog,0,Qt::Checked,false);
                check(view->transient_edges().size()==full_preview,"Restored wire missing");
                auto* plan=dialog->findChild<QWidget*>("framePlan");
                auto* section=dialog->findChild<QComboBox*>("frameSection");
                auto* fields=dialog->findChild<QTableWidget*>("frameEditorRows");
                auto* whole=dialog->findChild<QComboBox*>("frameAllSection");
                auto* all=dialog->findChild<QPushButton*>("frameAssignAll");
                auto* back=dialog->findChild<QPushButton*>("frameBack");
                auto* detail=dialog->findChild<QWidget*>("frameDetail");
                check(plan&&section&&fields&&whole&&whole->count()>1&&all&&back&&detail,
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
                plan_click({0,-150*scale(40)});
                check(modes->count()==2&&modes->currentIndex()==1&&!rows->isVisible()&&fields->rowCount()==1&&
                    fields->item(0,0)->text()=="02"&&section->isVisible(),"Network number missed its profile editor");
                check(detail->isVisible()&&back->isVisible()&&!all->isVisible(),"Individual editor still offers global tools");
                check(view->transient_edges().size()==12,"Missing member wire after number click");
                auto* active_box=fields->cellWidget(0,9)?fields->cellWidget(0,9)->findChild<QCheckBox*>():nullptr;
                check(active_box&&active_box->isVisible()&&active_box->isChecked()&&
                    fields->horizontalHeaderItem(9)->text()==window.tr("Aktivní")&&fields->horizontalHeader()->visualIndex(9)==1,
                    "Individual member missing activity");
                active_box->click();flush();check_branch(dialog,1,Qt::Unchecked,true);
                check(modes->currentIndex()==1&&active_box->isChecked()&&fields->item(0,0)->text()=="02",
                    "Member activity lost the selected profile");
                auto* height=qobject_cast<QDoubleSpinBox*>(fields->cellWidget(0,7));
                check(height&&fields->horizontalHeaderItem(7)->text()==settings.qt_translations.value("Height offset")&&
                    height->toolTip()==settings.qt_translations.value("Move the entire profile along the sketch normal"),
                    "Missing localized profile height");
                for(double dz:{20.,-12.5,0.}){
                    height->setValue(dz);flush();
                    for(const auto& edge:view->transient_edges())for(const auto& pt:edge.points)
                        check(std::abs(std::abs(pt.z-dz)-20.)<1.e-7&&std::abs(pt.y-300.)<=20.000001,
                            "Incorrect live height or selected position");
                }
                snapshot("-profile");
                const int start=section->currentIndex();
                const auto other=rows->item(0,1)->text();
                section->setCurrentIndex((start+1)%section->count());flush();
                const auto changed=section->currentText();
                check(fields->item(0,1)->text()==changed,"Wrong profile updated");
                back->click();flush();
                check(view->transient_edges().size()==48,"Overview did not restore all four section wires");
                std::set<std::string> seen_wires;
                for(const auto& edge:view->transient_edges())seen_wires.insert(edge.reference.owner_id);
                check(seen_wires.size()==4&&view->extent_manipulators().empty(),"Duplicate preview or stray elevation grip");
                check(rows->item(0,1)->text()==other&&rows->item(1,1)->text()==changed,"Wrong network row updated");
                rows->cellClicked(1,1);flush();section->setCurrentIndex(start);flush();
                plan_click({200*scale(40),0});
                check(fields->item(0,0)->text()=="04"&&tree->currentItem()==tree->topLevelItem(0)->child(3),"Solved profile missed");
                plan_click({-200*scale(40),-150*scale(40)});
                check(!section->isVisible()&&fields->isVisible()&&fields->rowCount()==2&&
                    fields->item(0,0)->text()=="02"&&fields->item(1,0)->text()=="03"&&
                    tree->currentItem()->parent()==tree->topLevelItem(1),"Node selection lost");
                auto* node_cell=fields->cellWidget(0,9);
                auto* node_check=node_cell?node_cell->findChild<QCheckBox*>():nullptr;
                check(node_check&&node_check->isChecked(),"Missing joint member activity");
                node_check->click();flush();
                check(modes->currentIndex()==0,"Suppressed member left a stale joint open");
                member_check(dialog,1,Qt::Unchecked,true);
                plan_click({-200*scale(40),-150*scale(40)});
                check(fields->isVisible()&&fields->rowCount()==2,"Restored joint unavailable");
                const auto box=[&](int row,int col){return qobject_cast<QComboBox*>(fields->cellWidget(row,col));};
                auto* side_a=qobject_cast<QDoubleSpinBox*>(fields->cellWidget(0,6));
                auto* side_b=qobject_cast<QDoubleSpinBox*>(fields->cellWidget(1,6));
                check(side_a&&side_b&&box(0,5)&&box(1,5)&&qobject_cast<QDoubleSpinBox*>(fields->cellWidget(0,3))&&
                    box(0,5)->itemText(1)==settings.qt_translations.value("Extend to outer face")&&
                    fields->horizontalHeaderItem(7)->text()==settings.qt_translations.value("Axial offset"),"Missing localized node fields");
                auto* raise=qobject_cast<QDoubleSpinBox*>(fields->cellWidget(1,8));
                const auto check_joint=[&](int row,double z){
                    const auto& grips=view->extent_manipulators();
                    check(fields->currentRow()==row&&fields->item(row,0)->isSelected()&&
                        grips.size()==1&&grips.front().point_only&&
                        std::abs(grips.front().origin.z-(row?z:0.))<1.e-7&&
                        std::abs(grips.front().origin.x-(row?0.:200.))<1.e-7,"Wrong joint height grip");
                    const auto& wires=view->transient_edges();
                    check(wires.size()==24&&wires[0].reference.owner_id!=wires[12].reference.owner_id,
                        "Expected both profiles of the joint");
                    for(int i=0;i<24;++i)for(const auto& pt:wires[i].points)
                        check(std::abs(std::abs(pt.z-(i<12?0.:z))-20.)<1.e-7&&
                            (i<12?std::abs(pt.y-300.):std::abs(pt.x))<=20.000001,"Wrong joint profiles or height");
                };
                check(raise,"Missing joint height field");
                check_joint(0,0.);
                for(int row:{1,0}){
                    const auto p=fields->visualItemRect(fields->item(row,0)).center();
                    check(fields->viewport()->rect().contains(p),"Joint position outside the viewport");
                    for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
                        QMouseEvent event(type,p,fields->viewport()->mapToGlobal(p),Qt::LeftButton,
                            type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                        QApplication::sendEvent(fields->viewport(),&event);
                    }
                    flush();check_joint(row,0.);
                }
                raise->setValue(10.);check_joint(1,10.);
                raise->setValue(0.);
                side_a->setValue(.75);
                check(side_b->value()==0.,"First gap moved second profile");
                side_b->setValue(2.25);
                check(side_a->value()==.75,"Second gap moved first profile");
                snapshot("-node");
                side_a->setValue(0.);side_b->setValue(0.);
                box(0,5)->setCurrentIndex(1);
                check(box(1,5)->currentIndex()==2&&!side_a->isEnabled()&&side_b->isEnabled(),"Extend failed");
                side_b->setValue(2.);
                auto* offset=qobject_cast<QDoubleSpinBox*>(fields->cellWidget(0,7));
                offset->setValue(1.25);
                qobject_cast<QDoubleSpinBox*>(fields->cellWidget(0,3))->setValue(90.);
                check(fields->currentRow()==0&&qobject_cast<QDoubleSpinBox*>(fields->cellWidget(1,3))->value()==0.,"Wrong profile rotated");
                snapshot("-butt");
                box(1,5)->setCurrentIndex(1);
                check(box(0,5)->currentIndex()==2&&fields->currentRow()==1,"Cannot swap outer end");
                box(1,5)->setCurrentIndex(2);
                check(box(0,5)->currentIndex()==1&&side_b->value()==2.,"Trim did not restore partner");
                qobject_cast<QDoubleSpinBox*>(fields->cellWidget(0,3))->setValue(0.);offset->setValue(0.);side_b->setValue(0.);
                box(0,5)->setCurrentIndex(0);
                check(box(1,5)->currentIndex()==0&&side_a->isEnabled(),"Cannot restore mitre");
                plan_click({-90*scale(40),-150*scale(40)});
                auto correction=[&]{return qobject_cast<QDoubleSpinBox*>(fields->cellWidget(0,4));};
                check(fields->rowCount()==1&&fields->item(0,0)->text()=="02"&&correction(),"Member editor lost");
                snapshot("-member");
                correction()->setValue(3.125);
                back->click();flush();
                check(modes->currentIndex()==0&&whole->isVisible()&&!back->isVisible()&&!tree->currentItem(),
                    "Back did not clear the selection");
                whole->setCurrentIndex((start+1)%whole->count());all->click();flush();
                for(int i=0;i<4;++i)check(rows->item(i,1)->text()==whole->currentText(),"Global profile skipped a member");
                whole->setCurrentIndex(start);all->click();flush();
                plan_click({-90*scale(40),-150*scale(40)});
                check(correction()&&correction()->value()==3.125,"Global assignment lost an end correction");
                correction()->setValue(0.);
                plan_click({0,0});
                check(modes->currentIndex()==0&&all->isVisible(),"Empty space did not restore overview");
                dialog->findChild<QPushButton*>("frameFind")->click();
                dialog->findChild<QPushButton*>("frameUse")->click();
                check(rows->item(0,6)->text()==rows->item(1,6)->text()&&
                      rows->item(2,6)->text()==rows->item(3,6)->text()&&rows->item(0,6)->text()!=rows->item(3,6)->text(),"Pair assignment lost");
                snapshot("-pairs");
                tree->setCurrentItem(tree->topLevelItem(0)->child(1));flush();
                correction()->setValue(10.);
                back->click();flush();
                check(rows->item(1,7)->text()==settings.qt_translations.value("Mismatch"),"Changed leg still matched");
                rows->cellClicked(1,0);flush();
                auto* master=box(0,6);
                master->setCurrentIndex(0);master->activated(0);
                back->click();flush();
                check(rows->item(1,6)->text()!=rows->item(0,6)->text(),"Unpair failed");
                if(std::string_view(language)=="cs"){
                    auto* browse=dialog->findChild<QToolButton*>("frameBrowseAll");
                    check(browse&&!browse->icon().isNull(),"Missing global browser");
                    browse->click();flush();
                    auto* picker=window.findChild<QDialog*>("frameStockPicker");
                    check(picker&&!dialog->isEnabled(),"Missing stock selector");
                    picker->reject();flush();
                    check(dialog->isEnabled()&&whole->currentIndex()==start,"Cancel changed global section");
                    auto* open=qobject_cast<QToolButton*>(rows->cellWidget(2,9));
                    check(open&&!open->icon().isNull(),"Missing row browser");
                    open->click();flush();
                    picker=window.findChild<QDialog*>("frameStockPicker");
                    auto* files=picker?picker->findChild<QTreeWidget*>("fileManagerFiles"):nullptr;
                    check(files,"Engineering Tables unavailable");
                    for(int i=0;i<files->topLevelItemCount();++i){
                        auto* item=files->topLevelItem(i);
                        if(item->text(0).startsWith("SHS-")&&!item->text(0).contains("040x040x003")){
                            files->setCurrentItem(item);flush();break;
                        }
                    }
                    auto* ok=picker->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
                    check(ok->isEnabled(),"Engineering stock selection rejected");ok->click();flush();
                    check(dialog->isEnabled()&&rows->item(2,1)->text()!=other&&rows->item(0,1)->text()==other,
                        "Stock browser edited wrong profile");
                }
                dialog->reject();flush();
                check(owner->session.revision()==revision&&kernel::body_calculation_count.load()==calls,"Frame preview modified the document");
            }
            auto open_frame=[&](std::string id){
                window.show_frame_layout(id);flush();
                auto* dialog=window.findChild<QDialog*>("frameLayoutDialog");
                check(dialog,"Frame editor did not open");
                if(id.empty())choose40(dialog);
                return dialog;
            };
            auto save_frame=[&](QDialog* dialog){
                QPointer<QDialog> alive=dialog;
                dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                check(!alive||!alive->isVisible(),"Frame confirmation failed");
            };
            // Exercise a failed new frame, an altered retry and cancellation
            // before the ordinary assembly fixture is used by subsequent tests.
            const auto offset_first=[&](QDialog* editor,double value){
                auto* tree=editor->findChild<QTreeWidget*>("frameSources");
                tree->setCurrentItem(tree->topLevelItem(0)->child(0));flush();
                auto* values=editor->findChild<QTableWidget*>("frameEditorRows");
                auto* field=qobject_cast<QDoubleSpinBox*>(values->cellWidget(0,4));
                check(field,"Missing end offset");
                field->setValue(value);flush();
            };
            const auto first_failure=[&](QDialog* editor){
                const auto before=window.workspace_.open_assembly(assembly_doc.document_id)->session.revision();
                editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                check(window.workspace_.open_assembly(assembly_doc.document_id)->session.revision()==before&&editor->isVisible(),"First failure closed or committed");
            };
            const auto red_frame=[&]{
                for(QTreeWidgetItemIterator it(window.tree_);*it;++it)
                    if((*it)->data(0,Qt::UserRole+3)=="assembly-frame")
                        return (*it)->foreground(0).color()==QColor("#FF5E52");
                return false;
            };
            auto* staged=open_frame({});pick_both();offset_first(staged,-900.);
            first_failure(staged);offset_first(staged,-1000.);first_failure(staged);
            staged->reject();flush();
            check(owner->session.revision()==revision,"Cancel left failed state");
            staged=open_frame({});pick_both();offset_first(staged,-900.);first_failure(staged);
            const auto failed_calls=kernel::body_calculation_count.load();
            save_frame(staged);
            FrameSession trial{window.workspace_,assembly_doc.document_id};
            check(trial.document().frames.size()==1&&trial.document().components.empty()&&red_frame()&&
                trial.document().frames.front().unresolved&&kernel::body_calculation_count.load()==failed_calls,
                "Failed retry created material, recalculated or lost its error");
            const auto unresolved=trial.document().frames.front();
            trial.document().save(directory/"unresolved.asmz");
            check(assembly::AssemblyDocument::load(directory/"unresolved.asmz").frames.front()==unresolved&&
                trial.undo()&&trial.document().frames.empty()&&trial.redo()&&trial.document().frames.front()==unresolved,
                "Unresolved save, Undo or Redo failed");
            {
                auto retry=window.workspace_;
                const auto before=trial.revision();
                bool failed=false;
                try{regenerate_with_frames(retry,window.kernel_,assembly_doc.document_id,{},window.application_settings_.file_manager);}
                catch(const std::runtime_error&){failed=true;}
                auto& retained=retry.open_assembly(assembly_doc.document_id)->session;
                check(failed&&retained.revision()==before&&retained.document().components.empty()&&
                    retained.document().frames.front()==unresolved,"Regeneration lost a failed draft");
                // Model a repaired upstream length without changing any frame parameter.
                auto longer=retained.document();
                auto& layout=longer.sketches.front();
                for(auto& p:layout.points)if(p.x>399.)p.x=2400.;
                for(auto& p:longer.sketches.back().points)if(p.x>399.)p.x=2400.;
                retained.commit(std::move(longer));
                regenerate_with_frames(retry,window.kernel_,assembly_doc.document_id,{},window.application_settings_.file_manager);
                auto& recovered=retry.open_assembly(assembly_doc.document_id)->session;
                check(recovered.document().components.size()==4&&!recovered.document().frames.front().unresolved&&
                    recovered.undo()&&recovered.document().frames.front()==unresolved&&
                    recovered.redo()&&!recovered.document().frames.front().unresolved,"Upstream repair did not recover frame");
            }
            staged=open_frame(unresolved.id);offset_first(staged,0.);save_frame(staged);
            check(!red_frame()&&trial.document().components.size()==4&&!trial.document().frames.front().unresolved,
                "Repair of empty frame failed");
            const auto previous=trial.document().frames.front();
            const auto first_file=trial.document().components.front().source_path;
            {
                const auto& id=previous.positions.front().occurrence;
                tree_suppression(id,true);
                const auto cut=trial.document().frames.front();
                check(cut.positions.front()==previous.positions.front()&&cut.positions[1]==previous.positions[1]&&
                    cut.positions[2].slope!=previous.positions[2].slope&&cut.positions[3].slope!=previous.positions[3].slope&&
                    trial.document().find_occurrence(id)->source_path==first_file,"Tree suppression left stale corner cuts");
                auto* editor=open_frame(previous.id);
                member_check(editor,0,Qt::Unchecked,false);editor->reject();flush();
                tree_suppression(id,false);
                check(trial.document().frames.front().positions[2].slope==previous.positions[2].slope&&
                    trial.document().frames.front().positions[3].slope==previous.positions[3].slope,"Restore missed adjacent mitres");
                check(trial.undo()&&trial.document().frames.front()==cut&&trial.document().find_occurrence(id)->suppressed&&
                      trial.undo()&&trial.document().frames.front()==previous&&!trial.document().find_occurrence(id)->suppressed,
                      "Suppression and joints must undo together");
                window.refresh_tabs();window.refresh_scene();flush();
            }
            staged=open_frame(unresolved.id);offset_first(staged,-900.);first_failure(staged);save_frame(staged);
            check(red_frame()&&trial.document().components.front().source_path==first_file&&trial.document().components.size()==4,
                "Failed edit lost previous material");
            staged=open_frame(unresolved.id);offset_first(staged,0.);save_frame(staged);
            check(!red_frame()&&trial.document().frames.front().positions.front().occurrence==previous.positions.front().occurrence,
                "Edit repair lost position");
            for(int step=0;step<4;++step)check(trial.undo(),"Frame edit must be a single transaction");
            check(trial.document().frames.empty()&&trial.document().components.empty(),"Failed frame residue");
            window.refresh_scene();flush();clicks.clear();
            std::cout<<"Unresolved frame: change, Cancel, retry, red Tree, retained Parts, repair and Undo passed"<<std::endl;
            window.show_frame_layout({});flush();
            auto* dialog=window.findChild<QDialog*>("frameLayoutDialog");
            check(dialog,"Missing new frame");
            choose40(dialog);
            pick_both();
            dialog->findChild<QPushButton*>("frameFind")->click();
            dialog->findChild<QPushButton*>("frameUse")->click();
            save_frame(dialog);
            FrameSession session{window.workspace_,assembly_doc.document_id};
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
                    const auto id=(*it)->data(0,Qt::UserRole).toString().toStdString();
                    auto position=std::ranges::find(frame.positions,id,&assembly::FramePosition::occurrence);
                    check(position!=frame.positions.end(),"Unknown member");
                    if(grouped)check(parent->data(0,Qt::UserRole).toString().toStdString()==
                        (position->master.empty()?frame.id:position->master),"Copy lost its original");
                    else check(parent->data(0,Qt::UserRole+3)!="assembly-frame","Group survived dissolution");
                }
                check(groups==int(grouped)&&occurrences==4,"Lost or duplicate frame rows");
            };
            check_frame_tree(true);
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FRAME_FILES")) {
                const auto top=assembly_doc.document_id;
                const auto original=session.document().components.front();
                const auto part_id=original.source_document_id;
                const auto copy=frame.positions[1].occurrence;
                check(original.source_path.parent_path()==file.parent_path(),"Frame file in a subdirectory");
                session.document().save(file);
                const auto member_action=[&](const std::string& id,const QString& name){
                    auto* tree=window.tree_;
                    QTreeWidgetItem* row=nullptr;
                    for(QTreeWidgetItemIterator it(tree);*it;++it)
                        if((*it)->data(0,Qt::UserRole+3)=="part-occurrence"&&
                           (*it)->data(0,Qt::UserRole).toString().toStdString()==id){row=*it;break;}
                    check(row,"Missing grouped member");
                    for(auto* p=row->parent();p;p=p->parent())p->setExpanded(true);
                    tree->scrollToItem(row);const auto point=tree->visualItemRect(row).center();
                    bool chosen=false;
                    QTimer timer;timer.setInterval(10);
                    QObject::connect(&timer,&QTimer::timeout,[&]{
                        auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());
                        if(!menu||chosen)return;
                        for(auto* a:menu->actions())if(a->objectName()==name&&a->isEnabled()){
                            chosen=true;menu->setActiveAction(a);
                            QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                            QApplication::sendEvent(menu,&enter);return;
                        }
                        menu->close();
                    });
                    timer.start();tree->customContextMenuRequested(point);timer.stop();flush();
                    check(chosen,"Missing grouped member file action");
                };
                const auto entered=QString("PŘÍČKA-")+QString::fromStdString(part_id).left(16)+".prtz";
                const auto name=window.application_settings_.document_naming.normalize(entered);
                for(bool cancel:{true,false}){
                    member_action(copy,"renameComponentSourceAction");
                    auto* rename=window.findChild<QDialog*>("renameDocumentDialog");
                    check(rename&&rename->isVisible(),"No file rename for a shared frame member");
                    auto* field=rename->findChild<QLineEdit*>("renameDocumentName");
                    check(field&&field->text()==QString::fromStdWString(original.source_path.filename().wstring()),"Wrong source");
                    field->setText(entered);
                    rename->findChild<QDialogButtonBox*>()->button(cancel?QDialogButtonBox::Cancel:QDialogButtonBox::Ok)->click();
                    flush();
                    check(window.workspace_.displayed_document_id()==top&&std::filesystem::exists(original.source_path)==cancel,
                        "Rename changed context or failed to move the file");
                }
                const auto target=session.document().find_occurrence(copy)->source_path;
                const auto saved=assembly::AssemblyDocument::load(file);
                check(target.parent_path()==file.parent_path()&&QString::fromStdWString(target.filename().wstring())==name,
                    "Rename did not follow the configured naming rules");
                check(saved.find_occurrence(copy)->source_path==target&&saved.find_occurrence(original.occurrence_id)->source_path==target&&
                    document::PartDocument::load(target).document_id==part_id,"Renaming a shared member lost the disk link");
                int labels=0;
                for(QTreeWidgetItemIterator it(window.tree_);*it;++it)
                    if((*it)->data(0,Qt::UserRole+3)=="part-occurrence"&&(*it)->text(0).startsWith(name,Qt::CaseInsensitive))++labels;
                check(labels==2,"Tree did not refresh all names");
                window.dissolve_frame(frame.id);flush();
                check(session.document().frames.empty()&&session.document().find_occurrence(copy)->source_path==target&&
                    session.document().find_occurrence(original.occurrence_id)->source_document_id==part_id&&session.undo(),
                    "Dissolve copied or replaced a shared file");
                window.refresh_scene();flush();
                member_action(original.occurrence_id,"openComponentSourceAction");
                check(window.workspace_.displayed_document_id()==part_id&&window.workspace_.open_part(part_id)->path==target,
                    "Open from the frame Tree lost the renamed source");
                std::cout<<"Shared Part Tree Rename, Cancel, dissolve, Undo and Open passed\n";
                return 0;
            }
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FRAME_COPIES")) {
                auto current=[&]() -> auto& {return window.workspace_.open_assembly(assembly_doc.document_id)->session;};
                auto pick_row=[&](const std::string& id) {
                    // The click may clear and rebuild the Tree synchronously.
                    // Finish iteration before delivering any mouse event to Qt.
                    const auto locate=[&]() -> QPointF {
                        for(QTreeWidgetItemIterator it(window.tree_);*it;++it) {
                            auto* row=*it;
                            if(row->data(0,Qt::UserRole).toString().toStdString()!=id)continue;
                            window.tree_->scrollToItem(row);
                            return window.tree_->visualItemRect(row).center();
                        }
                        throw std::runtime_error("Source not in Tree");
                    };
                    const auto p=locate();
                    auto* viewport=window.tree_->viewport();
                    check(viewport->rect().contains(p.toPoint()),"Frame row is not visible");
                    for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                        QMouseEvent mouse(type,p,viewport->mapToGlobal(p),Qt::LeftButton,
                            type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                        QApplication::sendEvent(viewport,&mouse);
                    }
                    flush();
                };
                std::vector<std::string> copies;
                for(bool pattern:{false,true}) {
                    std::cout<<"Starting frame copy, pattern="<<pattern<<std::endl;
                    window.show_derived_copy_properties({},pattern);flush();
                    auto* editor=dynamic_cast<DerivedCopyDialog*>(window.properties_dialog_);
                    check(editor,"Missing copy editor");
                    editor->request_input(DerivedCopyDialog::first_source_field);flush();
                    pick_row(frame.id);
                    check(editor->derived_copy.source_ids==std::vector{frame.id},"Frame did not occupy one source row");
                    if(pattern)editor->findChild<QDoubleSpinBox*>("patternSpacing0")->setValue(800.);
                    else editor->findChild<QToolButton*>("copyReferencePresetYZ")->click();
                    flush();
                    auto* buttons=editor->findChild<QDialogButtonBox*>();
                    check(buttons&&buttons->button(QDialogButtonBox::Ok),"Missing copy confirmation");
                    buttons->button(QDialogButtonBox::Ok)->click();flush();
                    const auto& last=current().document().components.back();
                    check(last.derived_copy&&last.derived_copy->pattern.has_value()==pattern,"Cannot commit frame copy");
                    copies.push_back(last.occurrence_id);
                }
                auto verify=[&](std::size_t count,bool grouped) {
                    const auto& doc=current().document();
                    check(doc.frames.size()==std::size_t(grouped),"Unexpected frame state");
                    for(const auto& id:copies) {
                        const auto* result=doc.find_occurrence(id);
                        check(result&&result->derived_copy,"Lost frame copy");
                        const auto& copy=*result->derived_copy;
                        check(copy.source_ids.size()==count,"Wrong expanded source count");
                        check(doc.frame_copy_sources.contains(id)==grouped,"Wrong grouped state");
                        if(grouped)check(doc.frame_copy_sources.at(id)==std::vector{frame.id},"Lost group reference");
                        double volume=0;
                        for(std::size_t i=0;i<count;++i) {
                            if(grouped)check(copy.source_ids[i]==doc.frames.front().positions[i].occurrence,"Wrong source identity");
                            volume+=doc.find_occurrence(copy.source_ids[i])->calculated_source->volume;
                        }
                        if(copy.pattern)volume*=copy.pattern->count-1;
                        check(volume>0&&std::abs(result->calculated_source->volume-volume)<volume*1.e-7,"Wrong frame copy volume");
                    }
                    const auto path=directory/(grouped?"copied.asmz":"released.asmz");
                    doc.save(path);
                    const auto reloaded=assembly::AssemblyDocument::load(path);
                    check(reloaded.frame_copy_sources==doc.frame_copy_sources,"Lost frame binding on reopen");
                    for(const auto& id:copies)check(reloaded.find_occurrence(id)->derived_copy->source_ids==
                        doc.find_occurrence(id)->derived_copy->source_ids,"Lost member list on reopen");
                };
                verify(4,true);
                window.show_derived_copy_properties(copies.front(),false);flush();
                auto* edit=dynamic_cast<DerivedCopyDialog*>(window.properties_dialog_);
                check(edit&&edit->derived_copy.source_ids==std::vector{frame.id},"Edit lost group");
                edit->request_input(DerivedCopyDialog::first_source_field);flush();
                pick_row(frame.positions.front().occurrence);
                check(edit->derived_copy.source_ids==std::vector{frame.positions.front().occurrence},"Member selection failed");
                edit->reject();flush();
                verify(4,true);
                const auto initial=current().document().find_occurrence(copies.front())->calculated_source->volume;
                auto longer=current().document();
                for(auto& sketch:longer.sketches)for(auto& point:sketch.points)if(point.x>399.)point.x=520.;
                current().commit(std::move(longer));window.regenerate_active_document();flush();
                verify(4,true);
                check(current().document().find_occurrence(copies.front())->calculated_source->volume>initial,"Stale frame copy");
                auto extra=current().document();
                (void)extra.sketches.front().add_segment(0,600,520,600);
                current().commit(std::move(extra));window.refresh_scene();flush();
                auto* revised=open_frame(frame.id);
                save_frame(revised);verify(5,true);
                window.dissolve_frame(frame.id);flush();verify(5,false);
                check(current().undo(),"Cannot undo dissolution");verify(5,true);
                check(current().redo(),"Cannot redo dissolution");verify(5,false);
                std::cout<<"Whole Frame Mirror and Pattern, member edit, expansion, dissolve and reopen passed\n";
                return 0;
            }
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
            const auto delete_frame=[&](const std::string& id,QMessageBox::StandardButton answer,bool blocked=false){
                auto* tree=window.tree_;
                QTreeWidgetItem* row=nullptr;
                for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="assembly-frame"&&
                        (*it)->data(0,Qt::UserRole).toString().toStdString()==id){row=*it;break;}
                check(row,"Missing frame group for deletion");
                for(auto* parent=row->parent();parent;parent=parent->parent())parent->setExpanded(true);
                tree->setCurrentItem(row);tree->scrollToItem(row);flush();
                bool action_seen=false,confirmed=false,dissolve_icon=false;
                QString failure;
                QTimer drive;drive.setInterval(10);
                QElapsedTimer elapsed;
                QObject::connect(&drive,&QTimer::timeout,&window,[&]{
                    if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){
                        if(box->standardButtons().testFlag(QMessageBox::Yes)){
                            confirmed=box->defaultButton()==box->button(QMessageBox::No)&&
                                box->text()==window.tr("Delete this frame and its members from the assembly? The source sketches and part files will be kept.");
                            elapsed.start();box->button(answer)->click();
                        }else{failure=box->text();box->accept();}
                    }else if(auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());menu&&!action_seen){
                        for(auto* action:menu->actions())if(action->text()==window.tr("Dissolve frame"))
                            dissolve_icon=!action->icon().pixmap(24,24).isNull();
                        for(auto* action:menu->actions())if(action->objectName()=="deleteFrameAction"){
                            action_seen=action->text()==window.tr("Delete");menu->setActiveAction(action);
                            QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                            QApplication::sendEvent(menu,&enter);return;
                        }
                        menu->close();
                    }
                });
                drive.start();tree->customContextMenuRequested(tree->visualItemRect(row).center());flush();drive.stop();
                check(dissolve_icon,"Missing Dissolve frame menu icon");
                check(action_seen&&confirmed,"Missing frame delete action or safe default");
                if(blocked){
                    check(failure==window.tr("Komponentu používá závislý objekt nebo skica sestavy."),"Missing dependency warning");
                    return;
                }
                if(!failure.isEmpty())throw std::runtime_error(failure.toStdString());
                if(answer==QMessageBox::Yes)std::cout<<"Frame removal through Tree: "<<elapsed.elapsed()<<" ms\n";
            };
            const auto delete_revision=session.revision(),delete_calls=kernel::body_calculation_count.load();
            delete_frame(frame.id,QMessageBox::No);
            check(session.revision()==delete_revision&&kernel::body_calculation_count.load()==delete_calls,
                "Declining frame deletion changed the document");
            check_frame_tree(true);
            delete_frame(frame.id,QMessageBox::Yes);
            check(session.document().frames.empty()&&session.document().components.empty()&&
                session.document().sketches.size()==2&&std::filesystem::exists(file01),"Delete did not preserve source files and Sketches");
            for(QTreeWidgetItemIterator it(window.tree_);*it;++it)
                check((*it)->data(0,Qt::UserRole+3)!="assembly-frame"&&(*it)->data(0,Qt::UserRole+3)!="part-occurrence",
                    "Deleted frame remained in Tree");
            const auto deleted_path=directory/"deleted.asmz";
            session.document().save(deleted_path);
            const auto deleted=assembly::AssemblyDocument::load(deleted_path);
            check(deleted.frames.empty()&&deleted.components.empty()&&deleted.sketches.size()==2,"Deleted frame returned on reopen");
            check(session.undo()&&session.document().frames.front()==frame&&session.document().components.size()==4&&
                session.redo()&&session.document().frames.empty()&&session.document().components.empty()&&
                session.undo()&&session.document().frames.front()==frame,"Frame deletion did not use one Undo step");
            window.refresh_scene();flush();check_frame_tree(true);
            {
                const auto calls=kernel::body_calculation_count.load();
                auto* copy=open_frame(frame.id);
                copy->findChild<QTableWidget*>("framePositions")->cellClicked(1,0);flush();
                auto* choice=copy->findChild<QComboBox*>("frameCopyOrientation");
                check(choice&&choice->isEnabled()&&choice->currentIndex()==frame.positions[1].copy_orientation,"Missing copy orientation");
                const int turned=1+((choice->currentIndex()-1)^2);
                choice->setCurrentIndex(turned);choice->activated(turned);
                auto* fields=copy->findChild<QTableWidget*>("frameEditorRows");
                qobject_cast<QDoubleSpinBox*>(fields->cellWidget(0,4))->setValue(12.5);
                save_frame(copy);
                const auto& changed=session.document();
                const auto linked=changed.frames.front();
                check(linked.positions[1].corrections[0]==12.5&&linked.positions[1].copy_orientation==turned&&
                    changed.components[1].source_path==file01&&changed.components[0].placement!=changed.components[1].placement&&
                    kernel::body_calculation_count.load()==calls,"Copy overwrote a profile or recalculated its master");
                changed.save(directory/"turned.asmz");
                check(assembly::AssemblyDocument::load(directory/"turned.asmz").frames.front()==linked,"Copy changed on reopen");
                copy=open_frame(frame.id);
                copy->findChild<QTableWidget*>("framePositions")->cellClicked(1,0);flush();
                auto* master=copy->findChild<QComboBox*>("frameMaster");
                master->setCurrentIndex(0);master->activated(0);
                save_frame(copy);
                check(session.document().frames.front().positions[1].master.empty()&&
                    session.document().frames.front().positions[1].corrections[0]==12.5&&
                    session.document().components[1].source_path!=file01,"Unpair did not restore the authored position");
                check(session.undo()&&session.document().frames.front()==linked&&session.undo()&&
                    session.document().frames.front()==frame,"Lost copy on undo");
                window.refresh_scene();flush();
            }
            const auto before=session.revision(),count=kernel::body_calculation_count.load();
            save_frame(open_frame(frame.id));
            check(session.revision()==before&&kernel::body_calculation_count.load()==count,"Unchanged OK recalculated a frame");
            dialog=open_frame(frame.id);
            dialog->findChild<QTableWidget*>("framePositions")->cellClicked(1,0);flush();
            dialog->findChild<QDoubleSpinBox*>("frameHeight")->setValue(-12.5);
            save_frame(dialog);
            check(view->transient_edges().empty()&&view->extent_manipulators().empty(),"Closed editor retained its wire or grip");
            const auto shifted=session.document().frames.front();
            check(shifted.positions[1].height_offset_mm==-12.5&&shifted.positions[1].master==shifted.positions[0].occurrence&&
                session.document().components[1].placement.z==-12.5&&session.document().components[0].placement.z==0.&&
                session.document().components[1].source_path==file01&&kernel::body_calculation_count.load()==count,
                "Height changed Part geometry, pairing or another position");
            const auto raised_file=directory/"shifted.asmz";
            session.document().save(raised_file);
            check(assembly::AssemblyDocument::load(raised_file).frames.front()==shifted,"Height save/reopen failed");
            check(session.undo()&&session.document().frames.front()==frame&&session.redo()&&session.document().frames.front()==shifted&&
                session.undo(),"Height edit did not use one Undo step");
            window.refresh_scene();flush();
            dialog=open_frame(frame.id);
            dialog->findChild<QTabWidget*>("frameModes")->setCurrentIndex(1);
            dialog->findChild<QTreeWidget*>("frameSources")->setCurrentItem(
                dialog->findChild<QTreeWidget*>("frameSources")->topLevelItem(1)->child(0));
            dialog->findChild<QDoubleSpinBox*>("frameGapB")->setValue(1.);
            dialog->findChild<QDoubleSpinBox*>("frameGapA")->setValue(.5);
            dialog->findChild<QTabWidget*>("frameModes")->setCurrentIndex(0);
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
            source->setCurrentItem(source->topLevelItem(1)->child(0));flush();
            check(dialog->findChild<QDoubleSpinBox*>("frameGapA")->value()==.5&&
                dialog->findChild<QDoubleSpinBox*>("frameGapB")->value()==1.,"Reopened gap switched profiles");
            const auto edited_revision=session.revision();
            save_frame(dialog);
            check(session.revision()==edited_revision,"Asymmetric gap caused unchanged confirmation to rewrite frame");
            check(session.undo()&&session.document().frames.front()==frame,"Frame edit undo failed");
            check(session.redo()&&session.document().frames.front()==asymmetric&&session.undo(),"Frame edit redo failed");
            // The first corner joins positions 01 and 03. Retain the selected
            // long profile independently of the order of the Sketch list.
            dialog=open_frame(frame.id);
            source=dialog->findChild<QTreeWidget*>("frameSources");
            source->setCurrentItem(source->topLevelItem(1)->child(0));flush();
            auto* edit=dialog->findChild<QTableWidget*>("frameEditorRows");
            qobject_cast<QComboBox*>(edit->cellWidget(0,5))->setCurrentIndex(1);
            qobject_cast<QDoubleSpinBox*>(edit->cellWidget(1,6))->setValue(1.25);
            dialog->findChild<QPushButton*>("frameBack")->click();
            dialog->findChild<QPushButton*>("frameFind")->click();
            dialog->findChild<QPushButton*>("frameUse")->click();
            save_frame(dialog);
            const auto joined=session.document().frames.front();
            check(joined.positions[0].reach[0]==220.&&joined.positions[2].reach[0]==128.75,
                "Incorrect butt joint reaches");
            session.document().save(directory/"butt.asmz");
            check(assembly::AssemblyDocument::load(directory/"butt.asmz").frames.front()==joined,"Butt frame round trip failed");
            const auto joined_revision=session.revision(),joined_calls=kernel::body_calculation_count.load();
            dialog=open_frame(frame.id);
            source=dialog->findChild<QTreeWidget*>("frameSources");
            source->setCurrentItem(source->topLevelItem(1)->child(0));flush();
            edit=dialog->findChild<QTableWidget*>("frameEditorRows");
            check(qobject_cast<QComboBox*>(edit->cellWidget(0,5))->currentIndex()==1&&
                qobject_cast<QComboBox*>(edit->cellWidget(1,5))->currentIndex()==2&&
                qobject_cast<QDoubleSpinBox*>(edit->cellWidget(1,6))->value()==1.25,"Lost long profile");
            save_frame(dialog);
            check(session.revision()==joined_revision&&kernel::body_calculation_count.load()==joined_calls&&
                session.undo()&&session.document().frames.front()==frame&&session.redo()&&
                session.document().frames.front()==joined&&session.undo(),"Butt frame repeat or history failed");
            {
                auto vee=session.document();
                (void)vee.sketches[0].add_segment(200,0,120,120);
                (void)vee.sketches[0].add_segment(200,0,280,120);
                session.commit(std::move(vee));
                dialog=open_frame(frame.id);
                source=dialog->findChild<QTreeWidget*>("frameSources");
                auto* joints=source->topLevelItem(1);
                edit=dialog->findChild<QTableWidget*>("frameEditorRows");
                for(int i=0;i<joints->childCount();++i){
                    source->setCurrentItem(joints->child(i));flush();
                    if(edit->rowCount()==3)break;
                }
                std::vector<QDoubleSpinBox*> gaps;
                for(int row=0;row<edit->rowCount();++row){
                    auto* gap=qobject_cast<QDoubleSpinBox*>(edit->cellWidget(row,6));
                    if(!gap||!gap->isEnabled())continue;
                    auto* cut=qobject_cast<QComboBox*>(edit->cellWidget(row,5));
                    check(cut&&cut->currentIndex()==1,"V branch did not default to section trim");
                    gaps.push_back(gap);
                }
                check(edit->rowCount()==3&&gaps.size()==2,"Missing V branch clearances");
                gaps[0]->setValue(.75);
                check(gaps[1]->value()==.75,"V branch lost the shared clearance");
                dialog->reject();flush();
                check(session.undo()&&session.document().frames.front()==frame,"V preview changed the frame");
            }
            auto braced=session.document();
            (void)braced.sketches[0].add_segment(0,0,180,180);
            session.commit(std::move(braced));
            dialog=open_frame(frame.id);
            source=dialog->findChild<QTreeWidget*>("frameSources");
            source->setCurrentItem(source->topLevelItem(1)->child(0));flush();
            edit=dialog->findChild<QTableWidget*>("frameEditorRows");
            auto* brace_cut=qobject_cast<QComboBox*>(edit->cellWidget(2,5));
            check(edit->rowCount()==3&&brace_cut&&brace_cut->currentIndex()==1&&
                edit->item(2,0)->text()=="05","Missing third profile or default brace cut");
            qobject_cast<QDoubleSpinBox*>(edit->cellWidget(2,6))->setValue(.75);
            brace_cut->setCurrentIndex(0);
            check(qobject_cast<QDoubleSpinBox*>(edit->cellWidget(2,6))->value()==.75,"Standard cut lost brace gap");
            brace_cut->setCurrentIndex(1);
            qobject_cast<QDoubleSpinBox*>(edit->cellWidget(0,6))->setValue(.5);
            check(dialog->grab().save(QString::fromStdWString((directory/"corner-brace.png").wstring())),"Missing brace detail");
            dialog->findChild<QPushButton*>("frameBack")->click();
            dialog->findChild<QPushButton*>("frameFind")->click();
            dialog->findChild<QPushButton*>("frameUse")->click();
            save_frame(dialog);
            const auto tip=session.document().frames.front();
            check(tip.gaps.size()==2&&tip.positions.size()==5&&
                std::ranges::count(tip.positions[4].profile_gap_mm,.75)==1,"Brace changed frame supports or lost clearance");
            const auto tip_revision=session.revision(),tip_calls=kernel::body_calculation_count.load();
            dialog=open_frame(frame.id);
            source=dialog->findChild<QTreeWidget*>("frameSources");
            source->setCurrentItem(source->topLevelItem(1)->child(0));flush();
            edit=dialog->findChild<QTableWidget*>("frameEditorRows");
            check(qobject_cast<QDoubleSpinBox*>(edit->cellWidget(2,6))->value()==.75&&
                qobject_cast<QDoubleSpinBox*>(edit->cellWidget(0,6))->value()==.5,"Brace gap lost on reopen");
            save_frame(dialog);
            check(session.revision()==tip_revision&&kernel::body_calculation_count.load()==tip_calls&&
                session.undo()&&session.undo()&&session.document().frames.front()==frame,"Brace repeat or undo failed");
            window.dissolve_frame(frame.id);flush();
            check(session.document().frames.empty()&&session.document().components.size()==4,"Dissolve removed components");
            check_frame_tree(false);
            {
                const auto output=directory/"dissolved.asmz";
                session.document().save(output);
                const auto original=frame.positions[0].occurrence,copy=frame.positions[1].occurrence;
                auto dissolved=assembly::AssemblyDocument::load(output);
                check(dissolved.frame_copy_origins.at(copy)==original,"Dissolve lost copy origin");
                const auto top=dissolved.document_id;
                workspace::Workspace isolated;
                isolated.add_assembly(std::move(dissolved),output);isolated.activate(top);
                const auto activate=[&](const std::string& expected){
                    const auto opened=workspace::activate_component_source(isolated,top,assembly::InstancePath{{copy}});
                    check(opened.source_instance_path.occurrence_ids.back()==expected&&
                        isolated.active_occurrence_path()==assembly::InstancePath{{expected}}.encoded(),"Wrong frame edit occurrence");
                    check(workspace::deactivate_component_source(isolated),"Cannot exit shared Part");
                };
                activate(copy);
                auto definition=isolated.open_part(isolated.open_assembly(top)->session.document().find_occurrence(copy)->source_document_id)->session.document();
                auto& local=definition.history.front();
                check(!workspace::property_context(definition,local.id),"Local feature requested Assembly routing");
                document::ExternalPlacementSource external;
                external.context_assembly_id=top;
                external.dependent_instance_path=assembly::InstancePath{{original}}.encoded();
                local.placement.references.emplace_back().external_source=external;
                check(workspace::property_context(definition,local.id)==workspace::PropertyContext{top,external.dependent_instance_path},
                      "External feature missed its original occurrence");
                workspace::remove_component(isolated,window.kernel_,top,original);
                activate(copy);
                check(isolated.open_assembly(top)->session.undo(),"Cannot undo original removal");
                activate(copy);
                std::cout<<"Dissolve: shared occurrence editing, original deletion, fallback and Undo passed"<<std::endl;
            }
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
            std::string posts_id;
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
                if(skeleton){
                    auto points=sketcher::Sketch::create_default();points.plane_auto=false;
                    for(double x:{80.,300.})for(double y:{80.,300.})(void)points.add_point(x,y);
                    auto posts=document::PartDocument::create_feature_container(points.id);points.owner_container_id=posts.id;
                    posts.feature.result_type=document::ProfileResultType::Curves;posts.feature.sides[0].length=400.;
                    posts_id=posts.id;part.sketches.push_back(points);part.history.push_back(posts);
                    graph.insert({document::PartHistoryKind::Feature,posts.id});
                }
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
            tree->setCurrentItem(tree->topLevelItem(0)->child(0));flush();
            auto* plan_height=dialog->findChild<QDoubleSpinBox*>("frameHeight");
            check(plan_height,"Missing normal offset for Skeleton sketch");
            const auto draft_revision=layout->session.revision();
            check(view->extent_manipulators().size()==1,"Missing frame height point");
            const auto move_profile=[&](int dy,bool cancel,bool perspective=false){
                const auto before=plan_height->value();
                view->set_camera_frame({-765,220,before},{1,0,0},{0,0,1},
                    perspective?viewer::ProjectionMode::Perspective:viewer::ProjectionMode::Orthographic,
                    view->height()*.5,45.);flush();
                const auto& grip=view->extent_manipulators().front();
                check(grip.point_only&&grip.length==0.&&std::hypot(grip.origin.x-35,grip.origin.y-220,grip.origin.z-before)<1.e-6&&
                    std::abs(grip.direction.z-1.)<1.e-7,"Wrong Skeleton midpoint grip");
                const auto mm=perspective?view->world_length_for_pixels_at(grip.origin,1.):.5;
                const auto tolerance=perspective?.1:.01;
                const QPointF at(view->width()/2+2,view->height()/2+2);
                const auto mouse=[&](QEvent::Type type,int delta){
                    const QPointF p=at-QPointF(0,delta);
                    QMouseEvent event(type,p,view->mapToGlobal(p),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                        type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
                    QApplication::sendEvent(view,&event);
                };
                mouse(QEvent::MouseButtonPress,0);
                QElapsedTimer timer;timer.start();
                for(int step=1;step<=8;++step){
                    const int pixels=dy*step/8;
                    mouse(QEvent::MouseMove,pixels);
                    flush();
                    const auto value=before+pixels*mm;
                    check(std::abs(plan_height->value()-value)<tolerance&&view->transient_edges().size()==12&&
                        std::abs(view->extent_manipulators().front().origin.z-value)<tolerance,"Mouse did not move height and wire together");
                    for(const auto& e:view->transient_edges())for(const auto& p:e.points)
                        check(std::abs(std::abs(p.z-value)-20.)<tolerance,"Frame drag moved the wrong extent");
                }
                std::cout<<"Height drag, eight updates: "<<timer.elapsed()<<" ms\n";
                if(cancel){
                    QKeyEvent esc(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
                    QApplication::sendEvent(view,&esc);
                    mouse(QEvent::MouseMove,dy+5);
                }
                mouse(QEvent::MouseButtonRelease,dy);flush();
                check(!dialog->isHidden()&&std::abs(plan_height->value()-before-(cancel?0.:dy*mm))<tolerance&&
                    layout->session.revision()==draft_revision&&kernel::body_calculation_count.load()==preview_calls,
                    "Height gesture leaked into the document, calculated a solid or ignored Escape");
            };
            move_profile(48,false);
            move_profile(-16,false);
            move_profile(56,true);
            view->grab().save(QString::fromStdWString((directory/"height-drag.png").wstring()));
            move_profile(-24,true,true);
            plan_height->setValue(20.);flush();
            check(view->transient_edges().size()==12,"Missing Skeleton frame preview");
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
            // One explicit pick of a four-point extrusion supplies four
            // independent from-to members. Check the rotated Skeleton path.
            dialog=open_frame({});
            view->set_camera_frame({-45,-800,200},{0,1,0},{0,0,1},viewer::ProjectionMode::Orthographic,400.,45.);flush();
            clicks.clear();pick(posts_id);
            tree=dialog->findChild<QTreeWidget*>("frameSources");
            check(tree->topLevelItem(0)->childCount()==4&&tree->topLevelItem(1)->isHidden(),"Posts introduced joints");
            auto* positions=dialog->findChild<QTableWidget*>("framePositions");
            check(positions->rowCount()==4,"Post list missing");
            positions->cellClicked(1,1);flush();
            check(view->transient_edges().size()==12&&view->extent_manipulators().empty(),"Invalid post wire or grip");
            const auto wire_id=view->transient_edges().front().reference.owner_id;
            const auto post_wire=view->transient_edges();
            edit=dialog->findChild<QTableWidget*>("frameEditorRows");
            qobject_cast<QDoubleSpinBox*>(edit->cellWidget(0,4))->setValue(8.);
            qobject_cast<QDoubleSpinBox*>(edit->cellWidget(0,5))->setValue(-3.);
            dialog->findChild<QPushButton*>("frameBack")->click();flush();
            dialog->grab().save(QString::fromStdWString((directory/"posts.png").wstring()));
            save_frame(dialog);
            const auto posts=history.document().frames.back();
            check(posts.positions.size()==4&&posts.positions[1].occurrence==wire_id&&posts.positions[1].reach[0]==208.&&posts.positions[1].reach[1]==197.&&
                std::hypot(posts.positions[0].first.x+45,posts.positions[0].first.y-100,posts.positions[0].first.z)<1.e-7&&
                std::hypot(posts.positions[0].last.x+45,posts.positions[0].last.y-100,posts.positions[0].last.z-400)<1.e-7,
                "Wrong post length, origin or end corrections");
            for(const auto& edge:post_wire)for(const auto& pt:edge.points)
                check(std::abs(std::abs(pt.x-posts.positions[1].first.x)-20.)<1.e-7&&
                    std::abs(std::abs(pt.y-posts.positions[1].first.y)-20.)<1.e-7,
                    "Post preview ignored the Skeleton occurrence");
            const auto post_revision=history.revision();
            dialog=open_frame(posts.id);
            view->set_camera_frame({645,-830,800},{-8,10,-6},{0,0,1},viewer::ProjectionMode::Orthographic,850.,45.);flush();
            const auto prior_wire=view->grabFramebuffer();
            tree=dialog->findChild<QTreeWidget*>("frameSources");
            tree->setCurrentItem(tree->topLevelItem(0)->child(1));flush();
            const auto lit=view->grabFramebuffer();
            check(!lit.isNull()&&prior_wire!=lit&&view->transient_edges().size()==12&&
                view->transient_edges().front().reference.owner_id==posts.positions[1].occurrence,
                "Selected post did not change the main View");
            check(lit.save(QString::fromStdWString((directory/"selected-post.png").wstring())),"Cannot save selected post preview");
            save_frame(dialog);
            check(post_revision==history.revision()&&history.undo()&&history.redo()&&history.document().frames.back()==posts,
                "Post identity or history changed");
            auto dependent=history.document();
            dependent.add_dependency(assembly::AssemblyDocument::create_dependency(member.occurrence,
                posts.positions.front().occurrence,assembly::ComponentDependencyKind::ExternalSketchReference));
            history.commit(std::move(dependent));window.refresh_scene();flush();
            const auto blocked_revision=history.revision();
            delete_frame(posts.id,QMessageBox::Yes,true);
            check(history.revision()==blocked_revision&&history.document().frames.back()==posts&&
                history.document().components.size()==7,"Rejected frame removal changed the Assembly");
            check(history.undo(),"Cannot undo test dependency");window.refresh_scene();flush();
            delete_frame(posts.id,QMessageBox::Yes);
            check(history.document().frames.size()==1&&history.document().frames.front()==plan&&
                history.document().components.size()==3&&history.document().find_occurrence(member.occurrence)&&
                history.document().find_occurrence(fixture.components[0].occurrence_id)&&
                history.document().find_occurrence(fixture.components[1].occurrence_id),
                "Deleting posts removed another frame, the Skeleton or an unrelated component");
            check(history.undo()&&history.document().frames.back()==posts&&history.document().components.size()==7,
                "Missing posts after Undo");
            // An unsaved edit of an active Skeleton must leave its dependent
            // frames as published until the owning Assembly requests Regenerate.
            const auto& skeleton=fixture.components[1];
            const auto skeleton_path=assembly::InstancePath{{skeleton.occurrence_id}}.encoded();
            const auto current_layout=[&]() -> assembly::AssemblySession& {
                return window.workspace_.open_assembly(fixture.document_id)->session;
            };
            const auto old_file=current_layout().document().find_occurrence(member.occurrence)->source_path;
            check(window.activate_occurrence_for_test(skeleton_path),"Cannot activate Skeleton for frame edit");flush();
            auto* part_state=window.workspace_.open_part(skeleton.source_document_id);
            check(part_state,"Missing active Skeleton");
            auto changed_sketch=part_state->session.document();
            changed_sketch.sketches.front().points.back().x=520.;
            auto updated_body=window.kernel_.evaluate_history(changed_sketch.kernel_operations());
            part_state->session.commit(std::move(changed_sketch),std::move(updated_body));
            window.deactivate_active_occurrence_for_test();flush();
            check(window.workspace_.active_document_id()==fixture.document_id&&current_layout().document().frames.front()==plan&&
                current_layout().document().find_occurrence(member.occurrence)->source_path==old_file,
                "Activation prematurely rebuilt the frame");
            // If the second frame has a missing source the whole operation
            // must roll back, including temporary files for the first frame.
            {
                auto invalid=window.workspace_;
                auto& broken=invalid.open_assembly(fixture.document_id)->session;
                auto doc=broken.document();
                doc.frames.back().positions[0].segment="removed-source";
                broken.commit(std::move(doc));
                const auto before_failure=broken.revision();
                const auto output_files=[&]{
                    return QDir(QString::fromStdWString(directory.wstring())).entryList({"*.prtz","Frame-*"},QDir::Files|QDir::Dirs,QDir::Name);
                };
                const auto created=output_files();
                bool failed=false;
                try{regenerate_with_frames(invalid,window.kernel_,fixture.document_id,{},window.application_settings_.file_manager);}
                catch(const std::exception& e){failed=std::string_view(e.what()).starts_with("Missing sketch geometry.");}
                const auto& retained=invalid.open_assembly(fixture.document_id)->session;
                check(failed&&retained.revision()==before_failure&&retained.document().frames.front()==plan&&
                    output_files()==created,"Failed regeneration partially published a frame");
            }
            QElapsedTimer timer;timer.start();
            window.regenerate_active_document();flush();
            const auto regen_ms=timer.elapsed();
            const auto regenerated=current_layout().document().frames.front();
            const auto& updated=regenerated.positions.front();
            const auto* changed_part=current_layout().document().find_occurrence(member.occurrence);
            check(changed_part&&changed_part->source_path==old_file&&std::filesystem::exists(old_file)&&
                updated.occurrence==member.occurrence&&updated.section==member.section&&updated.height_offset_mm==20.&&
                std::abs(updated.last.y-540.)<1.e-7&&std::abs(updated.reach[0]-260.)<1.e-7&&
                std::abs(changed_part->placement.z-20.)<1.e-7&&current_layout().document().frames.back()==posts,
                "Explicit regeneration missed the unsaved Skeleton, position or height");
            const auto actual_file=changed_part->source_path;
            const auto actual_id=changed_part->source_document_id;
            const auto generated_part=window.workspace_.open_part(actual_id)->session.document();
            check(generated_part.history.at(0).feature.sides[0].length==260.&&generated_part.history.at(0).feature.sides[1].length==260.,
                "Regeneration only updated the preview");
            const auto refreshed=directory/"regenerated.asmz";
            current_layout().document().save(refreshed);
            const auto reloaded=assembly::AssemblyDocument::load(refreshed);
            check(reloaded.frames.front()==regenerated&&reloaded.frames.back()==posts&&
                std::abs(reloaded.find_occurrence(member.occurrence)->placement.z-20.)<1.e-7,"Regenerated frame lost on reopen");
            FrameSession linked{window.workspace_,fixture.document_id};
            check(linked.undo()&&current_layout().document().frames.front()==plan&&
                current_layout().document().find_occurrence(member.occurrence)->source_path==old_file&&
                linked.redo()&&current_layout().document().frames.front()==regenerated&&
                current_layout().document().find_occurrence(member.occurrence)->source_document_id==actual_id,
                "Frame regeneration Undo/Redo failed");
            const auto steady=current_layout().revision();
            timer.restart();window.regenerate_active_document();flush();
            check(current_layout().revision()==steady&&current_layout().document().frames.front()==regenerated&&
                current_layout().document().find_occurrence(member.occurrence)->source_path==actual_file,
                "Repeating Regenerate rewrote the frame");
            std::cout<<"Explicit frame regeneration "<<regen_ms<<" ms, unchanged "<<timer.elapsed()<<" ms\n";
            // Four explicitly picked Assembly Sketches on two parallel
            // vertical planes must also retain four independent identities.
            auto upright=assembly::AssemblyDocument::create_default();
            for(int i=0;i<4;++i){
                auto sk=sketcher::Sketch::create_default();
                auto container=document::PartDocument::create_sketch_container();
                sk.owner_container_id=container.id;
                sk.plane_auto=false;sk.plane=sketcher::SketchPlane::XZ;
                sk.plane_offset=i%2?200.:0.;sk.refresh_default_frame();
                const double x=150.*i-225.;
                // Local +Y on XZ points along world -Z.
                (void)sk.add_segment(x,0,x,-400);
                upright.sketches.push_back(sk);upright.sketch_containers.push_back(container);
                upright.history_order.push_back({assembly::AssemblyDocument::HistoryKind::Sketch,container.id});
            }
            const auto upright_file=directory/"four-sketches.asmz";
            upright.save(upright_file);
            check(window.open_document_path(QString::fromStdWString(upright_file.wstring())),"Missing upright example");flush();
            auto& uprights=window.workspace_.open_assembly(upright.document_id)->session;
            dialog=open_frame({});
            view->set_camera_frame({0,-800,200},{0,1,0},{0,0,1},viewer::ProjectionMode::Orthographic,550.,45.);flush();
            clicks.clear();
            const auto idle=kernel::body_calculation_count.load();
            refs=dialog->findChild<QTableWidget*>("frameSketchReferences");
            tree=dialog->findChild<QTreeWidget*>("frameSources");
            for(int i=0;i<4;++i){
                pick(upright.sketches[i].id);
                check(refs->rowCount()==i+2&&tree->topLevelItem(0)->childCount()==i+1&&tree->topLevelItem(1)->isHidden(),
                    "Independent pick lost a row or introduced a joint");
            }
            check(kernel::body_calculation_count.load()==idle,"Post preview calculated a solid");
            tree->setCurrentItem(tree->topLevelItem(0)->child(2));flush();
            auto* offset_xz=dialog->findChild<QDoubleSpinBox*>("frameHeight");
            check(offset_xz,"Missing vertical sketch height");
            offset_xz->setValue(-7.5);flush();
            save_frame(dialog);
            check(std::abs(uprights.document().components[2].placement.y+7.5)<1.e-7&&
                std::abs(uprights.document().components[2].placement.z-200.)<1.e-7,
                "Height ignored the XZ Sketch normal");
            const auto independent=uprights.document().frames.at(0);
            check(independent.positions.size()==4,"Lost independent posts");
            for(int i=0;i<4;++i){
                const auto& p=independent.positions.at(i);
                check(p.sketch==upright.sketches[i].id&&std::abs(p.first.x-(150.*i-225.))<1.e-7&&
                    std::abs(p.first.y-(i%2?200.:0.))<1.e-7&&std::abs(p.first.z)<1.e-7&&
                    std::hypot(p.last.x-p.first.x,p.last.y-p.first.y,p.last.z-400.)<1.e-7,"Wrong vertical Sketch frame");
            }
            uprights.document().save(upright_file);
            check(assembly::AssemblyDocument::load(upright_file).frames.at(0)==independent,"Post round trip failed");
            // The curved rail and both legs share a single Assembly Sketch.
            // Clicking its crown must select the arc even before choosing stock.
            auto arch=assembly::AssemblyDocument::create_default();
            auto bow=sketcher::Sketch::create_default();bow.plane_auto=false;
            auto arch_feature=document::PartDocument::create_sketch_container();
            bow.owner_container_id=arch_feature.id;
            // The Sketch stores clockwise input by swapping the two points
            // and retaining the positive sweep. Follow those authored IDs.
            const auto arc_id=bow.add_arc(0,0,-200,0,200,0,false,1.e-6,true);
            (void)bow.add_point(0,200); // An independent crown point must not split the rail.
            (void)bow.add_segment(-200,-240,-200,0);
            (void)bow.add_segment(200,0,200,-240);
            arch.sketches={bow};arch.sketch_containers={arch_feature};
            arch.history_order.push_back({assembly::AssemblyDocument::HistoryKind::Sketch,arch_feature.id});
            const auto arch_file=directory/"arch.asmz";
            arch.save(arch_file);
            check(window.open_document_path(QString::fromStdWString(arch_file.wstring())),"Cannot open arch");flush();
            auto arch_session=[&]() -> assembly::AssemblySession& {
                return window.workspace_.open_assembly(arch.document_id)->session;
            };
            window.show_frame_layout({});flush();
            dialog=window.findChild<QDialog*>("frameLayoutDialog");
            view->set_camera_frame({0,0,800},{0,0,-1},{0,1,0},viewer::ProjectionMode::Orthographic,640.,45.);flush();
            click({view->width()*.5,view->height()*(.5-200./640.)},Qt::LeftButton);
            tree=dialog->findChild<QTreeWidget*>("frameSources");
            check(tree->topLevelItem(0)->childCount()==3,"Cannot pick a circular frame source");
            auto* arc_row=tree->topLevelItem(0)->child(2);
            check(arc_row->text(0).startsWith(window.tr("Arc %1").arg("03")),"Missing arc label");
            tree->setCurrentItem(arc_row);flush();
            check(view->transient_edges().size()==1&&view->transient_edges().front().points.size()>2,
                "Empty-stock arc displayed a chord");
            choose40(dialog);
            tree->setCurrentItem(tree->topLevelItem(0)->child(2));flush();
            check(view->transient_edges().size()==12&&view->transient_edges().front().points.size()>2,
                "Selected arc missing its curved outline");
            dialog->findChild<QDoubleSpinBox*>("frameHeight")->setValue(12.5);
            dialog->findChild<QDoubleSpinBox*>("frameFirst")->setValue(-10.);
            dialog->findChild<QDoubleSpinBox*>("frameLast")->setValue(5.);
            flush();dialog->grab().save(QString::fromStdWString((directory/"cs-arch.png").wstring()));
            save_frame(dialog);
            const auto verify_arch=[&](double radius){
                const auto& doc=arch_session().document();
                const auto& f=doc.frames.at(0);const auto& beam=f.positions.at(2);
                check(f.positions.size()==3&&beam.segment==arc_id&&beam.height_offset_mm==12.5&&
                    beam.first_point==bow.arcs.front().start_point_id&&beam.last_point==bow.arcs.front().end_point_id&&
                    std::abs(beam.arc.sweep-std::acos(-1.))<1.e-9&&beam.arc.normal.z==1.,
                    "Lost the signed angle, source or elevation of the arch");
                const auto& rail=*doc.find_occurrence(beam.occurrence);
                check(std::hypot(rail.placement.x,rail.placement.y-radius,rail.placement.z-12.5)<1.e-6,
                    "Arc placement moved off its exact midpoint");
                std::vector<kernel::BodyResult> solid,leg;
                const auto bent=document::PartDocument::load(rail.source_path,&solid);
                (void)document::PartDocument::load(doc.components.front().source_path,&leg);
                const auto& op=bent.history.at(0).feature;
                for(int i:{0,1}){
                    const auto& side=op.sides[1-i];
                    check(side.operation==document::FeatureSideOperation::Revolution&&
                        std::abs(side.angle_degrees*std::acos(-1.)/180.*radius-beam.reach[i])<1.e-6,
                        "Wrong revolution side or length");
                }
                const auto expected=(radius*std::acos(-1.)-5.)*leg.back().volume/240.;
                const auto recalculated=window.kernel_.evaluate_history(bent.kernel_operations());
                check(std::abs(solid.back().volume-expected)<expected*1.e-6&&
                    std::abs(solid.back().volume-recalculated.back().volume)<1.e-4,"Wrong revolved stock volume");
                const auto& mesh=solid.back().mesh;
                double min_angle=10.,max_angle=-10.;
                for(auto j:mesh.triangles){
                    const auto& v=mesh.vertices.at(j);
                    const auto transverse=beam.quarter_turn?v.x:v.y;
                    const auto angle=std::atan2(v.z,radius-transverse);
                    min_angle=std::min(min_angle,angle);max_angle=std::max(max_angle,angle);
                }
                check(std::abs(min_angle*radius+beam.reach[0])<.001&&std::abs(max_angle*radius-beam.reach[1])<.001,
                    "Revolution reversed the axial corrections");
            };
            verify_arch(200.);
            const auto original_arch=arch_session().document().frames.at(0);
            arch_session().document().save(arch_file);
            check(assembly::AssemblyDocument::load(arch_file).frames.front()==original_arch&&arch_session().undo()&&
                arch_session().document().frames.empty()&&arch_session().redo(),"Arch round trip or Undo failed");
            const auto arch_unchanged=arch_session().revision(),arch_calls=kernel::body_calculation_count.load();
            save_frame(open_frame(original_arch.id));
            check(arch_session().revision()==arch_unchanged&&kernel::body_calculation_count.load()==arch_calls,"Unchanged arch recalculated");
            auto expanded=arch_session().document();
            auto& profile_sketch=expanded.sketches.at(0);
            for(auto& p:profile_sketch.points)p.x*=1.25;
            profile_sketch.arcs.at(0).radius=250.;
            arch_session().commit(std::move(expanded));
            window.regenerate_active_document();flush();
            const auto expanded_arch=arch_session().document().frames.at(0);
            FrameSession arch_history{window.workspace_,arch.document_id};
            const auto beam_id=original_arch.positions.at(2).occurrence;
            const auto rail_file=arch_session().document().find_occurrence(beam_id)->source_path;
            const auto rail_id=arch_session().document().find_occurrence(beam_id)->source_document_id;
            check(expanded_arch.positions.at(2).occurrence==beam_id&&
                arch_history.undo()&&arch_session().document().frames.front()==original_arch&&
                arch_session().document().find_occurrence(beam_id)->source_path==rail_file&&
                arch_session().document().find_occurrence(beam_id)->source_document_id==rail_id&&
                arch_history.redo()&&arch_session().document().frames.front()==expanded_arch,"Arch regeneration lost its identity");
            // The volume and revolution checks below read the actual saved
            // member. Until Assembly Save its file must contain the old arc.
            check(workspace::frame::source_stamp(rail_file)==original_arch.positions.at(2).source_stamp,
                "Regeneration overwrote the saved arch");
            auto job=workspace::prepare_document_save(window.workspace_,arch.document_id,arch_file);
            check(workspace::complete_document_save(window.workspace_,job.write())&&
                assembly::AssemblyDocument::load(arch_file).frames.front()==arch_session().document().frames.front(),
                "Saving the regenerated arch lost its member changes");
            verify_arch(250.);
            std::cout<<"Curved frame: circular pick, tangent legs, corrections, volume, save, regeneration and undo passed\n";
            std::cout<<"Frame preview, matching, corrections, persistence, changes, undo, dissolve and translations passed\n";
            return 0;
