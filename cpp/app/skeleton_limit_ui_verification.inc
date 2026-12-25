static int verify_skeleton_limit_ui(QApplication& application,const std::filesystem::path& directory) {
    using namespace zima;
    const auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    try {
        kernel::OcctKernel kernel;
        const auto make_part=[&](double half_x,double half_y,double height) {
            auto part=document::PartDocument::create_default();auto sketch=sketcher::Sketch::create_default();sketch.plane_auto=false;
            static_cast<void>(sketch.add_rectangle(-half_x,-half_y,half_x,half_y));
            auto feature=document::PartDocument::create_feature_container(sketch.id);feature.feature.sides[0].length=height;
            sketch.owner_container_id=feature.id;part.history={feature};part.sketches={sketch};document::BodyHistoryGraph graph;
            static_cast<void>(graph.create_body("Skeleton limit test"));graph.insert({document::PartHistoryKind::Feature,feature.id});
            part.set_body_history(graph);part.resolve_constructions();return part;
        };
        for(const bool feature_sketch:{false,true}) {
            auto part=document::PartDocument::create_default();
            auto sketch=sketcher::Sketch::create_default();sketch.plane_auto=feature_sketch;
            static_cast<void>(sketch.add_rectangle(-10,-8,10,8));
            auto owner=feature_sketch?document::PartDocument::create_feature_container(sketch.id)
                :document::PartDocument::create_sketch_container();
            sketch.owner_container_id=owner.id;
            if(feature_sketch) {
                owner.feature.type=document::FeatureType::Sketch;
                auto dimension=sketch.create_segment_dimension(sketch.segments.front().id,sketcher::DimensionKind::DistanceX);
                sketch.apply_dimension(dimension);
                check(sketch.set_dimension_placement(dimension.id,0,-12),"Cannot position layout dimension");
            }
            auto points=sketcher::Sketch::create_default();points.plane_auto=false;
            for(double x:{-10.,10.})for(double y:{-8.,8.})static_cast<void>(points.add_point(x,y));
            const bool repair=qEnvironmentVariableIsSet("ZIMA_VERIFY_SKELETON_REPAIR");
            if(repair) {
                auto lost=sketcher::Sketch::create_external_reference(sketcher::ExternalReferenceKind::Point);
                lost.source_document_id=part.document_id;lost.source_owner_id=sketch.id;
                lost.source_semantic_key="point:removed";lost.broken=true;lost.cached_points={{-7.,5.}};
                points.add_external_reference(std::move(lost));
            }
            auto sweep=document::PartDocument::create_feature_container(points.id);points.owner_container_id=sweep.id;
            sweep.feature.result_type=document::ProfileResultType::Curves;sweep.feature.sides[0].length=40;
            part.history={owner,sweep};part.sketches={sketch,points};
            document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Layout"));
            for(const auto& item:part.history)graph.insert({document::PartHistoryKind::Feature,item.id});
            part.set_body_history(graph);part.resolve_constructions();
            const auto part_file=directory/(feature_sketch?"feature_SKELETON.prtz":"layout_SKELETON.prtz");
            const auto cache=workspace::calculate_part_with_resolved_references(kernel,part);
            part.save(part_file,cache);
            auto top=assembly::AssemblyDocument::create_default();
            auto source=document::component_source(part,cache);
            auto occurrence=assembly::AssemblyDocument::create_part_occurrence("Layout",part.document_id,part_file,source);
            occurrence.placement.x=25;top.components={occurrence};
            const auto path=assembly::InstancePath{}.child(occurrence.occurrence_id).encoded();
            const auto file=directory/(feature_sketch?"feature-preview.asmz":"layout-preview.asmz");top.save(file);
            app::AssemblyWorkspaceWindow window(QString::fromStdWString(directory.wstring()));
            window.setAttribute(Qt::WA_DontShowOnScreen);window.resize(1400,1000);window.show();flush();
            check(window.open_document_path(QString::fromStdWString(file.wstring())),"Cannot open layout");flush();
            const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
                auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",args}}.dump()));
                if(!result.ok)throw std::runtime_error(result.message);flush();return result.data;
            };
            run("component.activate",{{"instance_path",path}});run("body.activate",{{"body",part.body_history.active_body_id()}});
            auto* tree=window.findChild<QTreeWidget*>("documentTree");
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));
            check(view&&tree,"Layout View or Tree is missing");
            const auto before=run("documents");const auto calls=kernel::body_calculation_count.load();
            auto count=[&](const std::string& id,std::string_view key) {
                return std::ranges::count_if(view->mesh().edges,[&](const auto& edge) {
                    return edge.reference.instance_path==path&&edge.reference.owner_id==id&&edge.reference.semantic_key.starts_with(key);
                });
            };
            if(qEnvironmentVariableIsSet("ZIMA_THEME_PREVIEW")) {
                view->set_view_direction({1.,-2.,1.3});view->fit_all();flush();
                window.grab().save(qEnvironmentVariable("ZIMA_THEME_PREVIEW")+"-skeleton.png");
            }
            if(repair) {
                const auto row=[&](const std::string& id,const char* role)->QTreeWidgetItem* {
                    for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+3)==role&&
                        (id.empty()||(*it)->data(0,Qt::UserRole).toString().toStdString()==id))return *it;
                    return nullptr;
                };
                auto* feature=row(sweep.id,"part-container");check(feature,"Missing trajectory feature");
                window.show_tree_item_properties(feature);flush();
                const auto visible=count(sketch.id,"segment:");
                auto* open=window.findChild<QPushButton*>("featureSketchButton");check(open,"Missing trajectory Sketch");
                open->click();flush();
                auto* bad=row(points.external_references.front().id,"sketch-external-reference");
                check(bad,"Unresolved reference missing from the Tree");
                tree->setCurrentItem(bad);tree->itemClicked(bad,0);flush();
                QKeyEvent remove(QEvent::KeyPress,Qt::Key_Delete,Qt::NoModifier);
                QApplication::sendEvent(&window,&remove);flush();
                check(!row({},"sketch-external-reference"),"Unresolved reference survived Delete");
                auto* action=window.findChild<QAction*>("sketchExternalReferenceAction");
                check(action&&action->isEnabled(),"Reference command disabled after removal");
                action->trigger();flush();
                view->set_camera_frame({25,0,100},{0,0,-1},{0,1,0},viewer::ProjectionMode::Orthographic,50.,45.);flush();
                std::cout<<"Prior profile edges Properties="<<visible<<" Sketcher="<<count(sketch.id,"segment:")<<std::endl;
                for(int sign:{-1,1}) {
                    const double scale=view->height()/50.;
                    const QPointF pixel(view->width()*.5+sign*10*scale,view->height()*.5-8*scale);
                    const auto candidates=view->selection_candidates_at(pixel);
                    check(std::ranges::any_of(candidates,[&](const auto& c){
                        return c.instance_path==path&&c.owner_id==sketch.id&&c.semantic_key.starts_with("point:");
                    }),"Missing preceding Sketch point candidate after removing a broken reference");
                    for(auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                        QMouseEvent event(type,pixel,QPointF(view->mapToGlobal(pixel.toPoint())),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                            type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                        QApplication::sendEvent(view,&event);
                    }
                    flush();int refs=0;
                    for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="sketch-external-reference")++refs;
                    check(refs==(sign<0?1:2),"View click did not add replacement reference");
                }
                check(visible==4,"Missing preceding Sketch in trajectory Properties");
                check(kernel::body_calculation_count.load()==calls&&run("documents")==before,"Reference repair changed live Part");
                continue;
            }
            for(const bool commit:{false,true}) {
                QTreeWidgetItem* row{};
                for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==owner.id&&
                    (*it)->data(0,Qt::UserRole+3)=="part-container"){row=*it;break;}
                check(row,"Missing Sketch container");window.show_tree_item_properties(row);flush();
                if(feature_sketch)static_cast<void>(view->grabFramebuffer());
                const auto visible=feature_sketch?view->property("paintedTransientSketchEdgeCount").toInt():count(sketch.id,"segment:");
                check(visible==4&&count(sweep.id,"curve:from:")==0,"Rollback lost Sketch draft or retained downstream curves");
                for(const auto& edge:view->mesh().edges)if(edge.reference.owner_id==sketch.id&&edge.reference.semantic_key.starts_with("segment:"))
                    check(std::abs(std::abs(edge.points.front().x-25)-10)<1.e-7,"Sketch draft placed outside its occurrence");
                auto* open=window.findChild<QPushButton*>(feature_sketch?"featureSketchButton":"sketchOpenButton");
                check(open,"Missing Sketch Properties");
                QWidget* dialog=open;while(dialog&&!qobject_cast<QDialog*>(dialog))dialog=dialog->parentWidget();
                check(dialog,"Missing Sketch Properties window");
                auto* buttons=dialog->findChild<QDialogButtonBox*>();check(buttons,"Sketch dialog buttons missing");
                buttons->button(commit?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                check(count(sweep.id,"curve:from:")==4,"Closing Properties did not restore the trajectories");
            }
            const auto it=std::ranges::find_if(view->mesh().edges,[&](const auto& e){return e.reference.owner_id==sweep.id&&e.reference.semantic_key.starts_with("curve:from:");});
            check(it!=view->mesh().edges.end(),"Missing point extrusion");
            const auto a=it->points.front(),b=it->points.back();
            view->set_camera_frame({(a.x+b.x)*.5,(a.y+b.y)*.5-100,(a.z+b.z)*.5},{0,1,0},{0,0,1},viewer::ProjectionMode::Orthographic,100.,45.);flush();
            const QPointF pixel(view->width()*.5,view->height()*.5);
            for(auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease,QEvent::MouseButtonDblClick,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,pixel,QPointF(view->mapToGlobal(pixel.toPoint())),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                    type==QEvent::MouseButtonPress||type==QEvent::MouseButtonDblClick?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(view,&event);flush();
                if(type==QEvent::MouseButtonRelease)check(std::ranges::any_of(tree->selectedItems(),[&](const auto* item){
                    return item->data(0,Qt::UserRole).toString().toStdString()==sweep.id;
                }),"Point extrusion click lost its Tree owner");
            }
            check(std::ranges::any_of(view->mesh().dimensions,[&](const auto& d){return d.reference.owner_id==sweep.id;}),
                "Point extrusion double click has no dimensions");
            check(kernel::body_calculation_count.load()==calls&&run("documents")==before,"Layout inspection modified the document");
            if(feature_sketch) {
                view->clear_selection();tree->clearSelection();
                QTreeWidgetItem* row{};
                for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==owner.id&&
                    (*it)->data(0,Qt::UserRole+3)=="part-container"){row=*it;break;}
                check(row,"Missing feature Sketch");window.show_tree_item_properties(row);flush();
                auto* open=window.findChild<QPushButton*>("featureSketchButton");check(open,"Feature Sketch editor missing");
                open->click();flush();
                view->set_camera_frame({25,0,100},{0,0,-1},{0,1,0},viewer::ProjectionMode::Orthographic,50.,45.);flush();
                const auto key="dimension:"+sketch.dimensions.front().id;
                const auto& dims=view->mesh().dimensions;
                const auto found=std::ranges::find_if(dims,[&](const auto& d){return d.reference.semantic_key==key&&d.reference.instance_path==path;});
                check(found!=dims.end(),"Active Sketch dimension missing");
                const viewer::ViewerCandidate target{viewer::CandidateKind::Dimension,0,std::size_t(found-dims.begin()),sketch.id,key,path};
                const auto label=view->candidate_dimension_label_position(target);check(label.has_value(),"Sketch label unavailable");
                for(auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                    QMouseEvent event(type,QPointF(*label),QPointF(view->mapToGlobal(*label)),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                        type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(view,&event);
                }
                flush();const auto hit=view->confirmed_candidate();
                check(hit&&hit->semantic_key==key&&hit->instance_path==path&&tree->currentItem()&&
                    tree->currentItem()->data(0,Qt::UserRole).toString().toStdString()==sketch.dimensions.front().id,
                    "Sketch dimension click lost occurrence or Tree identity");
            }
        }
        for(bool skeleton_source:{false,true})for(bool point_target:{false,true}) {
        auto source=make_part(10,10,20),part=make_part(2,3,1),ordinary=make_part(3,3,25);
        const auto source_cache=workspace::calculate_part_with_resolved_references(kernel,source);
        const auto part_cache=workspace::calculate_part_with_resolved_references(kernel,part);
        const auto ordinary_cache=workspace::calculate_part_with_resolved_references(kernel,ordinary);
        const auto source_file=directory/(skeleton_source?"gui-limit_SKELETON.prtz":"gui-limit-source.prtz"),part_file=directory/"gui-limit-part.prtz",ordinary_file=directory/"gui-limit-ordinary.prtz";
        source.save(source_file,source_cache);part.save(part_file,part_cache);ordinary.save(ordinary_file,ordinary_cache);
        kernel::FaceReference cap;const auto& geometry=source_cache.back().mesh.original_references;
        for(std::size_t index=0;index<geometry.triangle_references.size();++index) {
            bool top=true;for(unsigned j=0;j<3;++j)top=top&&std::abs(geometry.vertices.at(geometry.triangles.at(3*index+j)).z-20)<1e-7;
            if(top){cap=geometry.triangle_references[index];break;}
        }
        if(point_target) {
            cap={};
            for(const auto& point:geometry.points)if(point.reference.owner_id==source.history.front().id&&std::abs(point.position.z-20)<1e-8) {
                cap={point.reference.owner_id,point.reference.semantic_key,point.reference.instance_path};break;
            }
        }
        check(cap.valid(),"GUI Skeleton cap identity missing");
        auto owner=assembly::AssemblyDocument::create_default();
        auto fixed=assembly::AssemblyDocument::create_part_occurrence("Skeleton",source.document_id,source_file,source_cache.back());
        auto moving=assembly::AssemblyDocument::create_part_occurrence("Part",part.document_id,part_file,part_cache.back());
        auto other=assembly::AssemblyDocument::create_part_occurrence("Ordinary",ordinary.document_id,ordinary_file,ordinary_cache.back());other.placement.x=30;
        auto repeated=assembly::AssemblyDocument::create_part_occurrence("Repeated dependent",part.document_id,part_file,part_cache.back());repeated.placement.x=-30;
        owner.components={fixed,moving,other,repeated};const auto file=directory/"gui-skeleton-limit.asmz";owner.save(file);
        app::AssemblyWorkspaceWindow window(QString::fromStdWString(directory.wstring()));window.setAttribute(Qt::WA_DontShowOnScreen);window.resize(1400,1000);window.show();flush();
        check(window.open_document_path(QString::fromStdWString(file.wstring())),"GUI limit Assembly cannot open");flush();
        const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
            const auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",args}}.dump()));
            if(!result.ok)throw std::runtime_error(std::string(command)+": "+result.code+": "+result.message);flush();return result.data;
        };
        const auto dependent_path=assembly::InstancePath{}.child(moving.occurrence_id).encoded();
        const auto source_path=assembly::InstancePath{}.child(fixed.occurrence_id).encoded();
        auto* tree=window.findChild<QTreeWidget*>("documentTree");auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());
        check(tree&&view,"GUI limit workspace missing");
        run("component.activate",{{"instance_path",source_path}});run("body.activate",{{"body",source.body_history.active_body_id()}});
        QTreeWidgetItem* source_feature_row{};
        for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==source.history.front().id&&
            (*i)->data(0,Qt::UserRole+3)=="part-container"){source_feature_row=*i;break;}
        check(source_feature_row&&source_feature_row->data(0,Qt::UserRole+1).toString().toStdString()==source_path,
            "Active Skeleton feature row lost its occurrence path");
        view->confirm_reference(source.history.front().id,{},source_path,viewer::CandidateKind::Container);flush();
        bool view_context_menu=false;
        QTimer::singleShot(0,&window,[&] {
            auto* menu=window.findChild<QMenu*>("partHistoryMenu");
            view_context_menu=menu&&menu->isVisible();
            if(menu)menu->close();
        });
        const auto center=QPointF(view->rect().center());
        for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,center,QPointF(view->mapToGlobal(center.toPoint())),
                Qt::RightButton,type==QEvent::MouseButtonPress?Qt::RightButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(view,&event);
        }
        flush();
        check(view_context_menu,"Active Skeleton feature has no View context menu");
        run("component.activate",{{"instance_path",dependent_path}});run("body.activate",{{"body",part.body_history.active_body_id()}});
        const auto dialog=[&]()->app::PrimitivePropertiesDialog* {
            for(auto* widget:window.findChildren<QDialog*>())if(auto* d=dynamic_cast<app::PrimitivePropertiesDialog*>(widget);d&&d->isVisible())return d;
            return nullptr;
        };
        const auto open=[&] {
            QTreeWidgetItem* row{};for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==part.history.front().id&&
                (*i)->data(0,Qt::UserRole+3)=="part-container"){row=*i;break;}
            check(row,"Active Part feature row missing");window.show_tree_item_properties(row);flush();check(dialog(),"GUI limit Properties missing");
        };
        const auto before=run("documents");
        for(bool cancel:{true,false}) {
            open();dialog()->findChild<QComboBox*>("featureSideEnd0")->setCurrentIndex(1);flush();
            auto* limits=dialog()->findChild<QWidget*>("featureSideLimits0");
            auto* table=limits?limits->findChild<QTableWidget*>():nullptr;
            check(table,"GUI limit table missing");table->cellClicked(0,3);flush();view->fit_all();flush();
            std::optional<QPointF> pixel;viewer::ViewerCandidate offered;
            const int step=point_target?3:12;
            for(int y=15;y<view->height()&&!pixel;y+=step)for(int x=15;x<view->width()&&!pixel;x+=step) {
                const auto candidates=view->selection_candidates_at(QPointF(x,y));
                const auto match=std::ranges::find_if(candidates,[&](const auto& c){return c.kind==(point_target?viewer::CandidateKind::Vertex:viewer::CandidateKind::Face)&&
                    c.instance_path==source_path&&c.owner_id==cap.owner_id&&c.semantic_key==cap.semantic_key;});
                check(std::ranges::none_of(candidates,[&](const auto& c){return c.instance_path==assembly::InstancePath{}.child(repeated.occurrence_id).encoded();}),
                    "Another occurrence of the dependent Part is offered as its own external limit");
                if(match!=candidates.end()){pixel=QPointF(x,y);offered=*match;}
            }
            check(pixel.has_value(),"The real View does not offer the Skeleton face as a limit");
            const auto mouse=[&](QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons held) {
                QMouseEvent event(type,*pixel,QPointF(view->mapToGlobal(pixel->toPoint())),button,held,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();
            };
            if(!point_target){const auto boundary=view->candidate_face_triangles(offered);check(!boundary.empty(),"Skeleton feedback has no current face boundary");}
            mouse(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
            const auto candidates=view->selection_candidates_at(*pixel);
            for(std::size_t cycle=0;cycle<candidates.size()&&view->hovered_candidate()!=std::optional{offered};++cycle) {
                mouse(QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);mouse(QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);
            }
            check(view->hovered_candidate()==std::optional{offered},"GUI limit hover/cycling lost the exact offered face");
            mouse(QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
            const auto pending=dialog()->pending_value();const auto& targets=pending.feature.sides[0].targets;
            check(targets.size()==1&&targets.front().external_source&&targets.front().external_source->document_id==source.document_id&&
                targets.front().reference.instance_path==source_path&&targets.front().external_source->source_face->kernel_shape.empty(),
                "View confirmation lost the external identity or calculated native geometry during picking");
            check((targets.front().kind==document::EndTargetKind::Point)==point_target&&
                (point_target?!dialog()->allows_face_end_target():!dialog()->allows_point_end_target()),
                "Skeleton limit lost its point/face mode exclusion");
            check(run("documents")==before,"Draft Skeleton limit changed a document revision");
            dialog()->buttons()->button(cancel?QDialogButtonBox::Cancel:QDialogButtonBox::Ok)->click();flush();check(!dialog(),"GUI limit Properties did not close");
            if(cancel)check(run("documents")==before,"Canceled Skeleton limit changed document state");
        }
        run("save");std::vector<kernel::BodyResult> result;auto saved=document::PartDocument::load(part_file,&result);
        kernel.ensure_body_properties(result.back());check(std::abs(result.back().volume-480)<1e-6,"GUI Skeleton limit produced the wrong volume");
        check(saved.history.front().feature.sides[0].targets.front().external_source.has_value(),"Native GUI save lost the external binding");
        run("undo");run("save");check(document::PartDocument::load(part_file).history.front().feature.sides[0].targets.empty(),"GUI limit Undo failed");
        run("redo");run("save");check(document::PartDocument::load(part_file).history.front().feature.sides[0].targets.size()==1,"GUI limit Redo failed");
        auto parameters=run("feature.get",{{"container",part.history.front().id}}).at("parameters");
        if(!parameters.at("sides")[0].contains("up_to"))parameters["sides"][0]["up_to"]={{"length_correction",0.},{"angle_correction_degrees",0.},{"retained_patches",commands::Json::array()}};
        parameters["sides"][0]["up_to"]["length_correction"]=2.;
        run("feature.set",{{"container",part.history.front().id},{"parameters",parameters}});run("save");
        saved=document::PartDocument::load(part_file,&result);kernel.ensure_body_properties(result.back());
        check(std::abs(result.back().volume-528)<1e-6,"CLI external limit correction did not use the same native source");
        check(document::PartDocument::load(source_file).serialized()==source.serialized(),"GUI/CLI limit changed the read-only Skeleton file");
        }
        std::cout<<"Part/Skeleton limit GUI/CLI: exact face and Body vertex hover/cycling/LMB, point/face exclusion, repeated dependent filtering, read-only draft, Cancel/OK, exact volume, correction, Undo/Redo and native persistence passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
