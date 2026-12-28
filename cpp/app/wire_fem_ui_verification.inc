// End-to-end interaction with the actual toolbar, 3D picker and document history.
int WireFemWorkspace::verify(QApplication& app,AssemblyWorkspaceWindow&,const std::filesystem::path&){
    try{
        QTemporaryDir tmp;
        if(!tmp.isValid())throw std::runtime_error("Missing test directory");
        const auto directory=std::filesystem::path(tmp.path().toStdWString());
        QSettings cfg(tmp.filePath("config.ini"),QSettings::IniFormat);
        cfg.setValue("Application/Language",qEnvironmentVariable("ZIMA_WIRE_LANG","cs"));
        cfg.setValue("Application/Theme","dark");
        cfg.sync();
        AssemblyWorkspaceWindow w(tmp.path(),tmp.path());
        const auto check=[](bool pass,const char* why){if(!pass)throw std::runtime_error(why);};
        auto flush=[&]{app.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);app.processEvents();};
        auto* view=w.viewer_;
        auto action=[&](const char* id){
            auto* a=w.findChild<QAction*>(id);
            if(!a||!a->isEnabled())throw std::runtime_error(id);
            a->trigger();flush();
        };
        auto ok=[&]{
            auto* dlg=dynamic_cast<ui::PropertiesSubWindow*>(w.properties_dialog_);
            check(dlg&&dlg->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),"Inactive OK");
            dlg->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!w.properties_dialog_,"OK failed");
        };
        const auto capture=[&](const QString& name){
            const auto prefix=qEnvironmentVariable("ZIMA_WIRE_CAPTURE");
            if(!prefix.isEmpty())check(w.grab().save(prefix+name+".png"),"Failed to capture FEM");
        };
        auto pixelOf=[&](V p){
            const auto base=view->ray_at({0,0})->first;
            const auto component=[&](QPointF pixel){
                auto q=view->ray_at(pixel)->first;
                V d{q.x-base.x,q.y-base.y,q.z-base.z};
                return 100*((p.x-base.x)*d.x+(p.y-base.y)*d.y+(p.z-base.z)*d.z)/(d.x*d.x+d.y*d.y+d.z*d.z);
            };
            return QPointF(component({100,0}),component({0,100}));
        };
        auto click=[&](V p,bool twice=false){
            std::optional<QPointF> pos=pixelOf(p);
            if(qEnvironmentVariableIsSet("ZIMA_WIRE_CAPTURE")){
                std::cerr<<"pick "<<pos->x()<<","<<pos->y();
                for(auto& c:view->selection_candidates_at(*pos))std::cerr<<" "<<int(c.kind)<<":"<<c.owner_id<<"@"<<c.instance_path;
                std::cerr<<std::endl;
            }
            check(bool(pos)&&view->rect().contains(pos->toPoint()),"Pick outside the view");
            for(auto type:{QEvent::MouseMove,twice?QEvent::MouseButtonDblClick:QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
                QMouseEvent event(type,*pos,view->mapToGlobal(*pos),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                    (type==QEvent::MouseButtonPress||type==QEvent::MouseButtonDblClick)?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(view,&event);flush();
            }
        };
        auto mid=[](V a,V b){return V{(a.x+b.x)*.5,(a.y+b.y)*.5,(a.z+b.z)*.5};};
        const auto root=std::filesystem::path(QFileInfo(__FILE__).absolutePath().toStdWString())/"../..";
        auto p=document::PartDocument::load(root/"examples/fem/Warren-12m.prtz");
        auto bridge=p.sketch_trusses.at(1);
        p.sketch_trusses.clear();
        const auto file=directory/"Warren-12m.prtz";
        p.save(file);
        w.resize(1440,940);w.show();flush();
        auto launch=[&](const auto& file){
            check(w.open_document_path(QString::fromStdWString(file.wstring())),"Open wire model");
            flush();
            if(w.workspace_.open_part(w.workspace_.active_document_id()))w.activate_body({});
            w.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Fem);flush();
            view->set_camera_frame({6000,1000,25000},{0,0,-1},{0,1,0},viewer::ProjectionMode::Orthographic,16000,45);flush();
            if(const auto prefix=qEnvironmentVariable("ZIMA_WIRE_CAPTURE");!prefix.isEmpty()&&file.extension()==".prtz"){
                for(auto* id:{"createFemAction","wireFemCreateAction"}){
                    auto* button=w.tools_toolbar_->widgetForAction(w.findChild<QAction*>(id));
                    check(button&&button->isVisible()&&button->grab().save(prefix+id+".png"),"FEM commands missing from toolbar");
                }
            }
            action("wireFemCreateAction");
            check(w.wire_fem_!=nullptr,"Missing controller");
            return w.wire_fem_->state_;
        };
        auto studyRow=[&](unsigned study){
            auto* groups=model_tree_simulations(w.tree_);
            for(int i=0;groups&&i<groups->childCount();++i){
                auto* group=groups->child(i);
                const auto role=group->data(0,Qt::UserRole+3);
                if(role!="part-fem-group"&&role!="assembly-fem-group")continue;
                for(int j=0;j<group->childCount();++j){
                    auto* row=group->child(j);
                    if(row->data(0,Qt::UserRole+3)=="wire-fem"&&row->data(0,Qt::UserRole+4).toUInt()==study)return row;
                }
            }
            throw std::runtime_error("Missing study under FEM");
        };
        auto treeClick=[&](QTreeWidgetItem* item,bool twice=false){
            auto* tree=w.tree_;
            auto* pane=tree->viewport();
            tree->scrollToItem(item);flush();
            const auto pt=tree->visualItemRect(item).center();
            check(tree->itemAt(pt)==item,"Tree row outside viewport");
            for(auto type:{twice?QEvent::MouseButtonDblClick:QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
                QMouseEvent event(type,pt,pane->mapToGlobal(pt),Qt::LeftButton,
                    type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
                QApplication::sendEvent(pane,&event);flush();
            }
        };
        auto activateFromMenu=[&](unsigned study,bool alreadyActive=false){
            auto* row=studyRow(study);
            w.tree_->scrollToItem(row);flush();
            bool matched=false;
            QTimer::singleShot(0,&w,[&]{
                auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());
                if(!menu)for(auto* child:w.findChildren<QMenu*>())if(child->isVisible()){menu=child;break;}
                if(!menu)return;
                for(auto* a:menu->actions())if(a->objectName()=="activateFemStudyAction"){
                    matched=a->text()==(alreadyActive?tr("Aktivní"):tr("Aktivovat"));
                    menu->setActiveAction(a);
                    QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                    QApplication::sendEvent(menu,&enter);return;
                }
                menu->close();
            });
            w.tree_context_menu_(row,w.tree_->visualItemRect(row).center());flush();
            check(matched&&active(w)&&w.wire_fem_->state_->edit.study_id==study,"Study context activation");
            const auto actions=w.tools_toolbar_->actions();
            const auto index=actions.indexOf(w.selection_action_);
            check(index>=0&&index+1<actions.size()&&actions[index+1]->objectName()=="wireFemSetup"&&
                !actions[index+1]->icon().isNull(),"Study settings must follow selection");
        };
        auto reopen=[&]{
            auto* item=studyRow(1);
            treeClick(item);treeClick(item,true);
            check(active(w),"Double click study");
        };
        auto s=launch(file);
        const auto id=s->root;
        check(s->sources,"No source selector");
        const auto calls=kernel::body_calculation_count.load();
        const auto input=wire::sketches(w.workspace_,id,wire::occurrences(w.workspace_,id).at(0));
        auto line=input.at(0).lines.at(0);
        auto pick=mid(line.a,line.b);
        auto* items=s->sources->findChild<QTreeWidget*>("wireFemSketches");
        auto chooseReference=[&](int row){
            auto* t=s->sources->findChild<QTableWidget*>("wireFemSourceReferences");
            check(t&&t->rowCount()>row&&t->item(row,2),"Missing shared FEM reference");
            t->scrollToItem(t->item(row,2));flush();
            auto pt=t->visualItemRect(t->item(row,2)).center();
            for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
                QMouseEvent event(type,pt,t->viewport()->mapToGlobal(pt),Qt::LeftButton,
                    type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
                QApplication::sendEvent(t->viewport(),&event);flush();
            }
        };
        auto* item=items->topLevelItem(0);
        capture("sources");
        click(pick);
        check(item->checkState(0)==Qt::PartiallyChecked,"Part sketch click");capture("selected");
        chooseReference(0);click(pick);
        check(item->checkState(0)==Qt::PartiallyChecked,"Body field changed selected sketches");
        click(pick);check(item->checkState(0)==Qt::Unchecked,"Sketch toggle in body");
        item->child(0)->setCheckState(0,Qt::Checked);flush();
        check(item->checkState(0)==Qt::Checked,"All sketches in body");capture("body-references");
        s->sources->findChild<QCheckBox*>("wireFemRigid")->setChecked(true);
        ok();
        check(active(w)&&s->data.frame&&s->mesh.nodes.size()==13,"Create sketch-only 3D frame");
        check(studyRow(1)->parent()->data(0,Qt::UserRole+3)=="part-fem-group"&&
              w.tree_->topLevelItemCount()==1&&model_tree_groups(w.tree_)->childCount()>=4,"Lost Part tree");
        auto node=s->point(0);auto end=s->point(2);
        auto combo=[&](const char* name){
            auto* box=s->value?s->value->findChild<QComboBox*>(name):nullptr;
            check(box,"Missing support control");
            return box;
        };
        auto preset=[&]{return combo("wireSupportType");};
        auto axis=[&]{return combo("wireSlideAxis");};
        auto choose=[&](Support type){
            const auto i=preset()->findData(int(type));
            check(i>=0&&!preset()->itemIcon(i).pixmap(24,24).isNull(),"Missing support preset or icon");
            preset()->setCurrentIndex(i);flush();
        };
        auto lock=[&](int i){return s->value->findChild<QCheckBox*>(QString("wireFix%1").arg(i));};
        auto checkMask=[&](int mask){
            for(int i=0;i<6;++i){
                if(i<3||s->data.frame)check(lock(i)&&lock(i)->isChecked()==bool(mask&(1<<i)),"Restraint mask");
                else check(!lock(i),"Rotations offered for an axial truss");
            }
        };
        click(end);click(end,true);
        check(s->value&&s->value->tool==Tool::Joint&&combo("wireJointType")->currentIndex()==1,"Rigid node editor");
        combo("wireJointType")->setCurrentIndex(0);ok();
        check(hinged(s->data,2)&&!hinged(s->data,0),"Hinge changed another joint");
        w.undo_action_->trigger();flush();
        check(!hinged(s->data,2),"Hinge undo");
        action("wireFemSupport");
        check(!preset()->isEnabled()&&!axis()->isEnabled(),"Unbound support controls");
        click(end);
        check(s->value&&s->value->index==2,"Initial support pick");
        choose(Support::Clamped);checkMask(63);
        choose(Support::Pinned);checkMask(7);
        choose(Support::Roller);
        check(axis()->isEnabled()&&axis()->currentIndex()==0,"Default sliding axis");
        for(int i=0;i<3;++i){
            axis()->setCurrentIndex(i);flush();checkMask(7^(1<<i));
            check(std::ranges::count_if(view->mesh().edges,[](const auto& e){
                return e.reference.owner_id=="wire:condition:0:2"&&e.points.size()>8&&e.points.front()==e.points.back();
            })==4,"Missing roller preview");
        }
        choose(Support::Custom);checkMask(3);
        check(!axis()->isEnabled(),"Spurious sliding direction");
        lock(0)->click();checkMask(2);
        click(node);
        check(s->value&&s->value->index==0,"Replace node");
        checkMask(0);
        check(!any(s->data.joints[2].fixed),"Replacement committed previous draft");
        check(stop_pick(w),"Short middle click");
        click(end);
        check(s->value->index==0,"Stopped input must preserve its reference");
        lock(1)->click();ok();
        action("wireFemSupport");checkMask(2);
        check(preset()->currentData().toInt()==int(Support::Custom)&&!axis()->isEnabled(),"Uy alone is not a guided roller");
        const auto singleY=s->edit.generation;
        ok();
        check(s->edit.generation==singleY&&s->data.joints[0].fixed==std::array{false,true,false},"Changed Uy on reopen");
        action("wireFemSupport");
        choose(Support::Roller);
        lock(3)->click();checkMask(14);
        check(preset()->currentData().toInt()==int(Support::Custom)&&!axis()->isEnabled(),"Manual override");
        ok();
        action("wireFemSupport");checkMask(14);
        check(preset()->currentData().toInt()==int(Support::Custom),"Unrecognised mask was rewritten");
        choose(Support::Clamped);capture("clamped");ok();
        w.undo_action_->trigger();flush();
        check(s->data.joints[0].fixed==std::array{false,true,true}&&
              s->data.joints[0].rotation.fixed_rotation==std::array{true,false,false},"Undo support");
        w.redo_action_->trigger();flush();
        check(s->data.joints[0].fixed==std::array{true,true,true}&&
              s->data.joints[0].rotation.fixed_rotation==std::array{true,true,true},"Redo clamp");
        click(end);
        check(s->node==2,"Node preselection");
        action("wireFemForce");
        auto field=[&](int i){return s->value->findChild<QLineEdit*>(QString("wireValue%1").arg(i));};
        check(s->value&&s->value->index==2,"Lost preselection");
        field(1)->setText("-450");ok();
        const auto generation=s->edit.generation;
        action("wireFemMoment");
        field(2)->setText("12000");s->value->reject();flush();
        check(s->data.joints[2].rotation.moment_Nmm[2]==0&&s->edit.generation==generation,"Cancel changed a moment");
        action("wireFemMoment");field(2)->setText("12000");capture("moment");ok();
        check(s->data.joints[2].rotation.moment_Nmm[2]==12000,"Missing moment");
        w.undo_action_->trigger();flush();
        check(active(w)&&s->data.joints[2].rotation.moment_Nmm[2]==0,"Undo moment");
        w.redo_action_->trigger();flush();
        check(active(w)&&s->data.joints[2].rotation.moment_Nmm[2]==12000,"Redo moment");
        auto checkCondition=[&](Tool tool,int n){
            const auto id="wire:condition:"+std::to_string(int(tool))+":"+std::to_string(n);
            const auto generation=s->edit.generation;
            // The stroke at the anchor overlaps the node. Click an exposed part of the glyph.
            std::optional<V> pick;
            for(const auto& edge:view->mesh().edges){
                if(edge.reference.owner_id!=id)continue;
                for(std::size_t k=1;k<edge.points.size()&&!pick;++k){
                    check(edge.annotation.has_value(),"Missing symbolic condition anchor");
                    const auto& g=*edge.annotation;
                    const auto factor=view->world_length_for_pixels_at(g.contact,44.)/g.arrow_length;
                    const auto point=kernel::dimension_add(g.contact,kernel::dimension_scale(
                        kernel::dimension_sub(mid(edge.points[k-1],edge.points[k]),g.contact),factor));
                    const auto choices=view->selection_candidates_at(pixelOf(point));
                    if(!choices.empty()&&choices.front().owner_id==id)pick=point;
                }
            }
            check(bool(pick),"No individually selectable condition stroke");
            const auto p=*pick;
            click(p);
            auto* row=w.tree_->currentItem();
            check(row&&row->data(0,Qt::UserRole+6)==n&&row->data(0,Qt::UserRole+7)==int(tool)&&
                  !w.properties_dialog_,"Condition pick did not select the matching Tree row");
            click(p,true);
            check(s->value&&s->value->index==n&&s->value->tool==tool,"Condition double click");
            s->value->reject();flush();
            treeClick(row);
            check(view->confirmed_candidate()&&view->confirmed_candidate()->owner_id==id,"Tree to symbol");
            treeClick(row,true);
            check(s->value&&s->value->index==n&&s->value->tool==tool,"Tree double click");
            s->value->reject();flush();
            check(s->edit.generation==generation,"Selection changed inputs");
        };
        checkCondition(Tool::Support,0);
        checkCondition(Tool::Force,2);
        checkCondition(Tool::Moment,2);
        capture("tree");
        const auto& m=s->mesh.members.at(0);auto member=mid(s->point(m.a),s->point(m.b));
        action("wireFemSection");click(member);
        check(s->value&&s->value->index==0,"Member pick");
        field(1)->setText("200");
        const auto initialJ=field(5)->text();
        field(5)->setText("0");
        s->value->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(s->value&&s->data.sections[0].area_mm2!=200,"Invalid torsion constant committed");
        field(5)->setText(initialJ);capture("section");ok();
        check(s->data.sections.at(0).area_mm2==200,"Section edit");
        action("wireFemSolve");
        check(s->solved&&std::abs(s->solved->reaction_N[0][1]-450)<1e-4,"Frame equilibrium");
        capture("result");
        const auto rev=s->edit.generation;
        action("wireFemDeformation");
        check(s->deformed&&s->factor()>0&&s->edge(0).points.size()==25,"Frame centreline");
        capture("bent");
        click(s->edge(0).points.at(12));
        check(s->member==0&&w.state_->text().contains("MPa"),"Bent member inspection");
        action("wireFemDeformation");
        action("wireFemSection");click(member);ok();
        check(s->solved&&s->edit.generation==rev,"Unchanged OK invalidated results");
        check(calls==kernel::body_calculation_count.load(),"Solid calculation in wire mode");
        const auto library=QString::fromStdWString((root/"config/lib/02-ENGINEERING-TABLES/15-SEMI-FINISHED/11-I-SECTIONS/02-IPE/IPE-EN10365-120-L200.prtz").wstring());
        const auto pickSection=[&](int i){
            const auto bar=s->mesh.members.at(i);
            click(mid(s->point(bar.a),s->point(bar.b)));
        };
        auto& current=s;
        auto assignProfile=[&](bool rigid){
            const auto before=current->data;
            current->member=-1;
            action("wireFemAssign");pickSection(0);pickSection(1);
            check(current->profiles&&current->profiles->picked==std::set<int>{0,1},"Multiple section selection");
            pickSection(1);check(current->profiles->picked.size()==1,"Member deselection");pickSection(1);
            current->profiles->findChild<QPushButton*>("wireFemChooseProfile")->click();flush();
            auto* picker=dynamic_cast<ComponentFileDialog*>(w.properties_dialog_);
            check(picker&&picker->isVisible(),"Section browser");
            picker->reject();flush();
            check(current->profiles&&current->profiles->isVisible(),"Cancel browser");
            if(rigid)current->profiles->load(library);
            else{
                auto* from=current->profiles->findChild<QPushButton*>("wireChooseOccurrence");
                check(from,"Missing assembly profile selector");from->click();flush();
                auto* list=current->profiles->findChild<QComboBox*>("wireProfileOccurrences");
                check(list&&list->count()==4&&current->profiles->choosing(),"Missing component choices");
                list->setCurrentIndex(3);list->activated(3);flush();
                check(!current->profiles->choosing(),"Component profile not loaded");
            }
            flush();
            auto* angle=current->profiles->findChild<QLineEdit*>("wireFemProfileAngle");
            angle->setText("45");
            if(rigid)current->profiles->findChild<QLineEdit*>("wireFemProfileJ")->setText("17400");
            auto outlines=[&]{
                return std::ranges::count_if(view->mesh().edges,[](const auto& e){
                    return e.reference.owner_id.starts_with("wire:profile:")&&e.points.front()==e.points.back();
                });
            };
            check(outlines()==2&&current->data==before,"Section preview");
            capture(rigid?"profiles":"assembly-profiles");
            if(qEnvironmentVariableIsSet("ZIMA_WIRE_CAPTURE"))std::cerr<<"Assign start "<<rigid<<" generation "<<current->edit.generation<<" live "<<wire::prepare(w.workspace_,current->root).generation<<std::endl;
            ok();
            if(qEnvironmentVariableIsSet("ZIMA_WIRE_CAPTURE"))std::cerr<<"Assign committed"<<std::endl;
            const auto after=current->data;
            check(after.joints==before.joints&&after.profiles.size()==1&&after.sections[0].profile==1&&
                  after.sections[1].profile_deg==45&&after.sections[2]==before.sections[2],"Section assignment");
            action("wireFemShowProfiles");check(outlines()==0,"Hidden profiles");
            action("wireFemShowProfiles");check(outlines()==2,"Visible profiles");
            w.undo_action_->trigger();flush();check(current->data==before,"Undo section");
            w.redo_action_->trigger();flush();check(current->data==after,"Redo section");
            const auto& bar=current->mesh.members.front();
            const auto center=mid(current->point(bar.a),current->point(bar.b));
            click(center);click(center,true);
            check(current->profiles&&current->profiles->picked==std::set<int>{0},"Bulk selection leaked into member edit");
            current->profiles->findChild<QLineEdit*>("wireFemProfileAngle")->setText("90");
            current->profiles->reject();flush();check(current->data==after,"Cancel rotation");
            action("wireFemAssign");current->profiles->findChild<QLineEdit*>("wireFemProfileAngle")->setText("90");ok();
            check(current->data.sections[0].profile_deg==90&&current->data.sections[1].profile_deg==45&&
                  current->data.profiles.size()==1,"Separate rotation");
        };
        assignProfile(true);
        auto stored=directory/"WireSaved.prtz";
        w.workspace_.open_part(id)->session.document().save(stored);
        check(document::PartDocument::load(stored).sketch_trusses.at(1)==s->data,"Part readback");
        const auto first=s->data;
        action("wireFemNew");
        auto second=w.wire_fem_->state_;
        check(second->sources&&second->edit.study_id==2,"Create independent study");
        view->set_camera_frame({6000,1000,25000},{0,0,-1},{0,1,0},viewer::ProjectionMode::Orthographic,16000,45);flush();
        click(pick);ok();
        check(!second->data.frame&&studyRow(1)!=studyRow(2),"Two separate studies");
        click(second->point(0));click(second->point(0),true);
        check(second->value&&second->value->tool==Tool::Joint,"Hinged joint editor");
        auto* types=second->value->findChild<QComboBox*>("wireJointType");
        check(types&&types->currentIndex()==0,"Default joint must be hinged");
        types->setCurrentIndex(1);ok();
        check(second->data.frame&&!hinged(second->data,0)&&hinged(second->data,1)&&
              wire::prepare(w.workspace_,id,1).initial==first,"Joint update changed another study");
        capture("pair");
        const auto revision=second->edit.generation;
        activateFromMenu(2,true);
        check(w.wire_fem_->state_==second,"Current study was replaced");
        activateFromMenu(1);
        check(w.wire_fem_->state_->data==first,"Context menu selected wrong study");
        action("wireFemExit");activateFromMenu(2);
        check(w.wire_fem_->state_->edit.generation==revision&&w.wire_fem_->state_->data==second->data,
              "Context activation modified study");
        reopen();
        check(w.wire_fem_->state_->data==first,"Wrong study activated");
        action("wireFemExit");check(!active(w),"Exit wire mode");
        reopen();
        check(active(w)&&w.wire_fem_->state_->data==s->data,"Reopen saved study");
        check(!w.findChild<QAction*>("wireFemTable"),"Obsolete bulk editor");
        s=w.wire_fem_->state_;
        check(!s->solved,"Unexpected persisted result");
        action("wireFemSetup");
        check(s->sources&&s->sources->findChild<QCheckBox*>("wireFemRigid")->isChecked(),"Saved frame missing");
        s->sources->findChild<QCheckBox*>("wireFemRigid")->click();
        s->sources->reject();flush();
        check(active(w)&&s->data.joints[2].rotation.moment_Nmm[2]==12000,"Cancelled mode change");
        action("wireFemExit");
        check(wire::commit(w.workspace_,wire::prepare(w.workspace_,id),bridge),"Example setup");
        reopen();action("wireFemSolve");
        s=w.wire_fem_->state_;
        check(s->solved&&std::abs(s->solved->reaction_N[0][1]-25000.)<1e-4,"Warren bridge equilibrium");
        action("wireFemModes");
        check(s->mode_player&&s->modes&&!s->data.frame&&s->modes->modes.size()==6&&
              s->modes->modes.front().rotation.empty(),"Warren bridge modes");
        capture("truss-mode");
        s->mode_player->reject();flush();
        const auto& edges=view->mesh().edges;
        check(std::ranges::count_if(edges,[](const auto& e){
            return e.reference.semantic_key=="fem:region:wire:solved"&&e.color.empty();})==23,"Member colours");
        const auto& marks=view->mesh().constraint_markers;
        check(std::ranges::count_if(marks,[](const auto& m){return m.reference.semantic_key=="fem:wire-sign";})==23,"Missing signs");
        capture("bridge");
        const auto example=s->edit.generation;
        const auto before=kernel::body_calculation_count.load();
        const auto memberPick=[&](int i){
            const auto e=s->edge(i);
            click(e.points.size()>2?e.points[e.points.size()/2]:mid(e.points.front(),e.points.back()));
            check(s->member==i,"Wrong member inspection");
        };
        int inspected=0;
        for(int i=0;i<int(s->mesh.members.size());++i){
            const auto& e=s->mesh.members[i];
            if(e.a&&e.b)continue;
            const auto a=s->point(e.a),b=s->point(e.b);
            const bool tension=a.y==b.y;
            const auto sign=tension?"+":"−";
            const auto force=tension?12500.:-12500.*std::sqrt(5.);
            const auto area=tension?2400.:1800.;
            const auto it=std::ranges::find_if(marks,[&](const auto& mark){
                return mark.reference.owner_id=="wire:sign:"+std::to_string(i);
            });
            check(it!=marks.end()&&it->label==sign&&it->position==mid(a,b),"Incorrect end member sign");
            memberPick(i);
            check(w.state_->text().contains(tension?tr("Tension"):tr("Compression"))&&
                  w.state_->text().contains(signed_value(force/1000.)+" kN")&&
                  w.state_->text().contains(signed_value(force/area)+" MPa"),"Axial force or stress");
            capture(tension?"tension":"compression");++inspected;
        }
        check(inspected==2,"Missing end members");
        const auto verifyStress=[&]{
            double peak=0;
            for(std::size_t i=0;i<s->data.sections.size();++i)
                peak=std::max(peak,std::abs(s->solved->axial_N.at(i)/s->data.sections[i].area_mm2));
            check(peak>0&&s->stress_colors&&s->stress_ink.size()==s->data.sections.size()&&
                  std::abs(s->peak_axial_MPa-peak)<1e-10,"Incorrect stress scale");
            std::size_t i=0;
            for(const auto& e:view->mesh().edges)if(e.reference.semantic_key=="fem:region:wire:solved"){
                const auto stress=std::abs(s->solved->axial_N.at(i)/s->data.sections.at(i).area_mm2);
                check(e.color==viewer::scalar_field_color(stress/peak).name().toStdString(),"Member stress colour");
                ++i;
            }
            check(i==s->data.sections.size()&&std::ranges::count_if(view->mesh().constraint_markers,
                [](const auto& m){return m.reference.semantic_key=="fem:wire-sign";})==int(i),"Lost stress signs");
            const auto image=view->grabFramebuffer();
            const int panel=std::max(200,QFontMetrics(view->font()).horizontalAdvance(tr("Axial stress |N/A| [MPa]"))+24);
            const double scale=double(image.width())/view->width();
            const int x=int((view->width()-panel+6)*scale);
            const auto high=image.pixelColor(x,int(97*scale)),low=image.pixelColor(x,int(267*scale));
            check(high.red()>180&&high.green()<110&&low.blue()>150&&low.red()<70,"Stress legend colours");
        };
        action("wireFemStress");verifyStress();capture("stress");
        action("wireFemStress");check(!s->stress_colors&&s->edge(0).color.empty(),"Cannot hide stress");
        action("wireFemStress");
        action("wireFemDeformation");
        const auto factor=s->factor();
        check(factor>0&&s->original,"Undeformed reference missing");
        const auto def=s->displayed(1);
        check(std::abs(def.y-s->point(1).y-s->solved->displacement_mm[1][1]*factor)<1e-8,"Incorrect displacement display");
        check(s->displayed(0)==s->point(0),"Support moved");
        check(std::ranges::count_if(view->mesh().edges,[](const auto& e){
            return e.reference.semantic_key=="fem:region:wire:original";})==23,"Missing comparison");
        verifyStress();capture("deformed");
        memberPick(0);click(def);
        check(s->node==1&&w.state_->text().contains(vector_text(s->solved->displacement_mm[1])),"Pick deformed node");
        action("wireFemOriginal");
        check(!s->original&&std::ranges::none_of(view->mesh().edges,[](const auto& e){
            return e.reference.semantic_key=="fem:region:wire:original";}),"Original not hidden");
        action("wireFemOriginal");
        const auto result_actions=w.tools_toolbar_->actions();
        check(result_actions.size()>=2&&result_actions.last()->objectName()=="wireFemExit"&&
            result_actions.at(result_actions.size()-2)->objectName()=="wireFemPlayer","Player must follow all result tools");
        action("wireFemPlayer");
        check(s->player&&s->playing,"Player unavailable");
        auto* timeline=s->player->findChild<QSlider*>("femPlayerTimeline");
        auto* scale=s->player->findChild<QDoubleSpinBox*>("femMagnification");
        check(timeline&&scale,"Missing player controls");
        scale->setValue(2);timeline->setValue(0);flush();
        check(s->displayed(1)==s->point(1),"Player start");
        timeline->setValue(500);flush();
        check(s->factor()==2,"Player magnification");
        s->player->findChild<QPushButton*>("femAutomaticMagnification")->click();flush();
        capture("player");
        s->player->reject();flush();
        check(!s->player&&!s->playing&&s->factor()==factor&&s->edit.generation==example,"Player Cancel");
        action("wireFemPlayer");
        s->player->findChild<QDoubleSpinBox*>("femMagnification")->setValue(1);
        ok();
        check(!s->playing&&s->factor()==1&&s->edit.generation==example,"Player OK at true scale");
        memberPick(0);
        action("wireFemDeformation");
        check(s->factor()==0&&s->displayed(1)==s->point(1),"Undeformed inspection");
        action("wireFemSetup");ok();
        check(s->solved&&s->edit.generation==example,"Setup changed inputs or discarded results");
        action("wireFemSupport");click(s->point(0));
        check(preset()->currentData().toInt()==int(Support::Pinned)&&preset()->findData(int(Support::Clamped))<0,
              "Truss pin or unexpected clamp");
        click(s->point(12));
        check(preset()->currentData().toInt()==int(Support::Roller)&&axis()->currentIndex()==0,"Existing roller");
        checkMask(6);
        capture("roller");
        if(const auto prefix=qEnvironmentVariable("ZIMA_WIRE_CAPTURE");!prefix.isEmpty())
            check(s->value->grab().save(prefix+"support.png"),"Failed to capture nodal support");
        auto settings=ApplicationSettings::load(tmp.path());
        QImage lightIcon;
        for(const auto* theme:{"light","dark","light"}){
            settings.theme=QString::fromLatin1(theme);
            apply_application_appearance(app,settings);flush();
            check((view->palette().color(QPalette::Window).lightness()>=128)==(settings.theme=="light"),"Stale palette");
            check(w.wire_fem_->state_==s&&s->solved&&s->edit.generation==example&&
                kernel::body_calculation_count.load()==before,"Theme change affected study");
            const auto image=preset()->itemIcon(preset()->currentIndex()).pixmap(24,24).toImage();
            if(lightIcon.isNull())lightIcon=image;
            check(!image.isNull()&&(lightIcon==image)==(settings.theme=="light"),"Stale roller icon");
            capture(settings.theme);
        }
        settings.theme="dark";apply_application_appearance(app,settings);flush();
        choose(Support::Pinned);choose(Support::Roller);ok();
        check(s->edit.generation==example&&s->solved,"Unchanged roller discarded the solution");
        action("wireFemSupport");axis()->setCurrentIndex(1);checkMask(5);
        s->value->reject();flush();
        check(s->edit.generation==example&&s->solved&&s->data.joints[12].fixed==std::array{false,true,true},
              "Cancelled roller changed the study");
        action("wireFemForce");click(s->point(1));
        check(s->value->index==1&&field(1)->text()=="-10000","Missing force");
        s->value->pick(-1);
        check(!s->value->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),"Empty reference accepts input");
        s->value->reject();flush();
        check(s->edit.generation==example&&s->solved,"Cancel lost the solution");
        action("wireFemSetup");
        s->sources->findChild<QCheckBox*>("wireFemRigid")->click();ok();
        check(!s->solved&&s->data.frame&&s->data.joints[12].fixed==std::array{false,true,true}&&
              s->data.joints[1].force_N[1]==-10000,"Frame transition lost inputs");
        action("wireFemSupport");click(s->point(0));choose(Support::Clamped);ok();
        action("wireFemMoment");click(s->point(2));field(2)->setText("100000");
        capture("frame-moment");ok();
        action("wireFemSolve");
        check(s->solved.has_value(),"Frame example failed");
        action("wireFemSetup");s->sources->findChild<QCheckBox*>("wireFemRigid")->click();ok();
        check(!s->data.frame&&!s->solved&&s->data.joints[2].rotation==document::FrameJoint{},"Frame inputs retained");
        w.undo_action_->trigger();flush();
        check(s->data.frame&&s->data.joints[2].rotation.moment_Nmm[2]==100000,"Undo mode change");
        action("wireFemExit");
        check(wire::commit(w.workspace_,wire::prepare(w.workspace_,id),bridge),"Restore bridge example");
        auto a=assembly::AssemblyDocument::create_default();
        const auto skeleton=directory/"Bridge_SKELETON.prtz";
        auto layoutPart=p;layoutPart.document_id=assembly::AssemblyDocument::create_default().document_id;
        const auto sprucePath=root/"config/materials/07_wood/solid_timber/Spruce-MC12.matz";
        const auto spruce=document::load_material_library(sprucePath);
        layoutPart.physical_parameters=spruce.properties;layoutPart.physical_parameter_units=spruce.units;
        layoutPart.name="Bridge_SKELETON.prtz";layoutPart.save(skeleton);
        a.components.push_back(assembly::AssemblyDocument::create_part_occurrence(layoutPart.name,layoutPart.document_id,skeleton,document::component_source(layoutPart,{})));
        auto copy=assembly::AssemblyDocument::create_part_occurrence("Copy",p.document_id,file,document::component_source(p,{}));
        copy.placement.y=3000;
        a.components.push_back(copy);
        const auto profileFile=directory/"Profile.prtz";
        std::filesystem::copy_file(std::filesystem::path(library.toStdWString()),profileFile);
        const auto profilePart=document::PartDocument::load(profileFile);
        auto sectionPart=assembly::AssemblyDocument::create_part_occurrence("Profile.prtz",profilePart.document_id,
            profileFile,document::component_source(profilePart,{}));
        a.components.push_back(sectionPart);
        const auto afile=directory/"WireAssembly.asmz";
        a.save(afile);
        s=launch(afile);
        check(s->sources,"Missing assembly sources");
        items=s->sources->findChild<QTreeWidget*>("wireFemSketches");
        check(items->topLevelItemCount()==3,"Assembly occurrences");
        chooseReference(0);
        click(pick);
        check(items->topLevelItem(0)->checkState(0)==Qt::Checked,"Assembly part click");
        auto shifted=pick;shifted.y+=3000;
        click(shifted);
        check(items->topLevelItem(1)->checkState(0)==Qt::Checked,"Pick second occurrence");
        chooseReference(1);click(pick);click(pick);
        check(items->topLevelItem(0)->checkState(0)==Qt::PartiallyChecked&&
              items->topLevelItem(1)->checkState(0)==Qt::Checked,"Independent sketch in occurrence");
        items->topLevelItem(0)->setCheckState(0,Qt::Unchecked);flush();
        check(items->topLevelItem(0)->checkState(0)==Qt::Unchecked,"Assembly body choice");
        ok();
        check(s->mesh.nodes.size()==13&&std::abs(s->point(0).y-3000)<1e-6,"Assembly placement");
        check(studyRow(1)->parent()->data(0,Qt::UserRole+3)=="assembly-fem-group"&&
              w.tree_->topLevelItemCount()==1&&model_tree_groups(w.tree_)->childCount()>=4,"Lost Assembly tree");
        end.y+=3000;
        check(active(w)&&!s->data.frame&&!s->data.sketches.at(0).occurrence.empty(),"Missing assembly binding");
        action("wireFemForce");click(end);check(s->value->index==2,"Assembly node");
        field(1)->setText("-350");ok();
        action("wireFemSupport");choose(Support::Roller);axis()->setCurrentIndex(2);ok();
        check(s->data.joints[2].force_N[1]==-350&&s->data.joints[2].fixed==std::array{true,true,false},
              "Assembly roller must preserve the load");
        action("wireFemSupport");
        check(axis()->currentIndex()==2,"Assembly roller direction");
        s->value->pick(-1);
        check(!preset()->isEnabled()&&!axis()->isEnabled(),"Cleared selection is editable");
        s->value->reject();flush();
        action("wireFemSetup");
        auto* reset=s->sources->findChild<QCheckBox*>("wireResetStudy");
        items=s->sources->findChild<QTreeWidget*>("wireFemSketches");
        check(reset&&!reset->isChecked()&&!items->isEnabled()&&items->topLevelItem(1)->checkState(0)==Qt::Checked,
              "Assembly sketch restore");
        reset->click();flush();
        check(items->isEnabled(),"Sketch reset not interactive");
        s->sources->reject();flush();
        check(s->data.joints[2].force_N[1]==-350&&s->data.joints[2].fixed==std::array{true,true,false},"Reset on Cancel");
        assignProfile(false);
        auto out=directory/"WireSaved.asmz";
        w.workspace_.open_assembly(s->root)->session.document().save(out);
        check(assembly::AssemblyDocument::load(out).sketch_trusses.at(1)==s->data,"Assembly readback");
        check(w.workspace_.open_part(id)->session.document().sketch_trusses.at(1)==bridge,"Changed source part");
        action("wireFemSetup");
        s->sources->findChild<QCheckBox*>("wireResetStudy")->click();flush();
        items=s->sources->findChild<QTreeWidget*>("wireFemSketches");
        items->topLevelItem(1)->setCheckState(0,Qt::Unchecked);
        items->topLevelItem(0)->setCheckState(0,Qt::Checked);flush();
        ok();
        check(s->data.sections.size()==23&&std::ranges::all_of(s->data.sections,[](const auto& m){
            return m.material&&m.material->from_part&&m.material->axis==1&&m.young_MPa==10700.;
        }),"Assembly skeleton did not supply its Part material");
        action("wireFemMaterial");
        s->profiles->select_members({0});
        s->profiles->load_material(QString::fromStdWString((root/"config/materials/01_steels/structural/S235JR.matz").wstring()));
        ok();
        check(s->data.sections[0].material&&!s->data.sections[0].material->from_part&&
              s->data.sections[0].material->axis==0&&s->data.sections[1].material->from_part,"Skeleton material override");
        action("wireFemMaterial");
        s->profiles->select_members({0});
        s->profiles->findChild<QComboBox*>("wireMaterialSource")->setCurrentIndex(0);
        s->profiles->findChild<QComboBox*>("wireMaterialAxis")->setCurrentIndex(2);
        ok();
        check(s->data.sections[0].material&&s->data.sections[0].material->from_part&&s->data.sections[0].young_MPa==430.&&
              document::PartDocument::load(skeleton).physical_parameters==spruce.properties,"Restore Part material without editing skeleton");
        w.workspace_.open_assembly(s->root)->session.document().save(out);
        check(assembly::AssemblyDocument::load(out).sketch_trusses.at(1)==s->data,"Assembly directional readback");
        action("wireFemExit");
        // A single, unmeshed arc in an Assembly sketch. Pick on the arc,
        // not its chord. Check that internal frame nodes stay out of the study.
        auto arch=assembly::AssemblyDocument::create_default();
        auto sk=sketcher::Sketch::create_default();
        auto owner=document::PartDocument::create_sketch_container();
        sk.owner_container_id=owner.id;
        const auto arcId=sk.add_arc(5000,0,7000,0,5000,2000);
        arch.insert_sketch(sk,owner);
        const auto path=directory/"Arch.asmz";
        arch.save(path);
        s=launch(path);
        check(s->sources,"No arc source");
        const auto h=2000/std::sqrt(2.);
        const V crown{5000+h,h,0};
        click(crown);
        const auto* rigid=s->sources->findChild<QCheckBox*>("wireFemRigid");
        check(rigid->isChecked()&&!rigid->isEnabled(),"Arc requires frame");
        ok();
        check(s->data.frame&&s->data.sections.size()==1&&s->data.joints.size()==2&&
              s->data.sections[0].segment==arcId&&s->edge(0).points.size()>30,"Arc identity");
        action("wireFemAssign");click(crown);
        check(s->profiles&&s->profiles->picked==std::set<int>{0},"Pick arc");
        s->profiles->load(library);flush();
        s->profiles->findChild<QLineEdit*>("wireFemProfileJ")->setText("17400");
        s->profiles->findChild<QLineEdit*>("wireFemProfileAngle")->setText("30");
        ok();
        const auto& outline=view->mesh().edges.back();
        check(outline.reference.owner_id=="wire:profile:0","Missing arc profile");
        V tip=crown;
        for(auto q:outline.points){
            check(std::hypot(q.x-crown.x,q.y-crown.y,q.z)<70&&std::abs((q.x-crown.x)-(q.y-crown.y))<1e-5,
                  "Profile not normal to mid-arc");
            if(q.x>tip.x)tip=q;
        }
        view->set_camera_frame({crown.x,crown.y,5000},{0,0,-1},{0,1,0},viewer::ProjectionMode::Orthographic,400,45);flush();
        click(tip);click(tip,true);
        check(s->profiles&&s->profiles->picked==std::set<int>{0},"Double click profile");
        s->profiles->reject();flush();
        view->set_camera_frame({6000,1000,25000},{0,0,-1},{0,1,0},viewer::ProjectionMode::Orthographic,4200,45);flush();
        action("wireFemSupport");click(s->point(0));choose(Support::Clamped);ok();
        action("wireFemMoment");click(s->point(1));field(2)->setText("100000");ok();
        action("wireFemSolve");
        check(s->solved&&std::abs(s->solved->reaction_Nmm[0][2]+100000)<.05,"Arc equilibrium");
        action("wireFemMeasure");click(crown);
        check(s->measurement&&s->measurement->pending()&&s->measurement->pending()->member&&
              std::abs(s->measurement->pending()->fraction-.5)<.004,"Pick on exact arc");
        s->measurement->findChild<QLineEdit*>("wirePointStation")->setText("25");ok();
        check(s->solved&&s->data.measurements==std::vector<Measurement>{{true,0,.25}}&&
              view->result_markers().size()==1,"Measurement discarded result");
        const auto mark=view->result_markers().front();
        action("wireFemMeasure");click(s->point(1));ok();
        check(s->solved&&s->data.measurements.size()==2&&!s->data.measurements.back().member,"Node measurement");
        action("wireFemDeformation");
        action("wireFemStress");
        check(s->peak_axial_MPa==0&&s->edge(0).color=="#2460e0","Pure bending has no axial stress");
        check(s->edge(0).points.size()>30,"Arc displacement samples");
        check(view->result_markers().size()==2&&view->result_markers()[0].label==mark.label&&
              view->result_markers()[0].position!=mark.position,"Point must follow deformation with true value");
        click(s->edge(0).points.at(10));
        check(s->member==0&&w.state_->text().contains("MPa"),"Deformed arc pick");
        capture("arch");
        const auto archFile=directory/"Arch-Study.asmz";
        w.workspace_.open_assembly(s->root)->session.document().save(archFile);
        check(assembly::AssemblyDocument::load(archFile).sketch_trusses.at(1)==s->data,"Arc readback");
        action("wireFemExit");activateFromMenu(1);
        check(active(w)&&w.wire_fem_->state_->mesh.members.at(0).arc.sweep>1.5,"Restore arc");
        action("wireFemExit");
        const auto demo=directory/"Arch-Bridge.prtz";
        std::filesystem::copy_file(root/"www/0300-documentation/work-examples/07-ARCH-BRIDGE/Arch-Bridge.prtz",demo);
        check(w.open_document_path(QString::fromStdWString(demo.wstring())),"Open arch bridge");flush();
        w.activate_body({});w.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Fem);flush();
        for(unsigned study:{1u,2u}){
            activateFromMenu(study);
            s=w.wire_fem_->state_;
            if(study==2){
                action("wireFemModes");
                check(s->mode_player&&!s->solved&&std::abs(s->mode_player->frequency()-9.29907746)<.00001,
                      "Mode analysis without static solve");
                s->mode_player->reject();flush();
            }
            action("wireFemSolve");
            check(s->solved&&s->data.sections.size()==52,"Arch bridge results");
            action("wireFemStress");verifyStress();
            view->set_camera_frame({16000,7500,21000},{-.45,-.3,-1},{0,1,0},viewer::ProjectionMode::Orthographic,18000,45);
            view->fit_all();flush();
            action("wireFemDeformation");verifyStress();capture(QString("bridge%1").arg(study));
            if(study==1){
                const auto before=s->data;
                const auto generation=s->edit.generation;
                const auto reference=s->solved->displacement_mm;
                const auto staticColors=s->stress_ink;
                const auto staticScale=s->scale;
                const auto verifyClip=[&](const QString& file,int duration,const QString& name){
                    QMediaPlayer decoded;QVideoSink sink;QEventLoop playback;QTimer deadline;deadline.setSingleShot(true);
                    decoded.setVideoSink(&sink);int frames=0;QImage first,loaded;
                    QObject::connect(&sink,&QVideoSink::videoFrameChanged,&playback,[&](const QVideoFrame& frame){
                        if(!frame.isValid())return;
                        ++frames;
                        if(first.isNull())first=frame.toImage();
                        if(std::abs(frame.startTime()-duration*500)<100000)loaded=frame.toImage();
                    });
                    QObject::connect(&decoded,&QMediaPlayer::mediaStatusChanged,&playback,[&](auto status){
                        if(status==QMediaPlayer::EndOfMedia)playback.quit();
                    });
                    QObject::connect(&deadline,&QTimer::timeout,&playback,&QEventLoop::quit);
                    deadline.start(15000);decoded.setSource(QUrl::fromLocalFile(file));decoded.play();playback.exec();decoded.stop();
                    std::cout<<name.toStdString()<<" "<<frames<<" frames, "<<decoded.duration()<<" ms\n";
                    check(frames>=duration*30/1000-5&&std::abs(decoded.duration()-duration)<100&&!first.isNull()&&!loaded.isNull()&&
                          loaded!=first,"Bridge MP4 playback");
                    const auto prefix=qEnvironmentVariable("ZIMA_WIRE_CAPTURE");
                    if(!prefix.isEmpty())check(QFile::copy(file,prefix+name),"Copy bridge MP4");
                };
                {
                    QElapsedTimer elapsed;elapsed.start();
                    action("wireFemHarmonic");
                    auto* forced=s->harmonic_player.data();
                    check(forced&&s->harmonics&&s->playing,"No forced response");
                    const auto* basis=s->harmonics->modes.data();
                    auto* pattern=forced->findChild<QComboBox*>("wireHarmonicPattern");
                    auto* f=forced->findChild<QDoubleSpinBox*>("wireHarmonicFrequency");
                    auto* force=forced->findChild<QDoubleSpinBox*>("wireHarmonicForce");
                    auto* rho=forced->findChild<QDoubleSpinBox*>("wireHarmonicDensity");
                    auto* damping=forced->findChild<QDoubleSpinBox*>("wireHarmonicDamping");
                    auto* peak=forced->findChild<QPushButton*>("wireHarmonicPeak");
                    auto* slider=forced->findChild<QSlider*>("wireHarmonicTimeline");
                    auto* chart=dynamic_cast<TimeSeriesChart*>(forced->findChild<QWidget*>("wireHarmonicChart"));
                    check(pattern&&f&&force&&damping&&rho&&peak&&slider&&chart&&chart->plot.width()>80&&
                          pattern->currentText()==tr("In phase")&&forced->legend()==tr("Amplitude [mm]")&&
                          chart->lines.front().name==tr("Max. joint amplitude"),"Harmonic controls");
                    const auto calls=kernel::body_calculation_count.load();
                    const double f0=f->value(),u0=forced->response();
                    std::cout<<"Harmonic bridge open "<<elapsed.elapsed()<<" ms, "<<f0<<" Hz, "<<u0<<" mm\n";
                    check(std::abs(f0-24.0959)<.001&&std::abs(u0-.341165)<1.e-5,"In-phase resonance");
                    rho->setValue(31400.);
                    check(std::abs(f->value()*2-f0)<2.e-6&&std::abs(forced->response()-u0)<1.e-7,"Harmonic mass scaling");
                    rho->setValue(7850.);
                    force->setValue(2.);
                    check(std::abs(forced->response()-2*u0)<1.e-7,"Harmonic force scaling");
                    force->setValue(1.);
                    damping->setValue(4.);
                    check(f->value()==f0&&forced->response()<.52*u0,"Modal damping");
                    damping->setValue(2.);
                    const auto p=chart->plot.center();
                    for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
                        QMouseEvent event(type,p,QPointF(chart->mapToGlobal(p.toPoint())),Qt::LeftButton,
                            type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                        QApplication::sendEvent(chart,&event);
                    }
                    check(std::abs(f->value()-.5*chart->duration)<.00001,"Frequency cursor");
                    f->setValue(0.);
                    check(!slider->isEnabled()&&std::abs(forced->response()-.01346544)<1.e-7,"DC response");
                    peak->click();flush();
                    const auto pose=[&]{
                        std::vector<V> points;
                        for(const auto& edge:view->transient_context_mesh().edges)
                            if(edge.reference.owner_id=="wire:harmonic")points.push_back(edge.points.back());
                        return points;
                    };
                    const auto initial=pose();
                    for(const auto* theme:{"light","dark","light","dark"}){
                        settings.theme=QString::fromLatin1(theme);apply_application_appearance(app,settings);flush();
                        check((forced->palette().color(QPalette::Window).lightness()>=128)==(settings.theme=="light")&&
                              initial==pose()&&f0==f->value(),"Harmonic appearance");
                        if(settings.theme=="light")capture("harmonic-light");
                    }
                    elapsed.restart();
                    for(int i=1;i<=30;++i){slider->setValue(i*30);flush();}
                    std::cout<<"Harmonic bridge 30 seeks "<<elapsed.elapsed()<<" ms\n";
                    slider->setValue(250);flush();
                    const auto positive=pose();
                    slider->setValue(750);flush();
                    check(positive.size()>52&&pose()!=positive&&positive!=initial,"Stationary harmonic pose");
                    forced->findChild<QToolButton*>("wireHarmonicStopButton")->click();
                    forced->findChild<QToolButton*>("wireHarmonicPlayButton")->click();
                    elapsed.restart();while(elapsed.elapsed()<600&&!slider->value())flush();
                    forced->findChild<QToolButton*>("wireHarmonicPauseButton")->click();
                    check(slider->value()>0&&pose()!=initial,"Harmonic play");
                    forced->findChild<QDoubleSpinBox*>("wireHarmonicAmplitude")->setValue(2100.);
                    for(int i=0;i<4;++i){
                        if(i==0)f->setValue(5.);
                        if(i==1)peak->click();
                        if(i==2)pattern->setCurrentIndex(pattern->findData(2));
                        if(i==3)f->setValue(29.549305);
                        if(i==2)check(std::abs(f->value()-9.29568)<.001&&std::abs(forced->response()-.301676)<1.e-5,
                            "Opposite phase resonance");
                        slider->setValue(250);flush();
                        capture(QString("harmonic-%1").arg(i));
                        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_HARMONIC_VIDEO")){
                            const auto name=QString("harmonic-%1.mp4").arg(i),file=tmp.filePath(name);
                            const auto camera=view->camera_state();
                            QTimer::singleShot(100,forced,[&]{
                                if(auto* chooser=w.findChild<QFileDialog*>()){
                                    chooser->findChild<QLineEdit*>("fileNameEdit")->setText(file);
                                    QMetaObject::invokeMethod(chooser,"accept",Qt::DirectConnection);
                                }
                            });
                            forced->findChild<QPushButton*>("wireHarmonicVideo")->click();flush();
                            check(camera==view->camera_state()&&slider->value()==250,"Lost pose after export");
                            verifyClip(file,2000,name);
                        }
                    }
                    check(kernel::body_calculation_count.load()==calls,"Harmonics regenerated the solid");
                    forced->reject();flush();
                    check(!s->playing&&!s->harmonic_player&&s->harmonic_settings.frequency<0.&&
                          before==s->data&&s->solved->displacement_mm==reference&&s->stress_ink==staticColors,"Harmonic Cancel");
                    action("wireFemHarmonic");
                    s->harmonic_player->findChild<QDoubleSpinBox*>("wireHarmonicFrequency")->setValue(12.);
                    ok();action("wireFemHarmonic");
                    check(s->harmonics->modes.data()==basis&&s->harmonic_player->frequency()==12.&&
                          generation==wire::prepare(w.workspace_,s->root,study).generation,"Unnecessary solve or study change");
                    s->harmonic_player->reject();flush();verifyStress();
                }
                // The modal preview owns a separate transient scene. Opening,
                // switching and closing it must not replace the static solution.
                QElapsedTimer timer;timer.start();
                action("wireFemModes");
                auto* modal=s->mode_player.data();
                check(modal&&s->playing&&s->modes&&s->modes->modes.size()==6,"Missing mode shapes");
                const auto openedModes=timer.elapsed();
                const auto* cached=s->modes->modes.data();
                auto* shapeTable=modal->findChild<QTableWidget*>("wireModeTable");
                auto* density=modal->findChild<QDoubleSpinBox*>("wireModeDensity");
                auto* phase=modal->findChild<QSlider*>("wireModeTimeline");
                auto* amplitude=modal->findChild<QDoubleSpinBox*>("wireModeAmplitude");
                auto* base=modal->findChild<QCheckBox*>("wireModeOriginal");
                check(shapeTable&&density&&phase&&phase->width()>=240&&amplitude&&base&&shapeTable->rowCount()==6&&
                      shapeTable->horizontalHeaderItem(1)->text()==tr("Frequency [Hz]")&&
                      modal->legend()==tr("Relative amplitude [%]")&&
                      std::abs(modal->frequency()-9.29907746)<.00001,"Mode controls or first frequency");
                const auto f1=modal->frequency();
                density->setValue(31400.);
                check(std::abs(modal->frequency()*2.-f1)<1.e-10&&
                      shapeTable->item(0,2)->text()==modal->locale().toString(2000./f1,'g',6),"Density and period");
                density->setValue(7850.);
                const auto points=[&]{
                    std::vector<V> result;
                    for(const auto& edge:view->transient_context_mesh().edges)
                        if(edge.reference.owner_id=="wire:mode")result.push_back(edge.points.back());
                    return result;
                };
                const auto initialMode=points();
                check(initialMode.size()>52,"No mode strokes");
                const auto initialCalls=kernel::body_calculation_count.load();
                for(const auto* theme:{"light","dark","light","dark"}){
                    settings.theme=QString::fromLatin1(theme);
                    apply_application_appearance(app,settings);flush();
                    const auto light=settings.theme=="light";
                    check((view->palette().color(QPalette::Window).lightness()>=128)==light&&
                          (modal->palette().color(QPalette::Window).lightness()>=128)==light&&
                          modal->frequency()==f1&&s->modes->modes.data()==cached&&points()==initialMode&&
                          kernel::body_calculation_count.load()==initialCalls,"Mode scene after appearance change");
                    if(light)capture("mode-light");
                }
                phase->setValue(250);const auto equilibrium=points();
                phase->setValue(500);const auto opposite=points();
                check(initialMode!=equilibrium&&initialMode.size()==opposite.size()&&
                      opposite.size()==equilibrium.size(),"Mode does not move");
                for(std::size_t k=0;k<opposite.size();++k){
                    auto v=kernel::dimension_sub(kernel::dimension_add(initialMode[k],opposite[k]),
                        kernel::dimension_scale(equilibrium[k],2.));
                    check(std::hypot(v.x,v.y,v.z)<1.e-7,"Mode phase symmetry");
                }
                amplitude->setValue(0.);
                const auto zero=points();
                for(std::size_t k=0;k<zero.size();++k){
                    auto v=kernel::dimension_sub(zero[k],equilibrium[k]);
                    check(std::hypot(v.x,v.y,v.z)<1.e-7,"Zero amplitude");
                }
                amplitude->setValue(6.);phase->setValue(0);
                base->click();
                check(std::ranges::none_of(view->transient_context_mesh().edges,[](const auto& e){
                    return e.reference.owner_id=="wire:original";
                }),"Undeformed overlay");
                base->click();
                timer.restart();
                for(int i=1;i<=30;++i){phase->setValue(i*30);flush();}
                std::cout<<"Modal bridge open "<<openedModes<<" ms, 30 seeks "<<timer.elapsed()<<" ms\n";
                phase->setValue(0);
                modal->findChild<QToolButton*>("wireModePlayButton")->click();
                timer.restart();
                while(timer.elapsed()<600&&!phase->value())app.processEvents();
                modal->findChild<QToolButton*>("wireModePauseButton")->click();
                check(phase->value()>0,"Mode playback");
                modal->findChild<QToolButton*>("wireModeStopButton")->click();
                check(!phase->value(),"Stop mode playback");
                for(int row=0;row<6;++row){
                    shapeTable->setCurrentCell(row,0);flush();
                    check(modal->row()==row&&modal->frequency()==cached[row].frequency_Hz&&
                          (row==0||points()!=initialMode),"Mode selection");
                    capture(QString("mode-%1").arg(row+1));
                    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_MODE_VIDEO")){
                        const auto file=tmp.filePath(QString("mode-%1.mp4").arg(row+1));
                        const auto camera=view->camera_state();
                        QTimer::singleShot(100,modal,[&]{
                            if(auto* chooser=w.findChild<QFileDialog*>()){
                                chooser->findChild<QLineEdit*>("fileNameEdit")->setText(file);
                                QMetaObject::invokeMethod(chooser,"accept",Qt::DirectConnection);
                            }
                        });
                        modal->findChild<QPushButton*>("wireModeVideo")->click();flush();
                        check(QFileInfo(file).size()>1000&&camera==view->camera_state()&&!phase->value()&&
                              modal->row()==row,"Modal export and pose");
                        verifyClip(file,2000,QString("mode-%1.mp4").arg(row+1));
                    }
                }
                modal->reject();flush();
                check(!s->playing&&!s->mode_player&&s->mode_settings.row==0&&s->solved->displacement_mm==reference&&
                      staticColors==s->stress_ink&&s->scale==staticScale,"Mode Cancel");
                verifyStress();
                action("wireFemModes");
                s->mode_player->findChild<QTableWidget*>("wireModeTable")->setCurrentCell(3,0);
                s->mode_player->findChild<QDoubleSpinBox*>("wireModeDensity")->setValue(8200.);
                ok();action("wireFemModes");
                check(s->modes->modes.data()==cached&&s->mode_player->row()==3&&
                      std::abs(s->mode_player->frequency()-cached[3].frequency_Hz*std::sqrt(7850./8200.))<1.e-8,
                      "Modal settings or repeated solve");
                s->mode_player->reject();flush();
                check(before==s->data&&generation==wire::prepare(w.workspace_,s->root,study).generation,
                      "Mode player modified study");
                verifyStress();
                const auto history=analysis::LoadHistory::create(analysis::LoadAxis::Seconds,analysis::LoadQuantity::ForceN,
                    {{0,0},{.5,-25000},{1,0}});
                FemLoadSnapshot{*history,0.}.publish(&w);
                QElapsedTimer watch;watch.start();
                action("wireFemLoadHistory");
                auto* player=s->load_player.data();
                check(player&&s->playing&&player->response(),"Open load player");
                const auto opened=watch.elapsed();
                auto* split=player->findChild<QComboBox*>("wireLoadSplit");
                auto* chart=dynamic_cast<TimeSeriesChart*>(player->findChild<QWidget*>("wireLoadChart"));
                auto* a=player->findChild<QLineEdit*>("wireLoadA");
                auto* b=player->findChild<QLineEdit*>("wireLoadB");
                auto* slider=player->findChild<QSlider*>("wireLoadTimeline");
                auto* scale=player->findChild<QDoubleSpinBox*>("wireLoadScale");
                auto* paste=player->findChild<QToolButton*>("wireLoadPasteA");
                check(a&&b&&slider&&chart&&scale&&split&&paste&&!b->isEnabled()&&
                      split->findData(1)<0&&split->findData(2)>0,"Load group controls");
                check(split->currentText()==tr("All loaded nodes")&&
                      paste->toolTip()==tr("Use the copied force history from Mechanisms"),"Player language");
                const auto compare=[&](double first,double second){
                    auto direct=before;
                    for(std::size_t i=0;i<direct.joints.size();++i)
                        if(direct.joints[i].force_N!=XYZ{})
                            direct.joints[i].force_N[1]=-(s->mesh.nodes[i].z<0?first:second)/5.;
                    const auto result=wire::solve_frame(s->mesh,direct);
                    check(s->results(),"Missing player response");
                    for(std::size_t n=0;n<direct.joints.size();++n)
                        check(std::abs(player->loads().joints[n].force_N[1]-direct.joints[n].force_N[1])<1.e-7,
                              "Displayed forces disagree with history");
                    const auto& actual=s->response();
                    for(std::size_t i=0;i<s->mesh.nodes.size();++i){
                        for(int k=0;k<3;++k)
                            check(std::abs(actual.displacement_mm[i][k]-result.displacement_mm[i][k])<1.e-7&&
                                  std::abs(actual.reaction_N[i][k]-result.reaction_N[i][k])<.001,"Load player joint response");
                        check(std::abs(s->displayed(int(i)).y-s->point(int(i)).y-
                              result.displacement_mm[i][1]*s->factor()/s->unit)<1.e-6,"Displayed bridge deflection");
                    }
                    for(std::size_t i=0;i<actual.axial_N.size();++i){
                        const auto stress=std::abs(result.axial_N[i]/before.sections[i].area_mm2);
                        check(std::abs(result.axial_N[i]-actual.axial_N[i])<.001&&
                              s->edge(int(i)).color==viewer::scalar_field_color(stress/s->peak_axial_MPa).name().toStdString(),
                              "Load player stress or color");
                    }
                };
                compare(50000,50000);
                watch.restart();
                split->setCurrentIndex(split->findData(2));flush();
                const auto splitTime=watch.elapsed();
                check(b->isEnabled()&&chart->lines.size()==2&&chart->duration==4.&&chart->plot.width()>0,"Dual force chart");
                const auto peak=s->peak_axial_MPa;
                for(const auto t:{0,250,375,500,625,750,1000}){
                    slider->setValue(t);flush();
                    const auto seconds=t*.004;
                    check(peak>0&&s->peak_axial_MPa==peak&&std::abs(player->time()-seconds)<1.e-9,"Slider time or stress scale");
                    if(t==0||t==1000)compare(0,0);
                    if(t==250||t==625)compare(50000,50000);
                    if(t==375)compare(75000,25000);
                    if(t==500)compare(100000,0);
                    if(t==750)compare(0,100000);
                }
                const auto pos=chart->plot.center();
                for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
                    QMouseEvent event(type,pos,chart->mapToGlobal(pos),Qt::LeftButton,
                        type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(chart,&event);
                }
                flush();check(slider->value()==500,"Seek from load chart");compare(100000,0);
                auto* labels=player->findChild<QCheckBox*>("wireLoadLabels");
                const auto signs=[&]{return std::ranges::count_if(view->transient_context_mesh().constraint_markers,
                    [](const auto& m){return m.reference.semantic_key=="fem:wire-sign";});};
                check(labels&&!labels->isChecked()&&!signs()&&view->transient_context_mesh().points.front().label.empty(),
                      "Load player labels initially visible");
                labels->click();flush();
                check(signs()==52&&!view->transient_context_mesh().points.front().label.empty(),"Load player sign toggle");
                labels->click();flush();
                check(!signs()&&slider->value()==500&&s->peak_axial_MPa==peak,"Hiding labels changed response");
                capture("load-history");
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_WIRE_VIDEO")){
                    const auto file=tmp.filePath("bridge-cycle.mp4");
                    const auto camera=view->camera_state();
                    const auto geometry=player->geometry();
                    QTimer::singleShot(100,player,[&]{
                        if(auto* chooser=w.findChild<QFileDialog*>()){
                            chooser->findChild<QLineEdit*>("fileNameEdit")->setText(file);
                            QMetaObject::invokeMethod(chooser,"accept",Qt::DirectConnection);
                        }
                    });
                    player->findChild<QPushButton*>("wireLoadVideo")->click();flush();
                    if(QFileInfo(file).size()<=1000)
                        std::cerr<<player->findChild<QLabel*>("wireLoadStatus")->text().toStdString()<<std::endl;
                    check(QFileInfo(file).size()>1000&&slider->value()==500&&camera==view->camera_state()&&
                          player->geometry()==geometry,"Bridge video export or state restoration");
                    compare(100000,0);
                    verifyClip(file,4000,"bridge.mp4");
                }
                watch.restart();
                for(int i=1;i<=30;++i){slider->setValue(500+i*8);flush();}
                std::cout<<"Bridge load player open "<<opened<<" ms, split "<<splitTime<<" ms, 30 seeks "<<watch.elapsed()<<" ms\n";
                auto* play=player->findChild<QToolButton*>("wireLoadPlayButton");
                play->click();watch.restart();
                while(watch.elapsed()<600&&slider->value()==740)app.processEvents();
                player->findChild<QToolButton*>("wireLoadPauseButton")->click();
                check(slider->value()>740,"No playback progress");
                player->findChild<QToolButton*>("wireLoadStopButton")->click();
                check(player->time()==0.,"Stop load playback");
                const auto good=a->text();
                a->setText("0=1; 0=2");flush();
                check(!player->response()&&!s->results()&&!play->isEnabled()&&
                      !player->buttons()->button(QDialogButtonBox::Ok)->isEnabled()&&!chart->error.isEmpty(),"Invalid time order");
                paste->click();b->setText("0=0; 0,25=50000; 1=0");slider->setValue(500);flush();
                check(chart->load_times.size()==4&&chart->duration==1.,"Distinct history grids");
                compare(-25000,50000.*2/3);
                a->setText(good);scale->setValue(8.);player->reject();flush();
                check(!s->playing&&!s->load_player&&s->scale==staticScale&&s->load_settings.axis==-1&&s->deformed&&
                      s->solved->displacement_mm==reference&&s->stress_ink==staticColors,"Load player Cancel");
                action("wireFemLoadHistory");
                split=s->load_player->findChild<QComboBox*>("wireLoadSplit");
                split->setCurrentIndex(split->findData(2));s->load_player->findChild<QLineEdit*>("wireLoadA")->setText("0=0; 4=23000");
                ok();action("wireFemLoadHistory");
                check(s->load_player->findChild<QComboBox*>("wireLoadSplit")->currentData().toInt()==2&&
                      s->load_player->findChild<QLineEdit*>("wireLoadA")->text()=="0=0; 4=23000","Study-local history");
                s->load_player->reject();flush();
                check(before==s->data&&generation==wire::prepare(w.workspace_,s->root,study).generation&&
                      s->solved->displacement_mm==reference,"History modified study");
                action("wireFemCable");
                const auto pickHangers=[&]{
                    auto* panel=s->profiles.data();
                    auto* y=panel?panel->findChild<QPushButton*>("wireCableAxisY"):nullptr;
                    check(y&&panel->windowTitle()==tr("Cable"),"Cable command");
                    y->click();flush();
                    check(panel->picked.size()==10,"Select the ten deck hangers");
                    return panel->findChild<QLineEdit*>("wireCableTension");
                };
                auto* tension=pickHangers();
                check(tension,"Cable inputs");
                const int hanger=*s->profiles->picked.begin();
                s->profiles->toggle(hanger);
                check(s->profiles->picked.size()==9,"Remove cable selection");
                s->profiles->toggle(hanger);
                check(s->profiles->picked.size()==10,"Restore cable selection");
                s->profiles->resize(520,510);flush();
                capture("cable-pick");
                s->profiles->reject();flush();
                check(s->data==before&&s->solved&&s->solved->displacement_mm==reference,"Cancel cable assignment");
                action("wireFemCable");
                tension=pickHangers();
                tension->setText("0");
                ok();
                const auto cabled=s->data;
                check(!s->solved&&wire::has_cables(cabled)&&
                      !w.findChild<QAction*>("wireFemModes")->isEnabled()&&
                      !w.findChild<QAction*>("wireFemHarmonic")->isEnabled(),"Cable invalidation");
                action("wireFemSolve");
                check(s->solved&&s->solved->cables.size()==10&&!w.findChild<QAction*>("wireFemLoadHistory")->isEnabled(),
                      "Cable solve or invalid linear response");
                double cablePeak=0.;
                for(const auto& v:s->solved->displacement_mm)cablePeak=std::max(cablePeak,std::abs(v[1]));
                check(std::abs(cablePeak-1.53186)<.0001,"Cable deflection");
                action("wireFemDeformation");verifyStress();
                check(s->edge(hanger).points.size()==2,"Cable curvature");
                s->select(true,hanger);
                check(w.state_->text().contains(tr("Taut cable")),"Cable inspection");
                capture("cable-result");
                const auto cableRevision=s->edit.generation;
                action("wireFemCable");ok();
                check(s->edit.generation==cableRevision&&s->solved,"Unchanged cable confirmation");
                action("wireFemCable");
                s->profiles->findChild<QLineEdit*>("wireCableTension")->setText("1250");
                ok();
                check(s->data.sections[hanger].cable_initial_N==1250.,"Cable initial tension");
                action("wireFemCable");
                check(s->profiles->findChild<QLineEdit*>("wireCableTension")->text()=="1250","Initial tension readback");
                s->profiles->findChild<QCheckBox*>("wireCableEnabled")->click();
                ok();
                check(s->data.sections[hanger]==before.sections[hanger],"Restore ordinary section");
                for(int i=0;i<3;++i){w.undo_action_->trigger();flush();}
                check(s->data==before&&!s->solved&&w.findChild<QAction*>("wireFemModes")->isEnabled(),"Undo cables");
                w.redo_action_->trigger();flush();
                check(s->data==cabled,"Redo cables");
                w.undo_action_->trigger();flush();
                check(s->data==before,"Restore study after cable checks");
                action("wireFemMass");
                s->value->pick(0);
                s->value->findChild<QLineEdit*>("wireValue0")->setText("75");
                check(s->data==before,"Point mass changed draft");
                ok();
                const auto weighted=s->data;
                check(weighted.joints[0].mass_kg==75.,"Assign point mass");
                action("wireFemMass");
                s->value->pick(0);
                s->value->findChild<QLineEdit*>("wireValue0")->setText("0");
                ok();
                check(s->data==before,"Clear point mass");
                w.undo_action_->trigger();flush();
                check(s->data==weighted,"Undo point mass removal");
                const auto chooseSpruce=[&]{
                    action("wireFemMaterial");
                    check(s->profiles&&s->profiles->windowTitle()==tr("Member material"),"Material command");
                    s->profiles->select_members({0,1});
                    s->profiles->load_material(QString::fromStdWString(sprucePath.wstring()));
                    auto* axis=s->profiles->findChild<QComboBox*>("wireMaterialAxis");
                    check(axis&&axis->isEnabled(),"Missing directional selector");
                    axis->setCurrentIndex(1);flush();
                    check(s->profiles->material_axis(0)==2&&s->data==weighted,"Directional material draft");
                };
                chooseSpruce();
                capture("material");s->profiles->reject();flush();
                check(s->data==weighted,"Material cancel");
                chooseSpruce();ok();
                const auto assigned=s->data;
                check(assigned.sections[0].material&&assigned.sections[0].material->axis==2&&
                      !assigned.sections[0].material->from_part&&assigned.sections[0].young_MPa==710.&&
                      assigned.sections[1].young_MPa==710.&&assigned.sections[2]==before.sections[2],"Material scope");
                action("wireFemSolve");
                check(bool(s->solved),"Mixed material bridge");
                w.undo_action_->trigger();flush();
                check(s->data==weighted&&!s->solved,"Undo member material");
                w.redo_action_->trigger();flush();
                check(s->data==assigned,"Redo member material");
                for(int i=0;i<2;++i){w.undo_action_->trigger();flush();}
                check(s->data==before,"Restore bridge after material and point mass checks");
                const auto editGravity=[&]{
                    action("wireFemGravity");
                    auto* panel=s->gravity_dialog.data();
                    check(panel&&panel->windowTitle()==tr("Gravity"),"Gravity command");
                    auto* on=panel->findChild<QCheckBox*>("wireGravityEnabled");
                    check(on&&!on->isChecked()&&on->text()==tr("Include self-weight"),"Gravity default");
                    on->click();
                    panel->findChild<QPushButton*>("wireGravityAxis5")->click();
                    auto* el=panel->findChild<QLineEdit*>("wireGravityElevation");
                    check(el->text()==number(-90.),"Gravity axis");
                    el->setText("91");
                    check(!panel->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),"Invalid elevation");
                    panel->findChild<QPushButton*>("wireGravityAxis3")->click();
                    panel->findChild<QPushButton*>("wireGravityMars")->click();
                    panel->findChild<QLineEdit*>("wireGravityAzimuth")->setText("-85");
                    panel->findChild<QLineEdit*>("wireGravityDensity")->setText("2700");
                    el->setText(number(17.5));
                    flush();
                    check(panel->findChild<QLabel*>("wireGravitySummary")->text().contains(" kg")&&s->data==before,
                          "Gravity draft changed study or omitted mass");
                    return panel;
                };
                auto* gravity=editGravity();
                capture("gravity");gravity->reject();flush();
                check(s->data==before,"Gravity cancel");
                editGravity();ok();
                const auto loaded=s->data;
                check(loaded.gravity==document::MemberGravity{true,2700.,3.71,-85.,17.5}&&!s->solved,"Gravity settings");
                action("wireFemSolve");
                check(bool(s->solved),"Gravity calculation");
                const auto revision=s->edit.generation;
                action("wireFemGravity");ok();
                check(s->solved&&s->edit.generation==revision,"Unchanged gravity OK");
                action("wireFemGravity");
                s->gravity_dialog->findChild<QCheckBox*>("wireGravityEnabled")->click();
                ok();
                check(!s->data.gravity.enabled&&!s->solved&&s->data.gravity.azimuth_deg==-85.,"Disable gravity");
                w.undo_action_->trigger();flush();
                check(s->data==loaded,"Restore active gravity");
                w.undo_action_->trigger();flush();
                check(s->data==before,"Undo gravity");
                w.redo_action_->trigger();flush();
                check(s->data==loaded,"Redo gravity");
                w.undo_action_->trigger();flush();
                check(s->data==before,"Restore study after gravity checks");
            }
        }
        const auto noHeat=s->data;
        action("wireFemTemperature");
        check(s->profiles&&s->profiles->thermal(),"Thermal inputs");
        s->profiles->findChild<QCheckBox*>("wireAllTemperatures")->click();
        s->profiles->findChild<QLineEdit*>("wireDeltaT")->setText("40");
        s->profiles->findChild<QLineEdit*>("wireAlpha")->setText("12");ok();
        check(!s->solved&&std::ranges::all_of(s->data.sections,[](const auto& m){
            return m.temperature.delta_K==40&&std::abs(m.temperature.expansion_per_K-12.e-6)<1.e-16;
        }),"Bulk heating");
        check(!s->modes&&!s->harmonics,"Changed study retained modal solution");
        action("wireFemSolve");check(bool(s->solved),"Heated arch bridge");verifyStress();capture("heated");
        s->select(true,1);action("wireFemTemperature");
        s->profiles->findChild<QLineEdit*>("wireDeltaT")->setText("-10");ok();
        check(s->data.sections.at(1).temperature.delta_K==-10&&s->data.sections.at(2).temperature.delta_K==40,
              "Per-member temperature edit");
        w.undo_action_->trigger();flush();
        check(s->data.sections.at(1).temperature.delta_K==40,"Undo temperature edit");
        w.undo_action_->trigger();flush();check(s->data==noHeat,"Undo thermal assignment");
        action("wireFemExit");
        return 0;
    }catch(const std::exception& e){std::cerr<<"Wire FEM: "<<e.what()<<std::endl;return 1;}
}
