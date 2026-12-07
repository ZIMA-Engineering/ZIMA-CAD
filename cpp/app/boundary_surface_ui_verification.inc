int verify_boundary_surface_ui(QApplication& application,AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    try {
        const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        window.show();window.raise();window.activateWindow();flush();
        auto part=document::PartDocument::create_default();part.history.clear();part.sketches.clear();part.history_order.clear();
        document::BodyHistoryGraph graph;const auto body=graph.create_body("Boundary UI");
        const std::array<std::array<double,4>,4> lines{{{0,0,100,0},{100,0,100,80},{100,80,0,80},{0,80,0,0}}};
        std::array<std::string,4> sources;
        for(int i=0;i<4;++i){auto source=document::PartDocument::create_sketch_container();source.name="Boundary "+std::to_string(i+1);
            source.feature_kind=document::FeatureKind::Feature;source.feature.type=document::FeatureType::Sketch;
            auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=source.id;
            source.feature.sketch_id=sketch.id;
            sketch.add_segment(lines[i][0],lines[i][1],lines[i][2],lines[i][3]);
            sources[i]=source.id;graph.insert({document::PartHistoryKind::Feature,source.id});part.history.push_back(source);part.sketches.push_back(sketch);}
        part.set_body_history(graph);part.resolve_constructions();
        const auto path=directory/"boundary-surface-ui.prtz";part.save(path);
        check(window.open_document_path(QString::fromStdString(path.string())),"Boundary source document cannot open");flush();
        const auto activated=window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",body}}}}.dump()));check(activated.ok,"Boundary Body cannot activate");flush();
        window.findChild<QAction*>("applicationModeAction3")->trigger();flush();
        auto* action=window.findChild<QAction*>("boundarySurfaceAction");check(action&&action->isEnabled()&&!action->icon().isNull(),"Boundary command or icon missing");
        auto* tree=window.findChild<QTreeWidget*>("documentTree");
        const auto row=[&](const std::string& id)->QTreeWidgetItem*{for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==id&&(*it)->data(0,Qt::UserRole+3)!="part-sketch-plane")return *it;return nullptr;};
        const auto dialog=[&]{return dynamic_cast<BoundarySurfaceDialog*>(window.findChild<QWidget*>("boundarySurfaceDialog"));};
        action->trigger();flush();check(dialog(),"Boundary creation did not open");
        check(!dialog()->findChild<QPushButton*>("containerOriginSelectionButton"),"Fill Surface exposes an unrelated Origin action");
        for(int i=0;i<4;++i){
            // Use the Sketch child as well as its history-container parent.
            // Re-arm by a real cell click after ending reference entry.
            dialog()->end_entry();
            auto* table=dialog()->findChild<QTableWidget*>("boundarySurfaceReferences");
            const auto p=table->visualItemRect(table->item(i,2)).center();
            for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,QPointF(p),QPointF(table->viewport()->mapToGlobal(p)),Qt::LeftButton,
                    type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(table->viewport(),&event);flush();
            }
            check(dialog()->active_row()==i,"Boundary reference cell did not re-arm entry");
            auto* item=row(i%2?part.sketches[i].id:sources[i]);check(item,"Boundary Sketch tree row missing");
            tree->setCurrentItem(item);flush();
            check(dialog()->inspected(i),"Selected boundary was not inspected by default");
        }
        for(int i=0;i<4;++i)check(dialog()->pending.boundary_surface.boundaries[i].owner_id==sources[i],"Tree pick lost perimeter order");
        const auto id=dialog()->pending.id;
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));check(view,"Boundary View missing");
        const QPointF position(view->width()/2,view->height()/2);
        QMouseEvent accept(QEvent::MouseButtonDblClick,position,QPointF(view->mapToGlobal(position.toPoint())),Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
        QApplication::sendEvent(view,&accept);flush();
        check(!dialog(),"Middle double-click did not commit valid boundary surface");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        std::vector<kernel::BodyResult> calculated;auto saved=document::PartDocument::load(path,&calculated);
        check(saved.find_container(id)&&!calculated.empty()&&std::abs(calculated.back().surface_area-8000)<.01,"GUI result did not persist surface");
        const auto frame_hash=[&] {
            const auto pixels=view->grabFramebuffer().convertToFormat(QImage::Format_RGBA8888);
            return QCryptographicHash::hash(QByteArrayView(reinterpret_cast<const char*>(pixels.constBits()),pixels.sizeInBytes()),QCryptographicHash::Sha256).toHex();
        };
        const auto mesh_packet=[&] {
            kernel::BodyResult body;body.mesh=view->mesh();
            return document::serialize_body_result(body,false);
        };
        const auto original_packet=mesh_packet();
        const auto original_camera=view->camera_state();
        const auto document_state=window.execute_console_command("documents").data;
        auto* undo=window.findChild<QAction*>("undoAction");auto* redo=window.findChild<QAction*>("redoAction");
        check(undo&&redo,"Boundary Undo/Redo actions missing");
        const bool undo_before=undo->isEnabled(),redo_before=redo->isEnabled();
        QByteArray first_preview;
        for(int trial=0;trial<6;++trial) {
            const auto revision=view->base_mesh_revision();
            auto* item=row(id);check(item,"Boundary benchmark tree row missing");
            QElapsedTimer timer;timer.start();window.show_tree_item_properties(item);flush();
            const auto opening=timer.nsecsElapsed()/1e6;
            check(dialog(),"Boundary benchmark editor missing");
            const auto publications=view->base_mesh_revision()-revision;
            check(publications==1,"Boundary opening published an unused intermediate scene");
            const auto preview=frame_hash();
            if(trial==0)first_preview=preview;
            check(preview==first_preview,"Repeated Boundary opening changed preview");
            timer.restart();dialog()->buttons()->button(trial<3?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
            const auto closing=timer.nsecsElapsed()/1e6;
            check(!dialog(),"Boundary unchanged confirmation failed");
            check(window.execute_console_command("documents").data==document_state&&
                undo->isEnabled()==undo_before&&redo->isEnabled()==redo_before,"Boundary no-op changed document or Undo/Redo");
            check(view->camera_state()==original_camera&&mesh_packet()==original_packet,"Boundary no-op changed camera or display geometry");
            std::cout<<"Boundary no-op trial="<<trial<<" open_ms="<<opening<<" close_ms="<<closing
                <<" publications="<<publications<<" preview_sha256="<<preview.constData()
                <<" restored_sha256="<<frame_hash().constData()<<std::endl;
        }
        auto* result=row(id);check(result,"Boundary result tree row missing");
        window.show_tree_item_properties(result);flush();check(dialog(),"Boundary edit did not reopen common dialog");
        for(int i=0;i<4;++i)check(dialog()->inspected(i),"Reopened boundary did not inspect its saved curves");
        for(const auto& sketch:part.sketches)
            check(std::ranges::any_of(view->mesh().edges,[&](const auto& edge){return edge.reference.owner_id==sketch.id;}),
                "Boundary edit hid an input Sketch");
        check(std::ranges::none_of(view->mesh().triangle_references,[&](const auto& face){return face.owner_id==id;}),"Boundary editing retained its final surface instead of rolling back");
        dialog()->findChild<QTableWidget*>("boundarySurfaceReferences")->cellWidget(0,1)->findChild<QPushButton*>()->click();
        check(dialog()->pending.boundary_surface.boundaries[0].owner_id.empty(),"Edit did not clear the boundary reference");
        view->fit_all();flush();std::optional<QPointF> edit_pick;
        for(int y=20;y<view->height()-20&&!edit_pick;y+=4)for(int x=20;x<view->width()-20&&!edit_pick;x+=4) {
            const auto candidates=view->selection_candidates_at(QPointF(x,y));
            if(!candidates.empty()&&candidates.front().kind==viewer::CandidateKind::SketchSegment&&
                candidates.front().owner_id==part.sketches[0].id)edit_pick=QPointF(x,y);
        }
        check(edit_pick.has_value(),"Boundary edit picker offered no input Sketch curve");
        for(const auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,*edit_pick,QPointF(view->mapToGlobal(edit_pick->toPoint())),
                type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        }
        check(dialog()->pending.boundary_surface.boundaries[0].owner_id==sources[0]&&
            !dialog()->pending.boundary_surface.boundaries[0].curve_id.empty(),"Boundary edit did not replace source from View");
        dialog()->findChild<QTableWidget*>("boundarySurfaceReferences")->cellWidget(0,3)->findChild<QToolButton*>()->click();flush();
        check(!dialog()->inspected(0)&&dialog()->inspected(1),"Boundary inspection did not turn off independently");
        dialog()->findChild<QTableWidget*>("boundarySurfaceReferences")->cellWidget(0,3)->findChild<QToolButton*>()->click();flush();
        check(dialog()->inspected(0),"Boundary edit source inspection unavailable");
        window.grab().save(QString::fromStdString((directory/"boundary-surface-edit.png").string()));
        dialog()->reject();flush();
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        check(document::PartDocument::load(path).find_container(id)->boundary_surface==saved.find_container(id)->boundary_surface,"Cancel changed surface sources");
        check(std::ranges::any_of(view->mesh().triangle_references,[&](const auto& face){return face.owner_id==id;}),"Cancel did not restore the calculated surface");
        action->trigger();flush();check(dialog(),"Second boundary creation unavailable");
        view->fit_all();flush();std::optional<QPointF> pick;
        for(int y=20;y<view->height()-20&&!pick;y+=8)for(int x=20;x<view->width()-20&&!pick;x+=8) {
            const QPointF position(x,y);const auto candidates=view->selection_candidates_at(position);
            if(!candidates.empty()&&candidates.front().kind==viewer::CandidateKind::SketchSegment)pick=position;
        }
        check(pick.has_value(),"The common View picker offered no individual Sketch boundary");
        for(const auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,*pick,QPointF(view->mapToGlobal(pick->toPoint())),
                type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        }
        check(!dialog()->pending.boundary_surface.boundaries[0].curve_id.empty(),"View confirmation lost individual curve identity");
        const auto picked=dialog()->pending.boundary_surface.boundaries[0];
        for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,position,QPointF(view->mapToGlobal(position.toPoint())),Qt::MiddleButton,
                type==QEvent::MouseButtonPress?Qt::MiddleButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        }
        check(dialog()&&dialog()->active_row()==-1&&dialog()->pending.boundary_surface.boundaries[0]==picked,"Short middle click committed or erased a boundary");
        dialog()->reject();flush();
        if(const auto input=qEnvironmentVariable("ZIMA_VERIFY_BOUNDARY_SOURCE");!input.isEmpty()) {
            const auto copy=directory/"boundary-user-copy.prtz";
            std::filesystem::copy_file(std::filesystem::u8path(input.toStdString()),copy,std::filesystem::copy_options::overwrite_existing);
            auto source=document::PartDocument::load(copy);
            check(window.open_document_path(QString::fromStdString(copy.string())),"User boundary copy cannot open");flush();
            const auto active=window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",source.body_history.active_body_id()}}}}.dump()));
            check(active.ok,"User boundary Body cannot activate");flush();
            action->trigger();flush();check(dialog(),"User boundary creation unavailable");
            const auto names=qEnvironmentVariable("ZIMA_VERIFY_BOUNDARY_NAMES").split('|');
            check(names.size()==4,"User boundary verification needs four source names");
            std::array<std::string,4> selected;
            for(int i=0;i<4;++i) {
                const auto found=std::ranges::find(source.history,names[i].toStdString(),&document::HistoryContainer::name);
                check(found!=source.history.end(),"User boundary source missing");selected[i]=found->id;
                auto* item=row(found->id);check(item,"User boundary Tree row missing");tree->setCurrentItem(item);flush();
                check(dialog()->pending.boundary_surface.boundaries[i].owner_id==found->id,"User boundary source was rejected");
            }
            const auto surface=dialog()->pending.id;
            dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            if(dialog())throw std::runtime_error("User boundary OK failed: "+dialog()->findChildren<QLabel*>().back()->text().toStdString());
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            const auto restored=document::PartDocument::load(copy);
            check(restored.find_container(surface),"User boundary result was not saved");
            for(int i=0;i<4;++i)check(restored.find_container(surface)->boundary_surface.boundaries[i].owner_id==selected[i],"User boundary lost selected source");
            window.show_tree_item_properties(row(surface));flush();check(dialog(),"User boundary edit unavailable");
            for(const auto& sketch:source.sketches) {
                const auto* owner=source.find_container(sketch.owner_container_id);
                if(!owner||owner->suppressed||sketch.suppressed||!owner->feature.shows_sketch())continue;
                check(std::ranges::any_of(view->mesh().edges,[&](const auto& edge){return edge.reference.owner_id==sketch.id;}),
                    "User boundary edit hid a preceding Sketch");
            }
            window.grab().save(QString::fromStdString((directory/"boundary-user-edit.png").string()));
            dialog()->reject();flush();
            std::cout<<"User boundary copy: four selected Sketches, calculation and native persistence passed\n";
        }
        auto triangle=document::PartDocument::create_default();triangle.history.clear();triangle.sketches.clear();triangle.history_order.clear();
        document::BodyHistoryGraph triangle_graph;const auto triangle_body=triangle_graph.create_body("Triangle UI");
        const std::array<std::array<double,4>,3> triangle_lines{{{0,0,100,0},{100,0,0,80},{0,80,0,0}}};
        std::array<std::string,3> triangle_sources;
        for(int i=0;i<3;++i) {
            auto source=document::PartDocument::create_sketch_container();source.name="Triangle "+std::to_string(i+1);
            source.feature_kind=document::FeatureKind::Feature;source.feature.type=document::FeatureType::Sketch;
            auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=source.id;source.feature.sketch_id=sketch.id;
            sketch.add_segment(triangle_lines[i][0],triangle_lines[i][1],triangle_lines[i][2],triangle_lines[i][3]);
            triangle_sources[i]=source.id;triangle_graph.insert({document::PartHistoryKind::Feature,source.id});
            triangle.history.push_back(source);triangle.sketches.push_back(sketch);
        }
        triangle.set_body_history(triangle_graph);const auto triangle_path=directory/"boundary-triangle-ui.prtz";triangle.save(triangle_path);
        check(window.open_document_path(QString::fromStdString(triangle_path.string())),"Triangle fixture cannot open");flush();
        const auto triangle_activation=window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",triangle_body}}}}.dump()));
        check(triangle_activation.ok,"Triangle Body cannot activate");flush();action->trigger();flush();check(dialog(),"Triangle creation dialog missing");
        auto* count=dialog()->findChild<QSpinBox*>("boundarySurfaceCount");check(count,"Triangle boundary count missing");count->setValue(3);flush();
        for(const auto& source:triangle_sources){auto* item=row(source);check(item,"Triangle source row missing");tree->setCurrentItem(item);flush();}
        const auto triangle_id=dialog()->pending.id;check(dialog()->active_row()==-1,"Triangle source entry did not finish");
        dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!dialog(),"Triangle OK failed");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();std::vector<kernel::BodyResult> triangle_results;
        const auto triangle_saved=document::PartDocument::load(triangle_path,&triangle_results);
        check(triangle_saved.find_container(triangle_id)&&triangle_saved.find_container(triangle_id)->boundary_surface.boundaries.size()==3&&
            !triangle_results.empty()&&std::abs(triangle_results.back().surface_area-4000)<.01,"Triangle GUI lost definition or calculated native result");
        window.show_tree_item_properties(row(triangle_id));flush();check(dialog(),"Triangle Properties cannot reopen");
        dialog()->findChild<QSpinBox*>("boundarySurfaceCount")->setValue(2);flush();dialog()->reject();flush();
        window.show_tree_item_properties(row(triangle_id));flush();check(dialog()&&dialog()->pending.boundary_surface.boundaries.size()==3,
            "Triangle Cancel committed changed boundary count");dialog()->reject();flush();
        check(window.open_document_path(QString::fromStdString(path.string())),"Supported fill source cannot reopen");flush();
        check(window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",body}}}}.dump())).ok,
            "Supported fill Body cannot activate");flush();action->trigger();flush();check(dialog(),"Supported fill creation missing");view->fit_all();flush();
        const auto pick_original=[&](viewer::CandidateKind kind,const std::string& owner,const std::string& key) {
            std::optional<QPointF> point;std::size_t index=0;
            for(int y=20;y<view->height()-20&&!point;y+=8)for(int x=20;x<view->width()-20&&!point;x+=8) {
                const auto candidates=view->selection_candidates_at(QPointF(x,y));
                for(std::size_t i=0;i<candidates.size();++i)if(candidates[i].kind==kind&&candidates[i].owner_id==owner&&
                    candidates[i].semantic_key==key&&candidates[i].geometry==viewer::CandidateGeometry::OriginalReference){point=QPointF(x,y);index=i;break;}
            }
            check(point.has_value(),"The common picker omitted an original fill edge or supporting face");
            const auto send=[&](QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons){
                QMouseEvent event(type,*point,QPointF(view->mapToGlobal(point->toPoint())),button,buttons,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();};
            send(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
            for(std::size_t i=0;i<index;++i){send(QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);send(QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);}
            send(QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);send(QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
        };
        const auto supported_id=dialog()->pending.id;
        for(int i=0;i<4;++i) {
            const auto key="boundary:source:"+sources[i]+":edge:from:"+part.sketches[i].segments.front().id;
            pick_original(viewer::CandidateKind::Edge,id,key);
            check(dialog()->pending.boundary_surface.boundaries[i].kind==document::BoundaryCurveSource::Kind::Edge&&
                dialog()->pending.boundary_surface.boundaries[i].curve_id==key,"View fill lost original edge identity");
            dialog()->findChild<QComboBox*>(QString("boundaryContinuity%1").arg(i))->setCurrentIndex(i%2?1:2);flush();
            check(dialog()->support_entry()&&dialog()->active_row()==i,"Continuity did not arm its support field");
            pick_original(viewer::CandidateKind::Face,id,"surface:from:"+saved.find_container(id)->feature_id);
            check(dialog()->pending.boundary_surface.boundaries[i].support&&dialog()->support_inspected(i),"View fill lost supporting face or inspection");
            dialog()->findChild<QTableWidget*>("boundarySurfaceReferences")->cellWidget(i,8)->findChild<QCheckBox*>()->setChecked(i%2);flush();
        }
        check(dialog()->active_row()==-1,"Supported fill entry remained active");
        const auto supported_parameters=dialog()->pending.boundary_surface;
        window.grab().save(QString::fromStdString((directory/"supported-fill-properties.png").string()));
        dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!dialog(),"Supported G1/G2 fill OK failed");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();std::vector<kernel::BodyResult> supported_results;
        const auto supported_saved=document::PartDocument::load(path,&supported_results);
        check(supported_saved.find_container(supported_id)&&supported_saved.find_container(supported_id)->boundary_surface==supported_parameters&&
            !supported_results.empty()&&std::abs(supported_results.back().surface_area-16000)<.01,"Supported GUI fill lost definition, side or native result");
        undo->trigger();flush();check(!row(supported_id),"Supported fill Undo retained the feature");
        redo->trigger();flush();check(row(supported_id),"Supported fill Redo lost the feature");
        window.show_tree_item_properties(row(supported_id));flush();check(dialog()&&dialog()->pending.boundary_surface==supported_parameters,"Supported fill Properties lost persisted references");
        dialog()->findChild<QTableWidget*>("boundarySurfaceReferences")->cellWidget(0,5)->findChild<QPushButton*>()->click();flush();
        check(dialog()->support_entry()&&!dialog()->pending.boundary_surface.boundaries[0].support,"Supported clear did not re-arm entry");
        dialog()->reject();flush();window.show_tree_item_properties(row(supported_id));flush();
        check(dialog()&&dialog()->pending.boundary_surface==supported_parameters,"Supported fill Cancel changed stored references");dialog()->reject();flush();
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        // Thicken Surface uses the common original-face picker and one rollback
        // publication. Changing draft fields never calculates an OCCT preview.
        auto thick_source=saved;thick_source.document_id=document::PartDocument::create_default().document_id;
        kernel::OcctKernel thick_fixture_kernel;const auto thick_inputs=thick_fixture_kernel.evaluate_history(thick_source.kernel_operations());
        const auto thick_path=directory/"surface-thicken-ui.prtz";thick_source.save(thick_path,thick_inputs);
        std::cout<<"Thickening GUI fixture saved"<<std::endl;
        check(window.open_document_path(QString::fromStdString(thick_path.string())),"Thickening fixture cannot open");flush();
        check(window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",body}}}}.dump())).ok,"Thickening Body cannot activate");flush();view->fit_all();flush();
        std::cout<<"Thickening GUI fixture opened"<<std::endl;
        auto* thick_action=window.findChild<QAction*>("surfaceThickenAction");check(thick_action&&thick_action->isEnabled()&&!thick_action->icon().isNull(),"Thickening action or icon missing");
        const auto thick_dialog=[&]{return dynamic_cast<SurfaceThickenDialog*>(window.findChild<QWidget*>("surfaceThickenDialog"));};
        const auto thick_revision=view->base_mesh_revision();thick_action->trigger();flush();check(thick_dialog(),"Thickening creation dialog missing");
        check(view->base_mesh_revision()-thick_revision==1,"Thickening opening published an unused intermediate scene");
        std::cout<<"Thickening GUI source scene ready"<<std::endl;
        check(!thick_dialog()->findChild<QPushButton*>("containerOriginSelectionButton"),"Thickening exposes an unrelated Origin action");
        pick_original(viewer::CandidateKind::Face,id,"surface:from:"+saved.find_container(id)->feature_id);
        check(thick_dialog()->pending.surface_thicken.face.owner_id==id&&thick_dialog()->inspected()&&thick_dialog()->active_row()==-1,"Thickening common picking lost its input or inspection");
        std::cout<<"Thickening GUI source selected"<<std::endl;
        auto* thick_table=thick_dialog()->findChild<QTableWidget*>("surfaceThickenReferences");
        thick_table->cellWidget(0,3)->findChild<QToolButton*>()->click();flush();check(!thick_dialog()->inspected()&&thick_dialog()->pending.surface_thicken.face.valid(),"Thickening eye changed the source");
        thick_table->cellWidget(0,3)->findChild<QToolButton*>()->click();flush();
        const auto field_revision=view->base_mesh_revision();thick_dialog()->findChild<QDoubleSpinBox*>("surfaceThickenThickness")->setValue(2.);
        thick_dialog()->findChild<QComboBox*>("surfaceThickenSide")->setCurrentIndex(2);flush();check(view->base_mesh_revision()==field_revision,"Thickening draft parameters recalculated the scene");
        const auto thick_id=thick_dialog()->pending.id;const auto thick_parameters=thick_dialog()->pending.surface_thicken;
        window.grab().save(QString::fromStdString((directory/"surface-thicken-properties.png").string()));
        thick_dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!thick_dialog(),"Thickening OK failed");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();std::vector<kernel::BodyResult> thick_cache;
        const auto thick_saved=document::PartDocument::load(thick_path,&thick_cache);
        check(thick_saved.find_container(thick_id)&&thick_saved.find_container(thick_id)->surface_thicken==thick_parameters&&std::abs(thick_cache.back().volume-16000.)<.01,"Thickening did not persist its exact solid");
        undo->trigger();flush();check(!row(thick_id),"Thickening Undo retained the feature");redo->trigger();flush();check(row(thick_id),"Thickening Redo lost the feature");
        const auto thick_state=window.execute_console_command("documents").data;
        const auto thick_packet=mesh_packet();
        window.show_tree_item_properties(row(thick_id));flush();check(thick_dialog()&&thick_dialog()->pending.surface_thicken==thick_parameters,"Thickening edit did not reopen the stored definition");
        check(std::ranges::none_of(view->mesh().triangle_references,[&](const auto& f){return f.owner_id==thick_id;}),"Thickening edit retained final geometry");
        thick_dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!thick_dialog()&&window.execute_console_command("documents").data==thick_state&&mesh_packet()==thick_packet,"Unchanged thickening OK changed the document or result");
        window.show_tree_item_properties(row(thick_id));flush();check(thick_dialog(),"Thickening cannot reopen for Cancel");
        auto* replace_table=thick_dialog()->findChild<QTableWidget*>("surfaceThickenReferences");
        const QPointF replace_point(replace_table->visualItemRect(replace_table->item(0,2)).center());
        for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){QMouseEvent event(type,replace_point,QPointF(replace_table->viewport()->mapToGlobal(replace_point.toPoint())),Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(replace_table->viewport(),&event);flush();}
        check(thick_dialog()->pending.surface_thicken.face==thick_parameters.face&&thick_dialog()->active_row()==0,"Required thickening source was deleted instead of arming replacement");
        pick_original(viewer::CandidateKind::Face,id,"surface:from:"+saved.find_container(id)->feature_id);
        thick_dialog()->findChild<QDoubleSpinBox*>("surfaceThickenThickness")->setValue(3.);
        thick_dialog()->reject();flush();check(mesh_packet()==thick_packet,"Thickening Cancel did not restore result");
        window.show_tree_item_properties(row(thick_id));flush();check(thick_dialog()->pending.surface_thicken==thick_parameters,"Thickening Cancel changed stored reference");
        // Confirm from the document view through the shared middle-double-click.
        const QPointF middle(view->rect().center());QMouseEvent middle_event(QEvent::MouseButtonDblClick,middle,QPointF(view->mapToGlobal(middle.toPoint())),Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
        QApplication::sendEvent(view,&middle_event);flush();check(!thick_dialog(),"Thickening middle double-click did not confirm over the view");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        std::cout<<"Thicken Surface GUI: picking, exact solid, draft/no-op, rollback, independent eye, replacement/Cancel, Undo/Redo and middle confirmation passed"<<std::endl;
        auto sewing_source=saved;sewing_source.document_id=document::PartDocument::create_default().document_id;
        auto wall_source=document::PartDocument::create_sketch_container();wall_source.name="Sewing wall Sketch";
        auto wall_feature=document::create_boundary_surface();wall_feature.name="Sewing wall surface";
        auto wall_sketch=sketcher::Sketch::create_default();wall_sketch.owner_container_id=wall_source.id;wall_sketch.plane=sketcher::SketchPlane::YZ;
        wall_sketch.plane_auto=false;wall_sketch.plane_offset=100;wall_source.feature_kind=document::FeatureKind::Feature;
        wall_source.feature.type=document::FeatureType::Sketch;wall_source.feature.sketch_id=wall_sketch.id;
        const std::array<std::array<double,4>,4> wall_lines{{{0,0,80,0},{80,0,80,80},{80,80,0,80},{0,80,0,0}}};
        for(int i=0;i<4;++i)wall_feature.boundary_surface.boundaries[i]={wall_source.id,wall_sketch.add_segment(wall_lines[i][0],wall_lines[i][1],wall_lines[i][2],wall_lines[i][3])};
        for(const auto& element:{wall_source,wall_feature}){sewing_source.insert_history_entry(document::PartHistoryKind::Feature,element.id);sewing_source.history.push_back(element);}
        sewing_source.sketches.push_back(wall_sketch);sewing_source.resolve_constructions();kernel::OcctKernel fixture_kernel;
        const auto sewing_inputs=fixture_kernel.evaluate_history(sewing_source.kernel_operations());
        check(!sewing_inputs.empty()&&sewing_inputs.back().calculation_errors.empty()&&std::abs(sewing_inputs.back().surface_area-14400)<.01,"Sewing GUI input fixture failed");
        const auto sewing_path=directory/"surface-sewing-ui.prtz";sewing_source.save(sewing_path,sewing_inputs);
        std::cout<<"Sewing GUI fixture saved"<<std::endl;
        check(window.open_document_path(QString::fromStdString(sewing_path.string())),"Sewing source cannot open");flush();
        std::cout<<"Sewing GUI fixture opened"<<std::endl;
        check(window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",body}}}}.dump())).ok,
            "Sewing Body cannot activate");flush();view->fit_all();flush();
        auto* sewing_action=window.findChild<QAction*>("surfaceSewingAction");check(sewing_action&&sewing_action->isEnabled(),"Sewing Modeling action missing");
        const auto sewing_dialog=[&]{return dynamic_cast<SurfaceSewingDialog*>(window.findChild<QWidget*>("surfaceSewingDialog"));};
        auto revision=view->base_mesh_revision();sewing_action->trigger();flush();check(sewing_dialog(),"Sewing creation dialog missing");
        check(view->base_mesh_revision()-revision==1,"Sewing opening published an unused intermediate scene");
        std::cout<<"Sewing GUI input scene ready"<<std::endl;
        pick_original(viewer::CandidateKind::Face,id,"surface:from:"+saved.find_container(id)->feature_id);
        pick_original(viewer::CandidateKind::Face,wall_feature.id,"surface:from:"+wall_feature.feature_id);
        check(sewing_dialog()->pending.surface_sewing.faces.size()==2,"Sewing common picker lost selected faces");
        std::cout<<"Sewing GUI faces selected"<<std::endl;
        const auto sewing_id=sewing_dialog()->pending.id;const auto sewing_parameters=sewing_dialog()->pending.surface_sewing;
        window.grab().save(QString::fromStdString((directory/"surface-sewing-properties.png").string()));
        QMouseEvent sewing_accept(QEvent::MouseButtonDblClick,position,QPointF(view->mapToGlobal(position.toPoint())),Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
        QApplication::sendEvent(view,&sewing_accept);flush();check(!sewing_dialog(),"Sewing middle double-click failed");
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();std::vector<kernel::BodyResult> sewing_results;
        const auto sewn_saved=document::PartDocument::load(sewing_path,&sewing_results);
        check(sewn_saved.find_container(sewing_id)&&sewn_saved.find_container(sewing_id)->surface_sewing==sewing_parameters&&
            !sewing_results.empty()&&std::abs(sewing_results.back().surface_area-14400)<.01&&std::abs(sewing_results.back().volume)<1e-9,
            "GUI sewing did not persist its surface-only shell");
        const auto sewing_packet=mesh_packet();const auto sewing_camera=view->camera_state();const auto sewing_state=window.execute_console_command("documents").data;
        const bool sewing_undo_before=undo->isEnabled(),sewing_redo_before=redo->isEnabled();
        for(int trial=0;trial<4;++trial) {
            revision=view->base_mesh_revision();window.show_tree_item_properties(row(sewing_id));flush();
            check(sewing_dialog()&&view->base_mesh_revision()-revision==1,"Sewing Properties did not publish one input boundary scene");
            check(sewing_dialog()->pending.surface_sewing==sewing_parameters,"Sewing Properties lost stored references");
            if(trial%2)sewing_dialog()->reject();else sewing_dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!sewing_dialog()&&mesh_packet()==sewing_packet&&view->camera_state()==sewing_camera&&window.execute_console_command("documents").data==sewing_state&&
                undo->isEnabled()==sewing_undo_before&&redo->isEnabled()==sewing_redo_before,"Sewing unchanged OK/Cancel changed geometry, camera or transaction state");
        }
        window.show_tree_item_properties(row(sewing_id));flush();sewing_dialog()->findChild<QTableWidget*>("surfaceSewingReferences")->cellWidget(0,1)->findChild<QPushButton*>()->click();flush();
        check(sewing_dialog()->pending.surface_sewing.faces.size()==1,"Sewing remove did not delete the list item");sewing_dialog()->reject();flush();
        window.show_tree_item_properties(row(sewing_id));flush();check(sewing_dialog()->pending.surface_sewing==sewing_parameters,"Sewing Cancel changed the reference list");sewing_dialog()->reject();flush();
        undo->trigger();flush();check(!row(sewing_id),"Sewing Undo retained its container");redo->trigger();flush();check(row(sewing_id),"Sewing Redo lost its container");
        kernel::EdgeReference joint;
        for(const auto& edge:sewing_results.back().mesh.edges)if(edge.reference.owner_id==sewing_id&&!edge.points.empty()&&
            std::ranges::all_of(edge.points,[](const auto& point){return std::abs(point.x-100)<1e-7&&std::abs(point.z)<1e-7;}))joint=edge.reference;
        check(joint.valid(),"Sewn shell lost its selectable common edge");
        const auto fillet_dialog=[&]() -> PrimitivePropertiesDialog* {
            for(auto* candidate:window.findChildren<QDialog*>())if(auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(candidate);dialog&&dialog->isVisible()&&
                dialog->findChild<QDoubleSpinBox*>("edgeTreatmentPrimary"))return dialog;
            return nullptr;
        };
        auto* fillet_action=window.findChild<QAction*>("filletAction");check(fillet_action&&fillet_action->isEnabled(),"Fillet on a sewn shell is unavailable");
        fillet_action->trigger();flush();check(fillet_dialog(),"Sewn shell Fillet dialog did not open");
        // The ZIMA material-removal algorithm requires a solid. Exercise the
        // supported shell blend through the explicit OCCT method control.
        auto* shell_method=fillet_dialog()->findChild<QCheckBox*>("edgeTreatmentMethodOcct");
        check(shell_method&&shell_method->isEnabled(),"Shell Fillet method control missing");
        shell_method->click();flush();view->fit_all();flush();
        std::optional<QPointF> joint_pixel;std::size_t joint_candidate_index=0;
        for(int y=20;y<view->height()-20&&!joint_pixel;y+=4)for(int x=20;x<view->width()-20&&!joint_pixel;x+=4) {
            const auto candidates=view->selection_candidates_at(QPointF(x,y));
            for(std::size_t i=0;i<candidates.size();++i)if(candidates[i].kind==viewer::CandidateKind::Edge&&
                candidates[i].geometry==viewer::CandidateGeometry::Display&&candidates[i].owner_id==joint.owner_id&&candidates[i].semantic_key==joint.semantic_key)
                {joint_pixel=QPointF(x,y);joint_candidate_index=i;break;}
        }
        check(joint_pixel.has_value(),"Fillet common picker omitted the sewn shell edge");
        const auto send_joint=[&](QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons) {
            QMouseEvent event(type,*joint_pixel,QPointF(view->mapToGlobal(joint_pixel->toPoint())),button,buttons,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();
        };
        send_joint(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
        for(std::size_t i=0;i<joint_candidate_index;++i){send_joint(QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);send_joint(QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);}
        send_joint(QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);send_joint(QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
        fillet_dialog()->findChild<QDoubleSpinBox*>("edgeTreatmentPrimary")->setValue(5);flush();
        fillet_dialog()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        if(fillet_dialog())throw std::runtime_error("Sewn shell Fillet OK failed: "+
            fillet_dialog()->findChild<QLabel*>("featureValidationError")->text().toStdString());
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();std::vector<kernel::BodyResult> fillet_results;
        const auto fillet_saved=document::PartDocument::load(sewing_path,&fillet_results);const auto fillet_id=fillet_saved.history.back().id;
        check(fillet_saved.history.back().feature_kind==document::FeatureKind::Fillet&&!fillet_results.empty()&&
            fillet_results.back().calculation_errors.empty()&&std::abs(fillet_results.back().volume)<1e-9&&
            fillet_results.back().surface_area>14000&&fillet_results.back().surface_area<14400,"GUI Fillet changed shell volume or lost its geometry");
        check(std::ranges::any_of(view->mesh().triangle_references,[&](const auto& face){return face.owner_id==fillet_id&&face.surface_result;})&&
            std::ranges::all_of(view->mesh().triangle_references,[](const auto& face){return face.surface_result;})&&
            std::ranges::all_of(fillet_results.back().mesh.triangle_references,[](const auto& face){return face.surface_result;}),
            "Surface Fillet did not retain the yellow viewer style after native save");
        window.show_tree_item_properties(row(fillet_id));flush();check(fillet_dialog(),"Sewn shell Fillet Properties cannot reopen");
        fillet_dialog()->findChild<QDoubleSpinBox*>("edgeTreatmentPrimary")->setValue(6);flush();fillet_dialog()->reject();flush();
        window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
        check(document::PartDocument::load(sewing_path).find_container(fillet_id)->edge_treatment.primary_size==5,"Sewn shell Fillet Cancel changed its definition");
        undo->trigger();flush();check(!row(fillet_id)&&row(sewing_id),"Sewn shell Fillet Undo removed the shell");redo->trigger();flush();check(row(fillet_id),"Sewn shell Fillet Redo failed");
        window.grab().save(QString::fromStdString((directory/"boundary-surface-ui.png").string()));
        {
            const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
                auto reply=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",std::move(args)}}.dump()));
                if(!reply.ok)throw std::runtime_error(reply.message);flush();return reply;
            };
            const auto name="surface-shell-ui-"+document::PartDocument::create_default().document_id;
            run("new",{{"type","part"},{"name",name}});
            const auto box=zima::test::gui_rectangular_profile(window,10,10,10).data.at("container").get<std::string>();flush();
            window.findChild<QAction*>("applicationModeAction3")->trigger();flush();
            auto* skin_action=window.findChild<QAction*>("surfaceFromSolidAction");
            check(skin_action&&skin_action->isEnabled()&&!skin_action->icon().isNull(),"Surface extraction action or icon missing");
            const auto skin_dialog=[&]()->PrimitivePropertiesDialog* {
                for(auto* dialog:window.findChildren<QDialog*>())
                    if(auto* candidate=dynamic_cast<PrimitivePropertiesDialog*>(dialog);candidate&&candidate->isVisible()&&candidate->findChild<QTableWidget*>("shellFaces"))return candidate;
                return nullptr;
            };
            const auto solid_packet=mesh_packet();skin_action->trigger();flush();
            check(skin_dialog()&&!skin_dialog()->findChild<QDoubleSpinBox*>("shellThickness"),"Surface extraction exposes thickness");
            auto* active_source=skin_dialog()->findChild<QTableWidget*>("shellSourceBody");
            check(active_source&&active_source->item(0,2)->text()==PrimitivePropertiesDialog::tr("Aktivní těleso")&&
                active_source->verticalHeader()->isHidden(),"Active source label is blank or has duplicate row numbering");
            check(!skin_dialog()->findChild<QPushButton*>("containerOriginSelectionButton"),"Surface extraction exposes unrelated placement");
            skin_dialog()->reject();flush();check(mesh_packet()==solid_packet,"Surface extraction Cancel changed solid");
            skin_action->trigger();flush();
            skin_dialog()->findChild<QPushButton*>("shellSelectAll")->click();flush();
            QMouseEvent accept_skin(QEvent::MouseButtonDblClick,QPointF(20,20),QPointF(view->mapToGlobal(QPoint(20,20))),
                Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
            QApplication::sendEvent(view,&accept_skin);flush();check(!skin_dialog(),"Surface extraction middle confirmation failed");
            const auto saved=run("save");
            const auto active=std::ranges::find_if(saved.data,[](const auto& item){return item.value("active",false);});
            check(active!=saved.data.end(),"Surface extraction save returned no active document");
            const auto file=std::filesystem::u8path(active->at("path").template get<std::string>());
            std::vector<kernel::BodyResult> cache;
            const auto native=document::PartDocument::load(file,&cache);const auto skin=native.history.back().id;
            check(native.history.back().is_surface_result()&&native.history.back().shell.thickness==0.&&cache.back().volume==0.&&
                std::abs(cache.back().surface_area-600)<1e-7,"Surface extraction changed geometry or retained volume");
            check(std::ranges::all_of(view->mesh().triangle_references,[](const auto& face){return face.surface_result;}),"Extracted faces are not yellow");
            const auto shell_packet=mesh_packet();const auto revision=run("shell.get",{{"container",skin}}).data.at("revision");
            window.show_tree_item_properties(row(skin));flush();check(skin_dialog(),"Surface extraction Properties cannot reopen");
            check(std::ranges::any_of(view->mesh().triangle_references,[&](const auto& face){return face.owner_id==box;}),
                "Surface extraction edit did not show its real input solid");
            skin_dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!skin_dialog()&&mesh_packet()==shell_packet&&run("shell.get",{{"container",skin}}).data.at("revision")==revision,
                "Unchanged surface extraction recalculated or committed");
            undo->trigger();flush();check(!row(skin)&&row(box),"Surface extraction Undo lost source solid");
            redo->trigger();flush();check(row(skin)&&mesh_packet()==shell_packet,"Surface extraction Redo changed output");
            window.show_tree_item_properties(row(skin));flush();check(skin_dialog(),"Surface extraction editor missing for picking");
            active_source=skin_dialog()->findChild<QTableWidget*>("shellSourceBody");
            const auto source_position=active_source->visualItemRect(active_source->item(0,2)).center();
            for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent click(type,QPointF(source_position),QPointF(active_source->viewport()->mapToGlobal(source_position)),
                    Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(active_source->viewport(),&click);flush();
            }
            check(skin_dialog()->shell_source_selection_active(),"Source field click did not arm replacement");
            view->fit_all();flush();std::optional<QPointF> face_pick;
            for(int y=20;y<view->height()-20&&!face_pick;y+=8)for(int x=20;x<view->width()-20&&!face_pick;x+=8) {
                const auto offered=view->selection_candidates_at(QPointF(x,y));
                if(!offered.empty()&&offered.front().kind==viewer::CandidateKind::Face&&offered.front().owner_id==box)face_pick=QPointF(x,y);
            }
            check(face_pick.has_value(),"Surface extraction offers no input face");
            const auto click_input=[&] {for(auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent click(type,*face_pick,QPointF(view->mapToGlobal(face_pick->toPoint())),
                    type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
                QApplication::sendEvent(view,&click);flush();
            }};
            click_input();
            check(!skin_dialog()->shell_source_selection_active()&&skin_dialog()->pending_value().shell.source_body.empty()&&
                skin_dialog()->pending_value().shell.selected_faces.empty(),"Selecting the current source created a self-reference or selected a face");
            click_input();
            check(skin_dialog()->pending_value().shell.selected_faces.size()==1,"Surface extraction common picker lost the face");
            skin_dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!skin_dialog(),"Surface extraction opening OK failed");
            run("save");cache.clear();const auto opened=document::PartDocument::load(file,&cache);
            check(opened.find_container(skin)->shell.selected_faces.size()==1&&cache.back().volume==0.&&std::abs(cache.back().surface_area-100)<1e-7,
                "Surface extraction opening did not persist");
            window.grab().save(QString::fromStdString((directory/"surface-shell-ui.png").string()));
            {
                auto linked=document::PartDocument::create_default();document::BodyHistoryGraph bodies;
                const auto first=bodies.create_body("First solid");auto a=zima::test::rectangular_feature(linked,{10,10,10});a.placement.x=-15;
                bodies.insert({document::PartHistoryKind::Feature,a.id});
                const auto second=bodies.create_body("Second solid");auto b=zima::test::rectangular_feature(linked,{8,8,20});b.placement.x=15;
                bodies.insert({document::PartHistoryKind::Feature,b.id});
                const auto target=bodies.create_body("Linked surfaces");linked.history={a,b};linked.set_body_history(bodies);linked.resolve_constructions();
                const auto linked_file=directory/"surface-shell-linked-ui.prtz";
                linked.save(linked_file,fixture_kernel.evaluate_history(linked.kernel_operations()));
                check(window.open_document_path(QString::fromStdString(linked_file.string())),"Linked surface fixture cannot open");flush();
                run("body.activate",{{"body",target}});view->fit_all();flush();
                window.findChild<QAction*>("applicationModeAction3")->trigger();flush();
                check(skin_action->isEnabled(),"Surface extraction is disabled in an empty later Body");
                const auto click_face=[&](const std::string& owner) {
                    std::optional<QPointF> position;
                    for(int y=20;y<view->height()-20&&!position;y+=6)for(int x=20;x<view->width()-20&&!position;x+=6) {
                        const auto offered=view->selection_candidates_at(QPointF(x,y));
                        if(!offered.empty()&&offered.front().kind==viewer::CandidateKind::Face&&offered.front().owner_id==owner)position=QPointF(x,y);
                    }
                    check(position.has_value(),"Common picker offers no preceding source-solid face");
                    for(auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                        QMouseEvent event(type,*position,QPointF(view->mapToGlobal(position->toPoint())),
                            type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
                        QApplication::sendEvent(view,&event);flush();
                    }
                };
                const auto solid_scene=mesh_packet();skin_action->trigger();flush();
                check(skin_dialog()&&skin_dialog()->shell_source_selection_active(),"Empty target does not arm source entry");
                click_face(a.id);check(skin_dialog()->pending_value().shell.source_body==first&&skin_dialog()->pending_value().shell.selected_faces.empty(),"Source click selected a face instead of assigning the solid");
                auto* source_table=skin_dialog()->findChild<QTableWidget*>("shellSourceBody");check(source_table,"Shared source reference entry missing");
                check(source_table->item(0,2)->text()=="First solid","Selected source name is not visible");
                auto* source_eye=source_table->cellWidget(0,3)->findChild<QToolButton*>();check(source_eye&&source_eye->isEnabled(),"Source inspection eye unavailable");
                source_eye->click();flush();check(skin_dialog()->shell_source_inspected()&&!skin_dialog()->shell_source_selection_active(),"Inspection armed source selection");
                skin_dialog()->resize(skin_dialog()->width()+120,skin_dialog()->height()+160);flush();
                skin_dialog()->reject();flush();check(mesh_packet()==solid_scene,"External extraction Cancel changed a source or target");
                skin_action->trigger();flush();click_face(a.id);click_face(a.id);
                check(skin_dialog()->pending_value().shell.selected_faces.size()==1,"External face removal did not consume common candidate");
                skin_dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!skin_dialog(),"Linked surface OK did not close");
                run("save");std::vector<kernel::BodyResult> linked_cache;auto linked_saved=document::PartDocument::load(linked_file,&linked_cache);
                const auto extracted=linked_saved.history.back().id;
                auto extracted_body=linked_cache.back().body_outputs.at(target).get();
                // Ordinary model interaction deliberately defers aggregate
                // properties. A fresh kernel must still be able to measure the
                // exact persisted skin without relying on the creating cache.
                kernel::OcctKernel reopened_kernel;reopened_kernel.ensure_body_properties(extracted_body);
                check(linked_saved.find_container(extracted)->shell.source_body==first&&
                    std::abs(linked_cache.back().body_outputs.at(first)->volume-1000)<1e-7&&
                    std::abs(extracted_body.surface_area-100)<1e-7,"Linked extraction consumed its source or lost geometry");
                const auto extracted_scene=mesh_packet();const auto unchanged_revision=run("shell.get",{{"container",extracted}}).data.at("revision");
                window.show_tree_item_properties(row(extracted));flush();check(skin_dialog(),"Linked extraction Properties cannot reopen");
                skin_dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                check(!skin_dialog()&&mesh_packet()==extracted_scene&&run("shell.get",{{"container",extracted}}).data.at("revision")==unchanged_revision,"Unchanged linked extraction changed geometry or committed");
                window.show_tree_item_properties(row(extracted));flush();source_table=skin_dialog()->findChild<QTableWidget*>("shellSourceBody");
                QMetaObject::invokeMethod(source_table,"cellPressed",Qt::DirectConnection,Q_ARG(int,0),Q_ARG(int,2));flush();click_face(b.id);
                check(skin_dialog()->pending_value().shell.source_body==second&&skin_dialog()->pending_value().shell.selected_faces.empty(),"Source replacement retained old removal references");
                skin_dialog()->reject();flush();check(mesh_packet()==extracted_scene,"Source replacement Cancel changed geometry");
                window.show_tree_item_properties(row(extracted));flush();source_table=skin_dialog()->findChild<QTableWidget*>("shellSourceBody");
                source_table->cellWidget(0,1)->findChild<QPushButton*>()->click();flush();
                check(skin_dialog()->pending_value().shell.source_body.empty()&&skin_dialog()->shell_source_selection_active()&&!skin_dialog()->shell_source_inspected(),"Clearing source did not retire inspection and reactivate entry");
                skin_dialog()->reject();flush();undo->trigger();flush();check(!row(extracted),"Linked extraction Undo failed");
                redo->trigger();flush();check(row(extracted)&&mesh_packet()==extracted_scene,"Linked extraction Redo changed output");
                check(window.open_document_path(QString::fromStdString(linked_file.string())),"Linked extraction native file cannot reopen");flush();
                window.grab().save(QString::fromStdString((directory/"surface-shell-linked-ui.png").string()));
            }
        }
        {
            auto limited=document::PartDocument::create_default();document::BodyHistoryGraph history;
            const auto limited_body=history.create_body("Curved angular end");
            auto target=document::create_general_surface();
            const std::array<kernel::Vec3,4> corners{{{-30,5,-10},{30,5,-10},{30,7,10},{-30,5,10}}};
            for(unsigned i=0;i<4;++i) {
                target.general_surface.boundaries[i]=document::create_general_surface_curve(target);
                auto& curve=*target.general_surface.boundaries[i].curve;curve.curve_type=document::Curve3DType::Polyline;curve.curve_points.clear();
                for(auto p:{corners[i],corners[(i+1)%4]}){auto point=document::create_owned_point(curve.id);point.origin=p;curve.curve_points.push_back(point);}
            }
            auto sketch=sketcher::Sketch::create_default();sketch.plane=sketcher::SketchPlane::XZ;sketch.plane_auto=false;sketch.refresh_default_frame();
            static_cast<void>(sketch.add_rectangle(10,0,20,5));const auto axis=sketch.add_segment(0,-1,0,6);sketch.set_segment_centerline(axis,true);
            auto feature=document::PartDocument::create_feature_container(sketch.id);sketch.owner_container_id=feature.id;
            feature.feature.axis_segment_id=axis;feature.feature.sides[0].operation=document::FeatureSideOperation::Revolution;
            feature.feature.sides[0].angle_degrees=20;
            for(const auto& item:{target,feature})history.insert({document::PartHistoryKind::Feature,item.id});
            limited.history={target,feature};limited.sketches={sketch};limited.set_body_history(history);limited.resolve_constructions();
            const auto file=directory/"rotation-general-surface-ui.prtz";
            limited.save(file,fixture_kernel.evaluate_history(limited.kernel_operations()));
            check(window.open_document_path(QString::fromStdString(file.string())),"Curved angular end fixture cannot open");flush();
            check(window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",limited_body}}}}.dump())).ok,
                "Curved angular end Body cannot activate");flush();
            const auto editor=[&]{return dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));};
            window.show_tree_item_properties(row(feature.id));flush();check(editor(),"Rotation Properties cannot reopen");
            editor()->findChild<QComboBox*>("featureSideEnd0")->setCurrentIndex(2);flush();
            check(!editor()->requires_planar_end_target(),"Rotation still filters out original general surfaces");
            auto* targets=editor()->findChild<QTableWidget*>("featureSideTargets0");
            check(targets&&targets->isVisible()&&targets->item(0,3),"Rotation target table missing");
            const auto input=targets->visualItemRect(targets->item(0,3)).center();
            for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent arm(type,QPointF(input),QPointF(targets->viewport()->mapToGlobal(input)),Qt::LeftButton,
                    type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(targets->viewport(),&arm);flush();
            }
            view->fit_all();flush();
            std::optional<QPointF> target_pick;std::size_t target_index{};
            for(int y=20;y<view->height()-20&&!target_pick;y+=8)for(int x=20;x<view->width()-20&&!target_pick;x+=8) {
                const auto offered=view->selection_candidates_at(QPointF(x,y));
                for(std::size_t i=0;i<offered.size();++i)if(offered[i].kind==viewer::CandidateKind::Face&&offered[i].owner_id==target.id&&
                    offered[i].semantic_key=="surface:from:"+target.feature_id){target_pick=QPointF(x,y);target_index=i;break;}
            }
            check(target_pick.has_value(),"Rotation common picker omitted its real original surface");
            const auto select_target=[&](QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons) {
                QMouseEvent event(type,*target_pick,QPointF(view->mapToGlobal(target_pick->toPoint())),button,buttons,Qt::NoModifier);
                QApplication::sendEvent(view,&event);flush();
            };
            select_target(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
            for(std::size_t i=0;i<target_index;++i){select_target(QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);select_target(QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);}
            select_target(QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);select_target(QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
            check(editor()->pending_value().feature.sides[0].targets.size()==1&&
                editor()->pending_value().feature.sides[0].targets.front().reference.owner_id==target.id,"Rotation common picker lost curved target");
            window.grab().save(QString::fromStdString((directory/"rotation-general-surface-properties.png").string()));
            editor()->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Curved Revolution Up To OK failed");
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();std::vector<kernel::BodyResult> cache;
            const auto saved=document::PartDocument::load(file,&cache);
            check(saved.find_container(feature.id)->feature.sides[0].rotation_extent==document::FeatureRotationExtent::UpTo&&
                saved.find_container(feature.id)->feature.sides[0].targets.front().reference.owner_id==target.id&&cache.back().calculation_errors.empty()&&cache.back().volume>0.,
                "Curved rotation GUI lost native extent, reference or solid");
            const auto before=mesh_packet();window.show_tree_item_properties(row(feature.id));flush();check(editor(),"Curved Up To editor cannot reopen");
            editor()->reject();flush();check(mesh_packet()==before,"Curved Up To Cancel changed its result");
        }
        std::cout<<"Boundary/fill/sewing GUI: common picking, middle confirmation, native save, edit, Cancel, unchanged OK, surface extraction and curved Revolution Up To passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
