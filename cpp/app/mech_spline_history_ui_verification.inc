// Exercise the actual Tree mouse path against an isolated native fixture.
int verify_mech_spline_history_ui(QApplication& application,AssemblyWorkspaceWindow& window,
        const std::filesystem::path& directory,const std::filesystem::path& source) {
    const auto check=[](bool value,const char* message){if(!value)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    try {
        std::filesystem::create_directories(directory);
        const auto file=directory/"spline-history-gui.prtz";
        std::filesystem::copy_file(source,file,std::filesystem::copy_options::overwrite_existing);
        const auto initial=document::PartDocument::load(file);
        const auto parent=*std::ranges::find(initial.history,document::FeatureKind::MechSpline,&document::HistoryContainer::feature_kind);
        const auto* body=initial.body_owner_for_object(parent.id);check(body,"Spline history GUI Body missing");
        const auto body_id=body->scope.id;
        const auto first=static_cast<std::size_t>(std::ranges::find(body->entries,parent.id,&document::PartHistoryEntry::id)-body->entries.begin());
        const auto end=body->entries.size();
        const auto* cut=initial.find_container(parent.id+":cut");check(cut,"Spline history GUI cutter missing");
        const auto has_axis=[&](const kernel::ViewerMesh& mesh) {
            return std::ranges::any_of(mesh.edges,[&](const auto& edge) {
                return edge.reference.owner_id==cut->feature.sketch_id&&
                    edge.reference.semantic_key=="segment:"+cut->feature.axis_segment_id;
            });
        };
        window.resize(1500,1100);window.show();
        check(window.open_document_path(QString::fromStdWString(file.wstring())),"History GUI fixture did not open");flush();
        check(window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",body_id}}}}.dump())).ok,"History GUI Body activation failed");flush();
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));
        auto* tree=window.findChild<QTreeWidget*>("documentTree");check(view&&tree,"History GUI View/Tree missing");
        const auto row=[&](const std::string& id,const char* role)->QTreeWidgetItem* {
            for(QTreeWidgetItemIterator it(tree);*it;++it)
                if((*it)->data(0,Qt::UserRole).toString().toStdString()==id&&(*it)->data(0,Qt::UserRole+3)==role)return *it;
            return nullptr;
        };
        const auto save=[&] {
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            return document::PartDocument::load(file);
        };
        const auto drag=[&](bool after) {
            auto* feature=row(parent.id,"part-container");auto* marker=row(body_id,"part-insert-here");
            check(feature&&marker,"History GUI marker/compound row missing");
            for(auto* p=feature->parent();p;p=p->parent())p->setExpanded(true);
            feature->setExpanded(false);tree->scrollToItem(feature);flush();
            const auto start=QPointF(tree->visualItemRect(marker).center());
            const auto rect=tree->visualItemRect(feature);
            const auto finish=QPointF(rect.center().x(),after?rect.bottom()+2:rect.top()+1);
            auto* viewport=tree->viewport();
            for(auto type:{QEvent::MouseButtonPress,QEvent::MouseMove,QEvent::MouseButtonRelease}) {
                const auto point=type==QEvent::MouseButtonPress?start:finish;
                QMouseEvent event(type,point,QPointF(viewport->mapToGlobal(point.toPoint())),
                    type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                    type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
                QApplication::sendEvent(viewport,&event);flush();
            }
            const auto saved=save();
            check(saved.body_history.find(body_id)->cursor==(after?end:first),"Tree mouse drag did not move across compound history");
            check(saved.reference_errors==initial.reference_errors,"Tree mouse drag discarded unresolved feature state");
            check(!view->mesh().triangles.empty(),"Tree mouse drag lost preceding material");
            check(!has_axis(view->mesh()),"Hidden/downstream cutter axis leaked into the View");
        };
        for(int pass=0;pass<3;++pass){drag(false);drag(true);}
        window.findChild<QAction*>("undoAction")->trigger();flush();
        check(save().body_history.find(body_id)->cursor==first,"History GUI Undo failed");
        window.findChild<QAction*>("redoAction")->trigger();flush();
        check(save().body_history.find(body_id)->cursor==end,"History GUI Redo failed");
        if(initial.reference_errors.empty()) {
            auto* feature=row(parent.id,"part-container");check(feature,"History GUI spline row missing");
            check(!feature->data(0,Qt::UserRole+40).toBool(),"Valid spline is falsely red in the Tree");
            check(window.execute_console_command("regenerate").ok,"Spline GUI regeneration failed");flush();
            feature=row(parent.id,"part-container");
            check(feature&&!feature->data(0,Qt::UserRole+40).toBool(),"Valid spline turned red after regeneration");
            window.show_tree_item_properties(feature);flush();
            auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("mechSplinePropertiesDialog"));
            check(dialog,"History GUI spline Properties missing");
            for(std::size_t side=0;side<2;++side)
                check(dialog->pending_value().feature.sides[side].angle_degrees==parent.feature.sides[side].angle_degrees,"Opening Properties replaced an authored runout angle");
            const auto preview=view->transient_edges();check(!preview.empty(),"History GUI spline preview missing");
            check(std::ranges::any_of(view->mesh().dimensions,[&](const auto& d){return d.reference.owner_id==parent.id&&d.reference.semantic_key=="parameter:spline_major";}),"Existing spline Properties omitted live dimensions");
            window.grab().save(QString::fromStdWString((directory/"spline-history-properties.png").wstring()));
            dialog->reject();flush();
            const auto before=window.execute_console_command("documents").data;
            const auto calls=kernel::body_calculation_count.load();
            feature=row(parent.id,"part-container");tree->scrollToItem(feature);flush();
            const auto p=QPointF(tree->visualItemRect(feature).center());
            for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease,QEvent::MouseButtonDblClick}) {
                QMouseEvent event(type,p,QPointF(tree->viewport()->mapToGlobal(p.toPoint())),Qt::LeftButton,
                    type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
                QApplication::sendEvent(tree->viewport(),&event);flush();
            }
            const auto& selected=view->container_inspection_wire();
            check(selected.size()==preview.size(),"Ordinary spline inspection retained the untrimmed wire");
            for(std::size_t i=0;i<preview.size();++i) {
                check(selected[i].points.size()==preview[i].points.size(),"Spline inspection stroke changed from Properties");
                for(std::size_t j=0;j<preview[i].points.size();++j) {
                    const auto a=selected[i].points[j],b=preview[i].points[j];
                    check(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<1.e-8,"Spline inspection moved a clipped stroke");
                }
            }
            check(kernel::body_calculation_count.load()==calls&&window.execute_console_command("documents").data==before,
                "Spline selection/inspection calculated or committed");
        }
        window.grab().save(QString::fromStdWString((directory/"spline-history-gui.png").wstring()));
        std::cout<<"Spline history mouse movement, retained errors, axis visibility, preview, Undo/Redo and native Save passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
