// Real component context-menu regression; all documents are synthetic copies.
int verify_assembly_visibility_view(QApplication& application,
        const std::filesystem::path& directory) {
    using namespace zima;
    try {
        const auto check=[](bool ok,const char* message) {
            if(!ok)throw std::runtime_error(message);
        };
        kernel::OcctKernel kernel;
        auto part=document::PartDocument::create_default();
        part.history.push_back(test::rectangular_feature(part,{20,30,40}));
        const auto boundaries=kernel.evaluate_history(part.kernel_operations());
        const auto part_path=directory/"visibility-source.prtz";
        part.save(part_path,boundaries);
        workspace::Workspace fixture;
        fixture.add_part(part,boundaries,part_path);
        auto sub=assembly::AssemblyDocument::create_default();
        const auto sub_id=sub.document_id;
        const auto sub_file=directory/"visibility-sub.asmz";
        fixture.add_assembly(sub,sub_file);
        const auto inner=fixture.insert_open_part(sub_id,part.document_id,"Inner");
        sub=fixture.open_assembly(sub_id)->session.document();
        sub.find_occurrence(inner)->placement={80,20,10,0,0,35};
        fixture.open_assembly(sub_id)->session.commit(sub);sub.save(sub_file);
        auto top=assembly::AssemblyDocument::create_default();
        const auto top_id=top.document_id;
        const auto top_file=directory/"visibility-top.asmz";
        fixture.add_assembly(top,top_file);
        const auto outer=fixture.insert_open_assembly(top_id,sub_id,"Group");
        const auto other=fixture.insert_open_part(top_id,part.document_id,"Other");
        top=fixture.open_assembly(top_id)->session.document();
        top.find_occurrence(outer)->placement={1000,100,50,0,25,0};
        top.find_occurrence(other)->placement={-700,-100,0,0,0,0};
        top.save(top_file);
        const auto outer_path=assembly::InstancePath{{outer}}.encoded();
        const auto inner_path=assembly::InstancePath{{outer,inner}}.encoded();
        const auto other_path=assembly::InstancePath{{other}}.encoded();
        app::AssemblyWorkspaceWindow window(QString::fromStdString(directory.string()));
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_HIDDEN_WINDOWS"))
            window.setAttribute(Qt::WA_DontShowOnScreen);
        window.resize(1200,850);window.show();
        const auto flush=[&] {
            application.processEvents();
            QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
            application.processEvents();
        };
        check(window.open_document_path(QString::fromStdString(sub_file.string()))&&
            window.open_document_path(QString::fromStdString(top_file.string())),
            "Cannot open visibility fixture");flush();
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));
        auto* tree=window.findChild<QTreeWidget*>("documentTree");
        check(view&&tree,"Missing visibility View/Tree");
        auto* tabs=window.findChild<QTabBar*>("documentTabs");
        check(tabs,"Missing document tabs");
        const auto select_tab=[&](const std::string& id) {
            for(int i=0;i<tabs->count();++i)if(tabs->tabData(i).toString().toStdString()==id){tabs->setCurrentIndex(i);flush();return;}
            throw std::runtime_error("Camera verification tab missing");
        };
        // The progress message between retiring a model and publishing the
        // next one pumps paints. Force a repaint there, as an exposed window
        // would, and reject a frame built with the outgoing geometry.
        const auto close_visible_model=[&] {
            struct PaintProbe final : QObject {
                viewer::MeshView* view{};
                int messages{},attempts{},stale{};
                bool probing{};
                bool eventFilter(QObject* object,QEvent* event) override {
                    if(object==view) {
                        if(probing&&event->type()==QEvent::Paint)++stale;
                    } else if(event->type()==QEvent::DynamicPropertyChange&&
                        static_cast<QDynamicPropertyChangeEvent*>(event)->propertyName()=="operationMessage"&&
                        ++messages==2) {
                        ++attempts;
                        probing=true;
                        view->repaint();
                        probing=false;
                    }
                    return false;
                }
            } probe;
            probe.view=view;
            auto* progress=window.findChild<QProgressBar*>("fileOperationProgress");
            check(progress&&view->updatesEnabled()&&view->isVisible(),"Missing active View before close");
            progress->installEventFilter(&probe);
            view->installEventFilter(&probe);
            // A modal Save prompt would block unattended GUI verification.
            // Cancel it and fail the test instead of discarding any changes.
            bool prompted=false;
            QTimer cancel_prompt;
            QObject::connect(&cancel_prompt,&QTimer::timeout,&window,[&]{
                if(auto* box=qobject_cast<QMessageBox*>(application.activeModalWidget());
                   box&&box->parentWidget()==&window&&box->button(QMessageBox::Cancel)) {
                    prompted=true;
                    box->button(QMessageBox::Cancel)->click();
                }
            });
            cancel_prompt.start(100);
            tabs->tabCloseRequested(tabs->currentIndex());flush();
            check(!prompted,"Unexpected Save prompt during clean model close");
            check(probe.attempts==1,"Did not exercise the close progress repaint");
            check(!probe.stale,"Repainted outgoing model after retiring its origin visibility context");
            check(view->updatesEnabled(),"View remained frozen after closing a model");
        };
        auto peer=document::PartDocument::create_default();
        const auto peer_file=directory/"visibility-camera-peer.prtz";
        peer.save(peer_file);
        const auto visible=[&](const std::string& path) {
            return std::ranges::any_of(view->mesh().triangle_references,
                [&](const auto& reference){return reference.instance_path.starts_with(path);});
        };
        const auto toggle=[&](const std::string& path,bool hide) {
            QTreeWidgetItem* row=nullptr;
            for(QTreeWidgetItemIterator it(tree);*it;++it)
                if((*it)->data(0,Qt::UserRole+1).toString().toStdString()==path&&
                   (*it)->data(0,Qt::UserRole).toString().toStdString()==
                       assembly::InstancePath::decode(path).occurrence_ids.back()) {
                    row=*it;break;
                }
            check(row,"Visibility occurrence row missing");
            for(auto* parent=row->parent();parent;parent=parent->parent())parent->setExpanded(true);
            tree->scrollToItem(row);flush();bool invoked=false;
            QTimer::singleShot(0,&window,[&] {
                auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());
                if(!menu)return;
                for(auto* action:menu->actions())if(action->text()==QObject::tr(hide?"Skrýt":"Zobrazit")) {
                    invoked=true;menu->setActiveAction(action);
                    QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                    QApplication::sendEvent(menu,&enter);return;
                }
                menu->close();
            });
            tree->customContextMenuRequested(tree->visualItemRect(row).center());flush();
            check(invoked,"Visibility context action missing");
            check(visible(path)==!hide,"Visibility action left incorrect scene geometry");
        };
        // The rotated subassembly and the independent occurrence share a Part.
        // Rechecking unchanged dependencies must not duplicate the large exact
        // material packet when no other reader owns it.
        auto* regenerate=window.findChild<QAction*>("regenerateDocumentAction");
        check(regenerate&&regenerate->isEnabled(),"Missing nested Assembly regeneration action");
        regenerate->trigger();flush();
        const auto calls=kernel::body_calculation_count.load();
        {
            const auto copies=view->property("assemblyAnnotationReferenceCopyCount").toULongLong();
            const auto builds=view->reference_mesh_build_count();
            const auto publication=view->base_mesh_revision();
            const auto camera=view->camera_state();
            const auto vertices=view->mesh().vertices;
            const auto faces=view->mesh().triangle_references;
            regenerate->trigger();flush();
            check(view->base_mesh_revision()==publication&&view->reference_mesh_build_count()==builds&&
                kernel::body_calculation_count.load()==calls&&view->camera_state()==camera,
                "Unchanged nested regeneration invalidated the material or camera");
            check(view->mesh().vertices==vertices&&view->mesh().triangle_references==faces&&
                visible(inner_path)&&visible(other_path),"Nested regeneration changed display coordinates or ownership");
            if(!qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_ANNOTATION_REFERENCE_ORACLE"))
                check(view->property("assemblyAnnotationReferenceCopyCount").toULongLong()==copies,
                    "Unchanged nested regeneration copied a private material packet");
        }
        const auto show_all=[&](const std::string& path) {
            auto* row=zima::app::model_tree_root(tree);
            if(!path.empty()) {
                row=nullptr;
                for(QTreeWidgetItemIterator it(tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole+1).toString().toStdString()==path&&
                            (*it)->data(0,Qt::UserRole).toString().toStdString()==
                                assembly::InstancePath::decode(path).occurrence_ids.back()){row=*it;break;}
            }
            check(row,"Show all scope row missing");
            for(auto* parent=row->parent();parent;parent=parent->parent())parent->setExpanded(true);
            tree->scrollToItem(row);flush();bool invoked=false;
            QTimer::singleShot(0,&window,[&] {
                auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
                for(auto* action:menu->actions())if(action->objectName()=="assemblyShowAllAction") {
                    invoked=true;menu->setActiveAction(action);
                    QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                    QApplication::sendEvent(menu,&enter);return;
                }
                menu->close();
            });
            tree->customContextMenuRequested(tree->visualItemRect(row).center());flush();
            check(invoked,"Show all context action missing");
        };
        unsigned actions=0;
        for(const auto mode:{viewer::ProjectionMode::Orthographic,viewer::ProjectionMode::Perspective}) {
            // Set a completed oblique camera, not an in-flight orientation animation.
            view->set_camera_frame({300,400,500},{-2,-3,-5},{0,0,1},mode,2000,43.0);
            view->fit_all();
            auto camera=view->camera_state();camera[4]*=1.7F;
            camera[5]=53;camera[6]=-37;camera[8]=11;camera[9]=-7;camera[10]=3;
            view->set_camera_state(camera,43.0);flush();camera=view->camera_state();
            const auto anchor=view->camera_viewport_anchor();
            const auto ray=view->ray_at({173,217});
            check(ray.has_value(),"Missing camera ray");
            const auto unchanged=[&] {
                if(view->camera_state()!=camera) {
                    std::cerr<<"Camera changed at action "<<actions<<", projection "<<int(mode)<<'\n';
                    for(std::size_t i=0;i<camera.size();++i)
                        if(view->camera_state()[i]!=camera[i])std::cerr<<i<<": "<<camera[i]<<" -> "<<view->camera_state()[i]<<'\n';
                }
                check(view->camera_state()==camera&&view->projection_mode()==mode&&
                    view->camera_field_of_view()==43.0&&view->camera_viewport_anchor()==anchor,
                    "Visibility changed camera rotation, zoom, pan or orbit pivot");
                const auto actual_ray=view->ray_at({173,217});
                check(actual_ray.has_value(),"Visibility lost the camera ray");
                // Near/far clipping legitimately follows the visible geometry.
                // Compare the infinite viewing line, not its near-plane origin.
                const auto& a=actual_ray->first;const auto& b=ray->first;
                const auto& d=ray->second;const auto& e=actual_ray->second;
                const double along=(a.x-b.x)*d.x+(a.y-b.y)*d.y+(a.z-b.z)*d.z;
                const double separation=std::hypot(a.x-b.x-along*d.x,
                    a.y-b.y-along*d.y,a.z-b.z-along*d.z);
                const double direction_error=std::hypot(d.x-e.x,d.y-e.y,d.z-e.z);
                if(separation>.005||direction_error>1e-5)
                    std::cerr<<"Ray change at action "<<actions<<": distance="<<separation
                        <<" direction="<<direction_error<<'\n';
                check(separation<=.005&&direction_error<=1e-5,
                    "Visibility changed the world-space viewing line");
                check(kernel::body_calculation_count.load()==calls,
                    "Visibility invoked a solid calculation");
                ++actions;
            };
            // Repeated same-Part occurrences, nested source, and an empty scene.
            toggle(other_path,true);unchanged();
            toggle(inner_path,true);unchanged();
            show_all(outer_path);unchanged();
            check(visible(inner_path)&&!visible(other_path),"Subassembly Show all escaped its owning scope");
            show_all({});unchanged();
            check(visible(inner_path)&&visible(other_path),"Root Show all did not restore components");
            const auto before_noop=window.execute_console_command("documents").data;
            show_all({});unchanged();
            check(window.execute_console_command("documents").data==before_noop,"Repeated Show all changed document revision");
            for(const auto& path:{other_path,outer_path,inner_path})
                for(int repetition=0;repetition<2;++repetition) {
                    toggle(path,true);unchanged();
                    if(path!=other_path)check(visible(other_path),"Hiding one occurrence hid another source instance");
                    toggle(path,false);unchanged();
                }
            toggle(other_path,true);unchanged();toggle(outer_path,true);unchanged();
            check(view->mesh().triangles.empty(),"Last hidden component still has triangles");
            for(const auto* name:{"undoAction","redoAction","undoAction","undoAction"}) {
                auto* action=window.findChild<QAction*>(name);
                check(action&&action->isEnabled(),"Visibility Undo/Redo unavailable");
                action->trigger();flush();unchanged();
            }
            check(visible(other_path)&&visible(outer_path),"Undo did not restore both occurrences");
            // Opening a new tab must remember the outgoing Assembly just as
            // switching between existing tabs does. Closing it restores that View.
            check(window.open_document_path(QString::fromStdString(peer_file.string())),"Cannot open camera peer");flush();
            select_tab(top_id);unchanged();
            select_tab(peer.document_id);
            view->set_camera_frame({-100,200,300},{2,-1,-3},{0,1,0},mode,500,39.0);
            auto peer_camera=view->camera_state();peer_camera[4]*=1.3F;peer_camera[5]=-13;peer_camera[6]=21;
            view->set_camera_state(peer_camera,39.0);flush();peer_camera=view->camera_state();
            select_tab(top_id);unchanged();select_tab(peer.document_id);
            check(view->camera_state()==peer_camera&&view->camera_field_of_view()==39.0,"Peer tab lost its independent camera");
            check(window.open_document_path(QString::fromStdString(top_file.string())),"Cannot reactivate open Assembly");flush();unchanged();
            select_tab(peer.document_id);
            close_visible_model();unchanged();
            check(visible(other_path)&&visible(outer_path),"Closing peer did not restore Assembly geometry");
        }
        // Close an Assembly with multiple occurrence origins onto a Part.
        check(window.open_document_path(QString::fromStdString(peer_file.string())),"Cannot reopen camera peer");flush();
        // Use an independent source. The visibility edits above can leave the
        // nested source dirty and would bring up a Save prompt on close.
        auto fresh=document::PartDocument::create_default();
        fresh.history.push_back(test::rectangular_feature(fresh,{30,30,30}));
        const auto fresh_boundaries=kernel.evaluate_history(fresh.kernel_operations());
        const auto fresh_file=directory/"visibility-fresh.prtz";
        fresh.save(fresh_file,fresh_boundaries);
        fixture.add_part(fresh,fresh_boundaries,fresh_file);
        const auto closing=assembly::AssemblyDocument::create_default();
        const auto closing_file=directory/"visibility-closing.asmz";
        fixture.add_assembly(closing,closing_file);
        const auto first=fixture.insert_open_part(closing.document_id,fresh.document_id,"First");
        const auto second=fixture.insert_open_part(closing.document_id,fresh.document_id,"Second");
        auto pair=fixture.open_assembly(closing.document_id)->session.document();
        pair.find_occurrence(first)->placement={50,0,0,0,0,0};
        pair.find_occurrence(second)->placement={-50,0,0,0,0,0};
        pair.save(closing_file);
        check(window.open_document_path(QString::fromStdString(closing_file.string())),"Cannot open closing Assembly");flush();
        check(!view->mesh().triangles.empty(),"Missing outgoing Assembly geometry");
        close_visible_model();
        check(tabs->tabData(tabs->currentIndex()).toString().toStdString()==peer.document_id&&
              view->mesh().triangles.empty(),"Closing Assembly did not restore the Part");
        std::cout<<"PASS Assembly visibility: "<<actions
            <<" real visibility/tab actions; two projections, nested and repeated occurrences, empty scene, open/switch/close; camera/viewing-line preservation and zero solid calculations.\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
