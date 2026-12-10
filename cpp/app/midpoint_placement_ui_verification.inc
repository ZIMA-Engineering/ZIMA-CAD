int verify_midpoint_placement_ui(QApplication& application,const std::filesystem::path& directory) {
    using namespace zima;
    std::cout.setf(std::ios::unitbuf);
    try {
        const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        for(bool native_sketch:{false,true}) {
            auto part=document::PartDocument::create_default();
            auto source=zima::test::rectangular_feature(part,{80,40,20});
            if(native_sketch) {
                auto sketch=sketcher::Sketch::create_default();static_cast<void>(sketch.add_segment(-40,0,40,0));
                source=document::PartDocument::create_feature_container(sketch.id);source.feature.type=document::FeatureType::Sketch;
                sketch.owner_container_id=source.id;part.sketches.push_back(sketch);
            }
            part.history={source};document::BodyHistoryGraph graph;const auto body=graph.create_body("Midpoint support");
            graph.insert({document::PartHistoryKind::Feature,source.id});part.set_body_history(graph);
            kernel::OcctKernel engine;const auto calculated=workspace::calculate_part_with_resolved_references(engine,part);
            const auto file=directory/(native_sketch?"sketch-midpoint.prtz":"solid-midpoint.prtz");part.save(file,calculated);
            app::AssemblyWorkspaceWindow window(QString::fromStdString(directory.string()));
            window.setAttribute(Qt::WA_DontShowOnScreen);window.resize(1200,900);window.show();
            check(window.open_document_path(QString::fromStdString(file.string())),"Cannot open midpoint fixture");flush();
            check(activate_test_body(application,window,body),"Cannot activate midpoint fixture Body");flush();
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));check(view,"Midpoint View absent");
            const auto find_dialog=[&]() -> app::PrimitivePropertiesDialog* {
                for(auto* d:window.findChildren<QDialog*>())if(auto* p=dynamic_cast<app::PrimitivePropertiesDialog*>(d);p&&p->isVisible())return p;
                return nullptr;
            };
            auto* action=window.findChild<QAction*>("featureShortcut0Action");check(action&&action->isEnabled(),"Point unavailable");
            action->trigger();flush();auto* dialog=find_dialog();check(dialog,"Point Properties absent");
            view->fit_all();flush();
            std::optional<QPointF> hit;std::string key,owner;kernel::Vec3 expected;
            for(int y=15;y<view->height()-15&&!hit;y+=3)for(int x=15;x<view->width()-15&&!hit;x+=3) {
                const QPointF pixel(x,y);const auto offers=view->selection_candidates_at(pixel);
                const auto it=std::ranges::find_if(offers,[](const auto& c){return c.semantic_key.starts_with(kernel::edge_midpoint_prefix);});
                if(it==offers.end())continue;
                const auto point=kernel::find_edge_midpoint(view->mesh().original_references,
                    kernel::VertexReference{it->owner_id,it->semantic_key,it->instance_path});
                if(!point)continue;
                hit=pixel;key=it->semantic_key;owner=it->owner_id;expected=point->position;
            }
            check(hit.has_value(),"Common picker does not offer exact midpoint");
            const auto mouse=[&](QEvent::Type type,Qt::MouseButton button) {
                QMouseEvent event(type,*hit,QPointF(view->mapToGlobal(hit->toPoint())),button,
                    type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(view,&event);flush();
            };
            mouse(QEvent::MouseMove,Qt::NoButton);
            for(int n=0;n<32&&(!view->offered_candidate()||view->offered_candidate()->semantic_key!=key);++n)
                mouse(QEvent::MouseButtonPress,Qt::RightButton);
            check(view->offered_candidate()&&view->offered_candidate()->semantic_key==key,"Midpoint cycling failed");
            const auto count=kernel::body_calculation_count.load();
            mouse(QEvent::MouseButtonPress,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,Qt::LeftButton);
            const auto pending=dialog->pending_value();
            if(pending.placement.references.size()!=1||pending.placement.references.front().semantic_key!=key) {
                std::cerr<<"Expected midpoint "<<owner<<" / "<<key<<"; actual="<<pending.placement.references.size()<<'\n';
                for(const auto& ref:pending.placement.references)std::cerr<<ref.owner_id<<" / "<<ref.semantic_key<<'\n';
                for(auto* label:window.findChildren<QLabel*>())if(!label->text().isEmpty()&&label->isVisible())std::cerr<<"Label "<<label->objectName().toStdString()<<": "<<label->text().toStdString()<<'\n';
            }
            check(pending.placement.references.size()==1&&pending.placement.references[0].semantic_key==key&&
                pending.placement.references[0].owner_id==owner,"Click did not retain midpoint identity");
            check(std::hypot(pending.placement.x-expected.x,pending.placement.y-expected.y,pending.placement.z-expected.z)<1e-8,
                "Click placed container away from exact midpoint");
            check(kernel::body_calculation_count.load()==count,"Midpoint click calculated a solid");
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!find_dialog(),"Midpoint Point failed to commit");
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            auto saved=document::PartDocument::load(file);check(saved.history.back().placement.references==pending.placement.references,
                "Saved Point lost midpoint");
            auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
            for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==pending.id){row=*i;break;}
            check(row,"Saved midpoint Point has no Tree row");window.show_tree_item_properties(row);flush();dialog=find_dialog();
            check(dialog&&dialog->pending_value().placement.references==pending.placement.references,"Reopened Properties lost midpoint");
            const auto unchanged_count=kernel::body_calculation_count.load();
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(kernel::body_calculation_count.load()==unchanged_count,"Unchanged midpoint OK recalculated");
            row=nullptr;for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==pending.id){row=*i;break;}
            check(row,"Point Tree row missing after confirmation");
            window.show_tree_item_properties(row);flush();dialog=find_dialog();check(dialog,"Cannot reopen Point for Cancel");
            dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            check(!find_dialog(),"Midpoint Cancel did not close Properties");
            for(const auto& offer:view->selection_candidates_at(*hit))check(!offer.semantic_key.starts_with(kernel::edge_midpoint_prefix),
                "Placement-only midpoint leaked into ordinary selection");
            std::cout<<"Midpoint GUI "<<(native_sketch?"Sketch":"solid")<<": click, cycle, save, reopen, unchanged OK and Cancel passed\n";
            if(!native_sketch) {
                auto* mirror_action=window.findChild<QAction*>("mirrorAction");
                check(mirror_action&&mirror_action->isEnabled(),"Mirror command unavailable for midpoint test");
                mirror_action->trigger();flush();
                auto* mirror=dynamic_cast<app::DerivedCopyDialog*>(window.findChild<QDialog*>("mirrorDialog"));
                check(mirror,"Mirror Properties missing");mirror->set_source(source.id,"Source");
                mirror->request_placement(0);flush();view->fit_all();flush();
                hit.reset();
                for(int y=15;y<view->height()-15&&!hit;y+=3)for(int x=15;x<view->width()-15&&!hit;x+=3) {
                    const QPointF pixel(x,y);const auto offers=view->selection_candidates_at(pixel);
                    const auto found=std::ranges::find_if(offers,[&](const auto& c){return c.owner_id==source.id&&c.semantic_key==key;});
                    if(found!=offers.end())hit=pixel;
                }
                check(hit.has_value(),"Mirror placement does not offer the original segment midpoint");
                mouse(QEvent::MouseMove,Qt::NoButton);
                for(int i=0;i<32&&(!view->offered_candidate()||view->offered_candidate()->semantic_key!=key);++i)
                    mouse(QEvent::MouseButtonPress,Qt::RightButton);
                check(view->offered_candidate()&&view->offered_candidate()->semantic_key==key,"Mirror midpoint cycling failed");
                const auto mirror_calls=kernel::body_calculation_count.load();
                mouse(QEvent::MouseButtonPress,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,Qt::LeftButton);
                check(mirror->pending.placement.references.size()==1&&mirror->pending.placement.references[0].semantic_key==key,
                    "Mirror did not retain the associative midpoint");
                check(std::hypot(mirror->pending.placement.x-expected.x,mirror->pending.placement.y-expected.y,
                    mirror->pending.placement.z-expected.z)<1e-8,"Mirror container is not at the exact midpoint");
                check(kernel::body_calculation_count.load()==mirror_calls,"Mirror midpoint selection calculated material");
                const auto mirror_id=mirror->pending.id;
                mirror->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                check(!window.findChild<QDialog*>("mirrorDialog"),"Midpoint Mirror did not commit");
                window.findChild<QAction*>("undoAction")->trigger();flush();window.findChild<QAction*>("redoAction")->trigger();flush();
                window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
                const auto mirror_saved=document::PartDocument::load(file);const auto* saved=mirror_saved.find_container(mirror_id);
                check(saved&&saved->placement.references.size()==1&&saved->placement.references[0].semantic_key==key&&
                    saved->placement.reference_valid&&saved->derived_copy.reference_valid,"Mirror midpoint lost after Undo/Redo/save/reopen");
                std::cout<<"Midpoint Mirror GUI: shared entry, mouse cycle/click, exact position, no selection calculation, OK, Undo/Redo and reopen passed\n";
            }
        }
        return 0;
    }catch(const std::exception& e){std::cerr<<"Midpoint GUI: "<<e.what()<<'\n';return 1;}
}

