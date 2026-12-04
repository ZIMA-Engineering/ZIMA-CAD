int verify_form_point_end_ui(QApplication& application,const std::filesystem::path& directory) {
    using namespace zima;
    try {
        const auto check=[](bool value,const char* message){if(!value)throw std::runtime_error(message);};
        const bool native=qEnvironmentVariableIsSet("ZIMA_VERIFY_FORM_POINT_END_NATIVE_ONLY");
        for(int variant=0;variant<(native?4:1);++variant) {
        const auto source=std::filesystem::u8path(qEnvironmentVariable("ZIMA_VERIFY_FORM_POINT_END_DOCUMENT").toStdString());
        const auto path=directory/("form-point-end-"+std::to_string(variant)+".prtz");
        std::vector<kernel::BodyResult> cached;
        auto original=native?document::PartDocument::create_default():document::PartDocument::load(source,&cached);
        std::string target_owner,target_key;
        if(native) {
            document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Point targets"));
            if(variant==0) {
                auto point=document::PartDocument::create_construction(document::ConstructionKind::Point);
                point.origin={13,4,7};target_owner=point.container_origin.id;
                original.constructions.push_back(point);graph.insert({document::PartHistoryKind::Construction,point.id});
            } else if(variant==1) {
                auto sketch=sketcher::Sketch::create_default();
                auto point=document::PartDocument::create_feature_container(sketch.id);
                point.feature.type=document::FeatureType::Point;point.placement.x=13;point.placement.y=4;point.placement.z=7;
                sketch.owner_container_id=point.id;target_owner=point.id;
                original.history.push_back(point);original.sketches.push_back(sketch);
                graph.insert({document::PartHistoryKind::Feature,point.id});
            } else {
                auto sketch=sketcher::Sketch::create_default();static_cast<void>(sketch.add_rectangle(13,4,15,6));
                auto solid=document::PartDocument::create_feature_container(sketch.id);solid.feature.sides[0].length=7;
                sketch.owner_container_id=solid.id;target_owner=solid.id;
                original.history.push_back(solid);original.sketches.push_back(sketch);
                graph.insert({document::PartHistoryKind::Feature,solid.id});
            }
            target_key="point";
            auto profile=sketcher::Sketch::create_default();static_cast<void>(profile.add_circle(0,0,2));
            auto surface=document::PartDocument::create_feature_container(profile.id);
            surface.feature.result_type=document::ProfileResultType::Surface;surface.feature.sides[0].length=3;
            profile.owner_container_id=surface.id;original.history.push_back(surface);original.sketches.push_back(profile);
            graph.insert({document::PartHistoryKind::Feature,surface.id});original.set_body_history(graph);
            original.resolve_constructions();cached=kernel::OcctKernel{}.evaluate_history(original.kernel_operations());
            if(variant>=2) {
                const auto& points=cached.back().mesh.original_references.points;
                const auto point=std::ranges::find_if(points,[&](const auto& p){return p.reference.owner_id==target_owner&&std::abs(p.position.z-7.)<1e-8;});
                check(point!=points.end(),"Native body target vertex was not published");target_key=point->reference.semantic_key;
            }
        } else {
            const auto& cut=original.sketches.front();const auto stop=std::ranges::find_if(cut.points,[](const auto& p){return p.y>0;});
            check(stop!=cut.points.end(),"Point end fixture lacks positive stop point");target_owner=cut.id;target_key="point:"+stop->id;
        }
        original.save(path,cached);const auto before=document::PartDocument::load(path).serialized();
        const auto shape=std::ranges::find_if(original.history,[](const auto& f){return f.feature_kind==document::FeatureKind::Feature&&f.feature.result_type==document::ProfileResultType::Surface;});
        check(shape!=original.history.end(),"Point end fixture has no surface Feature");
        app::AssemblyWorkspaceWindow window(QString::fromStdString(directory.string()));window.resize(1200,900);window.show();
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        auto display_path=path;std::string active_path;
        if(variant==3) {
            auto group=assembly::AssemblyDocument::create_default();
            auto active=assembly::AssemblyDocument::create_part_occurrence("Active source",original.document_id,path,cached.back());
            active.placement={4,-2,5,0,23,0};
            auto other=assembly::AssemblyDocument::create_part_occurrence("Passive source",original.document_id,path,cached.back());
            other.placement.x=40;
            active_path=assembly::InstancePath{}.child(active.occurrence_id).encoded();
            group.components={active,other};group.synchronize_history();display_path=directory/"form-point-owner.asmz";group.save(display_path);
        }
        check(window.open_document_path(QString::fromStdString(display_path.string())),"Point end fixture open failed");flush();
        if(!active_path.empty()) {
            check(window.execute_console_command(QString::fromStdString("component.activate "+active_path)).ok,"Point target Part activation failed");flush();
        }
        check(activate_test_body(application,window,original.body_history.owner(shape->id)->scope.id),"Point end Body activation failed");
        const auto open=[&]()->app::PrimitivePropertiesDialog* {
            auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
            for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==shape->id) {
                bool owned=active_path.empty();
                for(auto* parent=*i;parent&&!owned;parent=parent->parent())owned=parent->data(0,Qt::UserRole+1).toString().toStdString()==active_path;
                if(owned){row=*i;break;}
            }
            check(row,"Point end Feature row missing");window.show_tree_item_properties(row);flush();
            for(auto* widget:window.findChildren<QDialog*>())if(auto* dialog=dynamic_cast<app::PrimitivePropertiesDialog*>(widget);dialog&&dialog->isVisible())return dialog;
            throw std::runtime_error("Point end Properties missing");
        };
        auto* dialog=open();auto* ending=dialog->findChild<QComboBox*>("featureSideEnd0");check(ending,"Point end extent control missing");
        ending->setCurrentIndex(0);flush();ending->setCurrentIndex(1);flush();
        check(dialog->allows_point_end_target(),"Up to did not activate point entry");
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());check(view,"Point end View missing");
        const auto contract=view->selection_contract();check(std::ranges::find(contract,native?viewer::CandidateKind::Vertex:viewer::CandidateKind::SketchPoint)!=contract.end(),"Up to did not arm native point picking");
        QCursor::setPos(window.mapToGlobal(QPoint(5,5)));QEventLoop settle;QTimer::singleShot(950,&settle,&QEventLoop::quit);settle.exec();flush();
        std::optional<QPointF> hit;
        for(int y=8;y<view->height()-8&&!hit;y+=2)for(int x=8;x<view->width()-8;x+=2){const auto c=view->selection_candidates_at({double(x),double(y)});
            check(std::ranges::none_of(c,[&](const auto& candidate){return candidate.kind==viewer::CandidateKind::Vertex&&candidate.instance_path!=active_path;}),"Point target picker offered a passive occurrence vertex");
            if(!c.empty()&&c.front().owner_id==target_owner&&c.front().semantic_key==target_key&&c.front().instance_path==active_path){hit=QPointF(x,y);break;}}
        check(hit.has_value(),"Earlier Sketch point has no Up to mouse candidate");
        const auto mouse=[&](QEvent::Type type,Qt::MouseButton button){QMouseEvent e(type,*hit,QPointF(view->mapToGlobal(hit->toPoint())),button,type==QEvent::MouseButtonRelease?Qt::NoButton:button,Qt::NoModifier);QApplication::sendEvent(view,&e);flush();};
        mouse(QEvent::MouseMove,Qt::NoButton);mouse(QEvent::MouseButtonPress,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,Qt::LeftButton);
        const auto pending=dialog->pending_value();check(!pending.feature.sides[0].targets.empty()&&pending.feature.sides[0].targets.front().kind==document::EndTargetKind::Point&&pending.feature.sides[0].targets.front().reference.owner_id==target_owner&&pending.feature.sides[0].targets.front().reference.semantic_key==target_key,"Actual point click did not set extrusion target");
        check(pending.feature.sides[0].targets.size()==1&&!dialog->allows_face_end_target()&&pending.feature.sides[0].targets.front().reference.instance_path.empty(),"Point selection retained face entry or persisted an occurrence in the local Part reference");
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        check(document::PartDocument::load(path).serialized()==before,"Point end Cancel modified the saved document");
        dialog=open();ending=dialog->findChild<QComboBox*>("featureSideEnd0");ending->setCurrentIndex(1);flush();
        mouse(QEvent::MouseMove,Qt::NoButton);mouse(QEvent::MouseButtonPress,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,Qt::LeftButton);
        check(!dialog->pending_value().feature.sides[0].targets.empty(),"Repeated point entry failed");
        QPointer<QDialog> committed_dialog=dialog;dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(!committed_dialog||!committed_dialog->isVisible(),"Point end OK did not commit");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        const auto committed=document::PartDocument::load(path);check(committed.find_container(shape->id)->feature.sides[0].targets.front().kind==document::EndTargetKind::Point,"GUI point end did not survive native save");
        window.findChild<QAction*>("undoAction")->trigger();flush();window.findChild<QAction*>("redoAction")->trigger();flush();
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        check(document::PartDocument::load(path).find_container(shape->id)->feature.sides[0].targets.front().reference.semantic_key==target_key,"GUI point end Undo/Redo lost source identity");
        const auto unchanged=document::PartDocument::load(path).serialized();
        const auto calls=kernel::body_calculation_count.load();const auto document_state=window.execute_console_command("documents").data;
        QElapsedTimer opening;opening.start();dialog=open();static_cast<void>(view->grabFramebuffer());const auto open_ms=opening.nsecsElapsed()/1e6;
        QEventLoop quiet;QTimer::singleShot(600,&quiet,&QEventLoop::quit);quiet.exec();flush();
        check(kernel::body_calculation_count.load()==calls,"Opening unchanged point-target Properties recalculated material");
        QElapsedTimer closing;closing.start();dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        static_cast<void>(view->grabFramebuffer());const auto close_ms=closing.nsecsElapsed()/1e6;
        check(kernel::body_calculation_count.load()==calls&&window.execute_console_command("documents").data==document_state,"Unchanged point-target OK calculated or created a document transaction");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        check(document::PartDocument::load(path).serialized()==unchanged,"Unchanged point-target OK altered the native definition");
        std::cout<<"Point end unchanged Properties variant="<<variant<<" open_ms="<<open_ms<<" close_ms="<<close_ms<<" calculations=0\n";
        std::cout<<"Point end Properties variant="<<variant<<": automatic reference activation, actual native point click, Cancel/OK, native save and Undo/Redo passed\n";
        }
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
