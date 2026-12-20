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
        auto click=[&](V p){
            const auto base=view->ray_at({0,0})->first;
            const auto component=[&](QPointF pixel){
                auto q=view->ray_at(pixel)->first;
                V d{q.x-base.x,q.y-base.y,q.z-base.z};
                return 100*((p.x-base.x)*d.x+(p.y-base.y)*d.y+(p.z-base.z)*d.z)/(d.x*d.x+d.y*d.y+d.z*d.z);
            };
            std::optional<QPointF> pos=QPointF(component({100,0}),component({0,100}));
            if(qEnvironmentVariableIsSet("ZIMA_WIRE_CAPTURE")){
                std::cerr<<"pick "<<pos->x()<<","<<pos->y();
                for(auto& c:view->selection_candidates_at(*pos))std::cerr<<" "<<int(c.kind)<<":"<<c.owner_id<<"@"<<c.instance_path;
                std::cerr<<std::endl;
            }
            check(bool(pos)&&view->rect().contains(pos->toPoint()),"Pick outside the view");
            for(auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
                QMouseEvent event(type,*pos,view->mapToGlobal(*pos),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                    type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(view,&event);flush();
            }
        };
        auto mid=[](V a,V b){return V{(a.x+b.x)*.5,(a.y+b.y)*.5,(a.z+b.z)*.5};};
        const auto root=std::filesystem::path(QFileInfo(__FILE__).absolutePath().toStdWString())/"../..";
        auto p=document::PartDocument::load(root/"examples/fem/Warren-12m.prtz");
        auto bridge=p.sketch_truss;
        p.sketch_truss.reset();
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
        auto s=launch(file);
        const auto id=s->root;
        check(s->sources,"No source selector");
        const auto calls=kernel::body_calculation_count.load();
        const auto input=wire::sketches(w.workspace_,id,wire::occurrences(w.workspace_,id).at(0));
        auto line=input.at(0).lines.at(0);
        auto pick=mid(line.a,line.b);
        auto* items=s->sources->findChild<QTreeWidget*>("wireFemSketches");
        auto* level=s->sources->findChild<QComboBox*>("wireFemLevel");
        auto* item=items->topLevelItem(0);
        capture("sources");
        click(pick);
        check(item->checkState(0)==Qt::PartiallyChecked,"Part sketch click");capture("selected");
        level->setCurrentIndex(level->findData(1));click(pick);
        check(item->checkState(0)==Qt::Checked,"Whole body click");click(pick);
        check(item->checkState(0)==Qt::Unchecked,"Body toggle");
        click(pick);
        s->sources->findChild<QCheckBox*>("wireFemRigid")->setChecked(true);
        ok();
        check(active(w)&&s->data.frame&&s->mesh.nodes.size()==13,"Create sketch-only 3D frame");
        auto node=s->point(0);auto end=s->point(2);
        action("wireFemSupport");
        click(end);
        check(s->value&&s->value->index==2,"Initial support pick");
        click(node);
        check(s->value&&s->value->index==0,"Replace node");
        check(stop_pick(w),"Short middle click");
        click(end);
        check(s->value->index==0,"Stopped input must preserve its reference");
        for(int i=0;i<6;++i)s->value->findChild<QCheckBox*>(QString("wireFix%1").arg(i))->setChecked(true);
        ok();
        check(s->data.joints[0].rotation.fixed_rotation[2],"Rotation restraint");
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
        const auto& m=s->mesh.members.at(0);auto member=mid(s->point(m.a),s->point(m.b));
        action("wireFemSection");click(member);
        check(s->value&&s->value->index==0,"Member pick");
        field(1)->setText("200");capture("section");ok();
        check(s->data.sections.at(0).area_mm2==200,"Section edit");
        action("wireFemSolve");
        check(s->solved&&std::abs(s->solved->reaction_N[0][1]-450)<1e-4,"Frame equilibrium");
        capture("result");
        const auto rev=s->edit.generation;
        action("wireFemSection");click(member);ok();
        check(s->solved&&s->edit.generation==rev,"Unchanged OK invalidated results");
        check(calls==kernel::body_calculation_count.load(),"Solid calculation in wire mode");
        auto stored=directory/"WireSaved.prtz";
        w.workspace_.open_part(id)->session.document().save(stored);
        check(document::PartDocument::load(stored).sketch_truss==s->data,"Part readback");
        action("wireFemExit");check(!active(w),"Exit wire mode");
        action("wireFemCreateAction");
        check(active(w)&&w.wire_fem_->state_->data==s->data,"Reopen saved study");
        action("wireFemTable");check(w.properties_dialog_,"Advanced table");
        w.properties_dialog_->reject();flush();
        check(active(w)&&w.wire_fem_->state_->data==s->data,"Table Cancel changed data");
        action("wireFemExit");
        check(wire::commit(w.workspace_,wire::prepare(w.workspace_,id),bridge),"Example setup");
        action("wireFemCreateAction");action("wireFemSolve");
        s=w.wire_fem_->state_;
        check(s->solved&&std::abs(s->solved->reaction_N[0][1]-25000.)<1e-4,"Warren bridge equilibrium");
        const auto& edges=view->mesh().edges;
        check(std::ranges::count_if(edges,[](const auto& e){
            return e.reference.semantic_key=="fem:region:wire:member"&&!e.color.empty();})==23,"Missing member strokes");
        capture("bridge");
        const auto example=s->edit.generation;
        const auto before=kernel::body_calculation_count.load();
        auto settings=ApplicationSettings::load(tmp.path());
        for(const auto* theme:{"light","dark","light"}){
            settings.theme=QString::fromLatin1(theme);
            apply_application_appearance(app,settings);flush();
            check((view->palette().color(QPalette::Window).lightness()>=128)==(settings.theme=="light"),"Stale palette");
            check(w.wire_fem_->state_==s&&s->solved&&s->edit.generation==example&&
                kernel::body_calculation_count.load()==before,"Theme change affected study");
            capture(settings.theme);
        }
        settings.theme="dark";apply_application_appearance(app,settings);flush();
        action("wireFemForce");click(s->point(1));
        check(s->value->index==1&&field(1)->text()=="-10000","Missing force");
        s->value->pick(-1);
        check(!s->value->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),"Empty reference accepts input");
        s->value->reject();flush();
        check(s->edit.generation==example&&s->solved,"Cancel lost the solution");
        action("wireFemExit");
        auto a=assembly::AssemblyDocument::create_default();
        a.components.push_back(assembly::AssemblyDocument::create_part_occurrence(p.name,p.document_id,file,document::component_source(p,{})));
        auto copy=assembly::AssemblyDocument::create_part_occurrence("Copy",p.document_id,file,document::component_source(p,{}));
        copy.placement.y=3000;
        a.components.push_back(copy);
        const auto afile=directory/"WireAssembly.asmz";
        a.save(afile);
        s=launch(afile);
        check(s->sources,"Missing assembly sources");
        items=s->sources->findChild<QTreeWidget*>("wireFemSketches");
        check(items->topLevelItemCount()==2,"Assembly occurrences");
        click(pick);
        check(items->topLevelItem(0)->checkState(0)==Qt::Checked,"Assembly part click");
        auto shifted=pick;shifted.y+=3000;
        click(shifted);
        check(items->topLevelItem(1)->checkState(0)==Qt::Checked,"Pick second occurrence");
        level=s->sources->findChild<QComboBox*>("wireFemLevel");
        level->setCurrentIndex(level->findData(2));click(pick);
        check(items->topLevelItem(0)->checkState(0)==Qt::PartiallyChecked&&
              items->topLevelItem(1)->checkState(0)==Qt::Checked,"Independent sketch in occurrence");
        level->setCurrentIndex(level->findData(1));click(pick);click(pick);
        check(items->topLevelItem(0)->checkState(0)==Qt::Unchecked,"Assembly body choice");
        ok();
        check(s->mesh.nodes.size()==13&&std::abs(s->point(0).y-3000)<1e-6,"Assembly placement");
        end.y+=3000;
        check(active(w)&&!s->data.frame&&!s->data.sketches.at(0).occurrence.empty(),"Missing assembly binding");
        action("wireFemForce");click(end);check(s->value->index==2,"Assembly node");
        field(1)->setText("-350");ok();
        auto out=directory/"WireSaved.asmz";
        w.workspace_.open_assembly(s->root)->session.document().save(out);
        check(assembly::AssemblyDocument::load(out).sketch_truss==s->data,"Assembly readback");
        check(w.workspace_.open_part(id)->session.document().sketch_truss==bridge,"Changed source part");
        action("wireFemExit");
        return 0;
    }catch(const std::exception& e){std::cerr<<"Wire FEM: "<<e.what()<<std::endl;return 1;}
}