int verify_plane_rollback_document_ui(QApplication& application,const std::filesystem::path& directory) {
    using namespace zima;
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto source=qEnvironmentVariable("ZIMA_VERIFY_PLANE_ROLLBACK_DOCUMENT").toStdString();
    const auto file=directory/"plane-rollback-copy.prtz";
    std::filesystem::copy_file(source,file,std::filesystem::copy_options::overwrite_existing);
    const auto original=document::PartDocument::load(file);
    const auto plane=std::ranges::find_if(original.history,[](const auto& h){return h.feature_kind==document::FeatureKind::Feature&&h.feature.type==document::FeatureType::Plane;});
    if(!verify(plane!=original.history.end(),"Plane fixture has no native Plane"))return 1;
    app::AssemblyWorkspaceWindow window(QString::fromStdString(directory.string()));window.setAttribute(Qt::WA_DontShowOnScreen);window.resize(1200,900);window.show();
    if(!verify(window.open_document_path(QString::fromStdString(file.string())),"Cannot open Plane fixture"))return 1;
    application.processEvents();auto* tree=window.findChild<QTreeWidget*>("documentTree");
    auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));
    QTreeWidgetItem* row{};for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==plane->id){row=*i;break;}
    if(!verify(row&&view,"Plane fixture Tree/View unavailable"))return 1;
    const auto before=view->mesh().triangles.size();
    window.show_tree_item_properties(row);application.processEvents();
    auto* dialog=dynamic_cast<app::PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));
    if(!verify(dialog&&dialog->isVisible(),"Plane Properties absent"))return 1;
    const auto input=view->mesh().triangles.size();
    if(!verify(input>1000,"Plane Properties displayed only the partial Hole packet"))return 1;
    dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    std::cout<<"Plane counts final="<<before<<" input="<<input<<" restored="<<view->mesh().triangles.size()<<std::endl;
    if(!verify(view->mesh().triangles.size()==before,"Plane Cancel did not restore full history"))return 1;
    const auto count=kernel::body_calculation_count.load();
    row=nullptr;for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==plane->id){row=*i;break;}
    if(!verify(row,"Plane Tree row missing after Cancel"))return 1;
    window.show_tree_item_properties(row);application.processEvents();
    dialog=dynamic_cast<app::PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));
    if(!verify(dialog&&dialog->isVisible(),"Plane Properties cannot reopen"))return 1;
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    if(!verify(kernel::body_calculation_count.load()==count,"Warm Plane Properties/unchanged OK recalculated"))return 1;
    std::cout<<"Plane Properties actual document: final="<<before<<" input="<<input<<"; Cancel and unchanged OK passed\n";return 0;
}
