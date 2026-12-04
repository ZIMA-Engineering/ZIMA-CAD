static int verify_sketch_reference_retirement_ui(QApplication& application,const std::filesystem::path& parent_directory) {
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    try {
        QTemporaryDir isolated(QString::fromStdString((parent_directory/"reference-retirement-XXXXXX").string()));
        check(isolated.isValid(),"Cannot create isolated reference retirement workspace");
        const auto directory=std::filesystem::u8path(isolated.path().toStdString());
        QSettings config(isolated.filePath("config.ini"),QSettings::IniFormat);config.setValue("Application/Language","en");
        for(const auto* key:{"Uppercase","RemoveDiacritics","ReplaceSpaces"})config.setValue(QString("DocumentNames/")+key,false);
        config.sync();
        for(bool embedded:{false,true})for(bool skeleton:{false,true}) {
            AssemblyWorkspaceWindow window(QString::fromStdString(directory.string()));window.setAttribute(Qt::WA_DontShowOnScreen);
            window.resize(1200,900);window.show();flush();
            const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
                const auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",std::move(args)}}.dump()));
                if(!result.ok)throw std::runtime_error(std::string(command)+": "+result.message);flush();return result.data;
            };
            const std::string source_name=std::string(embedded?"embedded-":"")+(skeleton?"layout_skeleton":"ordinary-source");
            run("new",{{"type","part"},{"name",source_name}});
            const std::string source=run("sketch.create",{{"name","Source"},{"plane","XY"}}).at("sketch");
            run("sketch.rectangle.create",{{"sketch",source},{"first",{-30,20}},{"second",{70,40}}});
            const std::string source_feature=run("feature.create",{{"sketch",source},{"parameters",zima::test::feature_profile_parameters(5)}}).at("container");
            const auto source_document=run("documents").back().at("id").get<std::string>();run("save");
            const auto source_file=directory/(source_name+".prtz");
            const auto source_before=document::PartDocument::load(source_file).serialized();
            const std::string target_name=std::string(embedded?"embedded-":"")+(skeleton?"target-skeleton":"target-ordinary");
            run("new",{{"type","part"},{"name",target_name}});
            const std::string target=run("sketch.create",{{"name","Target"},{"plane","XY"}}).at("sketch");
            std::string target_feature;
            if(embedded) {
                auto parameters=zima::test::feature_profile_parameters(5);parameters["type"]="sketch";
                target_feature=run("feature.create",{{"sketch",target},{"parameters",parameters}}).at("container");
            }
            const auto target_document=run("documents").back().at("id").get<std::string>();run("save");
            const auto target_file=directory/(target_name+".prtz");
            const auto baseline=document::PartDocument::load(target_file);
            run("new",{{"type","assembly"},{"name",target_name+"-assembly"}});
            const std::string source_occurrence=run("component.insert",{{"source",source_document}}).at("occurrence");
            const std::string target_occurrence=run("component.insert",{{"source",target_document}}).at("occurrence");
            const auto source_path=assembly::InstancePath{}.child(source_occurrence).encoded();
            check(window.activate_occurrence_for_test(assembly::InstancePath{}.child(target_occurrence).encoded()),"Cannot activate target Part");flush();
            run("body.activate",{{"body",baseline.body_history.active_body_id()}});
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));check(view,"Reference retirement View is missing");
            const auto properties=[&]() -> QDialog* {
                for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible()&&
                    (embedded?bool(dialog->findChild<QPushButton*>("featureSketchButton")):bool(dynamic_cast<SketchPropertiesDialog*>(dialog))))return dialog;
                return nullptr;
            };
            const auto enter=[&] {
                auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
                for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==(embedded?target_feature:target)&&
                    (*it)->data(0,Qt::UserRole+3)==(embedded?"part-container":"part-sketch")){row=*it;break;}
                check(row,"Reference retirement Sketch Tree row is missing");window.show_tree_item_properties(row);flush();
                auto* button=window.findChild<QPushButton*>(embedded?"featureSketchButton":"sketchOpenButton");check(button,"Reference retirement Sketch button is missing");button->click();flush();
                for(auto* animation:view->findChildren<QVariantAnimation*>())animation->setCurrentTime(animation->duration());
                view->fit_points({{-50,-30,0},{90,60,0}});flush();check(window.active_sketch_for_test(),"Reference retirement Sketch did not open");
            };
            const auto mouse=[&](QPointF pixel,QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons held=Qt::NoButton) {
                QMouseEvent event(type,pixel,QPointF(view->mapToGlobal(pixel.toPoint())),button,held,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();
            };
            const auto insert=[&] {
                auto* action=window.findChild<QAction*>("sketchExternalProfileAction");check(action&&action->isEnabled(),"External profile command is disabled");action->trigger();flush();
                const auto wanted=[&](const auto& c){
                    if(c.kind!=viewer::CandidateKind::Edge||c.owner_id!=source_feature||c.instance_path!=source_path)return false;
                    const auto match=[&](const auto& e){return e.reference.owner_id==c.owner_id&&e.reference.semantic_key==c.semantic_key&&
                        e.reference.instance_path==c.instance_path&&e.points.size()>=2&&std::abs(e.points.front().z)<1e-8&&
                        std::abs(e.points.back().z)<1e-8&&std::abs(e.points.front().x-e.points.back().x)>99;};
                    return std::ranges::any_of(view->mesh().edges,match)||std::ranges::any_of(view->mesh().original_references.edges,match);
                };
                std::optional<QPointF> pixel;
                for(int y=15;y<view->height()-15&&!pixel;y+=3)for(int x=15;x<view->width()-15&&!pixel;x+=3)
                    if(std::ranges::any_of(view->selection_candidates_at({double(x),double(y)}),wanted))pixel=QPointF(x,y);
                check(pixel.has_value(),"Source segment is absent from the external reference picker");mouse(*pixel,QEvent::MouseMove,Qt::NoButton);
                for(unsigned cycle=0;cycle<64;++cycle){const auto candidate=view->offered_candidate();if(candidate&&wanted(*candidate))break;
                    mouse(*pixel,QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);mouse(*pixel,QEvent::MouseButtonRelease,Qt::RightButton);}
                check(view->offered_candidate()&&wanted(*view->offered_candidate()),"External source candidate cycling failed");
                mouse(*pixel,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);mouse(*pixel,QEvent::MouseButtonRelease,Qt::LeftButton);
                const auto* draft=window.active_sketch_for_test();check(draft&&draft->segments.size()==1&&!draft->external_references.empty(),"Mouse reference did not create an exact projected segment");
                return *draft;
            };
            // Sketch Cancel and parent Cancel both discard the same real mouse
            // insertion. Only the final parent OK may create a document edit.
            for(unsigned attempt=0;attempt<3;++attempt) {
                enter();const auto draft=insert();
                window.findChild<QAction*>(attempt==0?"cancelSketchAction":"finishSketchAction")->trigger();flush();
                check(!window.active_sketch_for_test()&&properties(),"Sketch exit did not return to Properties");
                properties()->findChild<QDialogButtonBox*>()->button(attempt==2?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();run("save");
                const auto saved=document::PartDocument::load(target_file);const auto& result=saved.sketches.front();
                if(attempt<2)check(result.serialized()==baseline.sketches.front().serialized(),"Cancel retained temporary geometry or references");
                else {
                    check(result.points==draft.points&&result.segments==draft.segments,"Finishing temporary references moved native geometry");
                    check(skeleton?result.external_references==draft.external_references:result.external_references.empty(),"Skeleton persistence or temporary retirement is incorrect");
                    const auto committed=result.serialized();
                    window.findChild<QAction*>("undoAction")->trigger();flush();run("save");
                    check(document::PartDocument::load(target_file).sketches.front().serialized()==baseline.sketches.front().serialized(),"One Undo did not restore the pre-edit Sketch");
                    window.findChild<QAction*>("redoAction")->trigger();flush();run("save");
                    check(document::PartDocument::load(target_file).sketches.front().serialized()==committed,"Redo did not restore the finalized Sketch");
                    enter();check(window.active_sketch_for_test()->serialized()==committed,"Reopening moved finalized geometry or lost Skeleton references");
                    window.findChild<QAction*>("finishSketchAction")->trigger();flush();
                    check(properties(),"Unchanged Sketch did not return to Properties");properties()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();run("save");
                    check(document::PartDocument::load(target_file).sketches.front().serialized()==committed,"Unchanged OK changed finalized geometry");
                    window.findChild<QAction*>("undoAction")->trigger();flush();run("save");
                    check(document::PartDocument::load(target_file).sketches.front().serialized()==baseline.sketches.front().serialized(),"Unchanged OK created an Undo transaction");
                    window.findChild<QAction*>("redoAction")->trigger();flush();
                    enter();
                    const auto point_id=window.active_sketch_for_test()->segments.front().first_point_id;
                    for(unsigned drag=0;drag<3;++drag) {
                        const auto before=*window.active_sketch_for_test()->find_point(point_id);
                        const auto local=[&](QPointF pixel){const auto ray=view->ray_at(pixel);check(ray.has_value(),"Retired profile ray missing");
                            const auto p=window.active_sketch_for_test()->intersect_ray(ray->first,ray->second);check(p.has_value(),"Retired profile plane missing");return *p;};
                        const auto a=local({0,0}),b=local({100,0}),c=local({0,100});
                        const double ux=(b[0]-a[0])/100,uy=(b[1]-a[1])/100,vx=(c[0]-a[0])/100,vy=(c[1]-a[1])/100,det=ux*vy-uy*vx;
                        const auto screen=[&](double x,double y){return QPointF(((x-a[0])*vy-(y-a[1])*vx)/det,(ux*(y-a[1])-uy*(x-a[0]))/det);};
                        const auto from=screen(before.x,before.y),to=screen(before.x+5,before.y+2);
                        view->clear_selection();flush();mouse(from,QEvent::MouseMove,Qt::NoButton);
                        mouse(from,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
                        mouse(to,QEvent::MouseMove,Qt::NoButton,Qt::LeftButton);mouse(to,QEvent::MouseButtonRelease,Qt::LeftButton);
                        const auto after=*window.active_sketch_for_test()->find_point(point_id);
                        const auto moved=std::hypot(after.x-before.x,after.y-before.y);
                        check(skeleton?moved<1e-8:moved>1e-5,"Retired profile did not become editable or Skeleton projection escaped its source");
                        window.active_sketch_for_test()->validate();
                    }
                    window.findChild<QAction*>("cancelSketchAction")->trigger();flush();
                    check(properties(),"Drag cancellation did not return to Properties");properties()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();run("save");
                    check(document::PartDocument::load(target_file).sketches.front().serialized()==committed,"Drag Cancel changed committed geometry");
                }
            }
            check(document::PartDocument::load(source_file).serialized()==source_before,"Reference editing modified the read-only source file");
        }
        std::cout<<"Temporary/Skeleton Sketch references GUI: real external-profile mouse selection, Sketch/parent Cancel, OK, repeated drags, native reopen and one-step Undo/Redo passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
