int verify_nested_activation_menu(QApplication& application,const std::filesystem::path& directory) {
    using namespace zima;
    try {
        const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
        const auto material=[](const kernel::ViewerMesh& mesh) {
            // Part activation may reindex the packet while appending the exact
            // active occurrence. Compare referenced triangles, not unused vertex
            // storage or the order in which passive/active packets were appended.
            std::vector<std::tuple<std::string,std::string,std::string,std::array<double,9>>> result;
            for(std::size_t i=0;i<mesh.triangle_references.size();++i) {
                const auto& ref=mesh.triangle_references[i];std::array<double,9> coordinates{};
                for(int v=0;v<3;++v) {
                    const auto& point=mesh.vertices.at(mesh.triangles.at(3*i+v));
                    coordinates[3*v]=point.x;coordinates[3*v+1]=point.y;coordinates[3*v+2]=point.z;
                }
                result.emplace_back(ref.owner_id,ref.semantic_key,ref.instance_path.get(),coordinates);
            }
            std::ranges::sort(result);return result;
        };
        auto part=document::PartDocument::create_default();
        part.history.push_back(test::rectangular_feature(part,{10,12,14}));
        kernel::OcctKernel kernel;const auto bodies=kernel.evaluate_history(part.kernel_operations());
        const auto part_file=directory/"activation-leaf.prtz";part.save(part_file,bodies);
        auto inner=assembly::AssemblyDocument::create_default();
        auto leaf=assembly::AssemblyDocument::create_part_occurrence("Leaf",part.document_id,part_file,bodies.back());
        const auto leaf_id=leaf.occurrence_id;inner.components.push_back(leaf);
        const auto inner_file=directory/"activation-inner.asmz";inner.save(inner_file);
        auto middle=assembly::AssemblyDocument::create_default();
        auto branch=assembly::AssemblyDocument::create_assembly_occurrence("Inner",inner.document_id,inner_file,inner);
        const auto branch_id=branch.occurrence_id;middle.components.push_back(branch);
        const auto middle_file=directory/"activation-middle.asmz";middle.save(middle_file);
        auto root=assembly::AssemblyDocument::create_default();
        for(int i=0;i<2;++i) {
            auto node=assembly::AssemblyDocument::create_assembly_occurrence("Repeated",middle.document_id,middle_file,middle);
            node.placement.x=40.*i;root.components.push_back(std::move(node));
        }
        const auto root_file=directory/"activation-root.asmz";root.save(root_file);
        for(const bool use_view:{false,true})for(const bool select_part:{false,true}) {
            app::AssemblyWorkspaceWindow window(QString::fromStdString(directory.string()));
            window.setAttribute(Qt::WA_DontShowOnScreen);window.resize(1100,850);window.show();
            const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);};
            check(window.open_document_path(QString::fromStdString(root_file.string())),"Cannot open nested menu fixture");flush();
            auto* tree=window.findChild<QTreeWidget*>("documentTree");
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());
            check(tree&&view,"Nested menu View/Tree missing");
            const auto original_material=material(view->mesh());
            const auto calculations=kernel::body_calculation_count.load();
            for(int repeat=0;repeat<2;++repeat) {
                auto path=assembly::InstancePath{{root.components[repeat].occurrence_id,branch_id}};
                if(select_part)path.occurrence_ids.push_back(leaf_id);
                const auto encoded=path.encoded();
                const auto expected=select_part?part.document_id:inner.document_id;
                tree->collapseAll();
                const auto invoke=[&] {
                    std::cerr<<"Nested menu view="<<use_view<<" part="<<select_part<<" repeat="<<repeat
                        <<" active="<<window.active_occurrence_path_for_test()<<'\n';
                    bool offered=false;
                    QPoint tree_position;
                    if(use_view)view->confirm_occurrence(encoded);
                    else {
                        QTreeWidgetItem* row{};
                        for(QTreeWidgetItemIterator it(tree);*it;++it)
                            if((*it)->data(0,Qt::UserRole+1).toString().toStdString()==encoded&&
                               (*it)->data(0,Qt::UserRole+3).toString().endsWith("-occurrence")){row=*it;break;}
                        check(row,"Nested occurrence row missing");
                        for(auto* parent=row->parent();parent;parent=parent->parent())parent->setExpanded(true);
                        tree->setCurrentItem(row);tree->scrollToItem(row);flush();
                        tree_position=tree->visualItemRect(row).center();
                    }
                    QTimer::singleShot(0,&window,[&] {
                        auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());
                        if(!menu)for(auto* child:window.findChildren<QMenu*>())if(child->isVisible())menu=child;
                        auto* action=menu?menu->findChild<QAction*>("activateComponentAction"):nullptr;
                        const bool active=window.active_occurrence_path_for_test()==encoded;
                        const auto icon=app::resource_icon(active?"active-check":select_part?"part":"assembly");
                        offered=action&&action->isEnabled()&&!action->isCheckable()&&
                            action->text()==(active?QObject::tr("Aktivní"):QObject::tr("Aktivovat"))&&
                            !action->icon().isNull()&&action->icon().pixmap(20).toImage()==icon.pixmap(20).toImage()&&
                            menu->actions().front()==action&&menu->actions().value(1)==menu->findChild<QAction*>("openComponentSourceAction")&&
                            bool(menu->findChild<QAction*>("assemblyShowAllAction"))==!select_part;
                        if(menu&&use_view&&repeat==0&&select_part)
                            menu->grab().save(QString::fromStdString((directory/(active?"active.png":"inactive.png")).string()));
                        if(offered){menu->setActiveAction(action);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);}
                        else if(menu)menu->close();
                    });
                    std::string modal_error;
                    QTimer modal_guard;modal_guard.setInterval(50);
                    QObject::connect(&modal_guard,&QTimer::timeout,[&] {
                        for(auto* box:window.findChildren<QMessageBox*>())if(box->isVisible()) {
                            modal_error=box->text().toStdString();box->accept();
                        }
                    });
                    modal_guard.start();
                    if(use_view) {
                        const auto point=QPointF(view->rect().center());
                        for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                            QMouseEvent event(type,point,QPointF(view->mapToGlobal(point.toPoint())),Qt::RightButton,
                                type==QEvent::MouseButtonPress?Qt::RightButton:Qt::NoButton,Qt::NoModifier);
                            QApplication::sendEvent(view,&event);
                        }
                    } else {
                        tree->customContextMenuRequested(tree_position);
                    }
                    modal_guard.stop();flush();
                    if(!modal_error.empty())throw std::runtime_error(modal_error);
                    check(offered,"Incorrect activation order, label, icon or Show All scope");
                };
                invoke();
                const auto* status=window.findChild<QLabel*>("workspaceState");
                check(status&&status->text().contains(select_part?"activation-leaf.prtz":"activation-inner.asmz")&&
                    !status->text().contains(QString::fromStdString(expected)),"Nested status must identify the active file by name");
                const auto context=window.execute_console_command("context");
                check(context.ok&&context.data.at("active_document")==expected&&context.data.at("displayed_document")==root.document_id&&
                    context.data.at("active_occurrence")==encoded,"Nested menu activated the wrong occurrence or replaced the root View");
                check(window.execute_console_command("documents").data.size()==2,"Activation opened intermediate Assembly documents");
                check(material(view->mesh())==original_material,"Activation changed referenced material triangles");
                check(kernel::body_calculation_count.load()==calculations,"Activation calculated a Body");
                QTreeWidgetItem* active_row{};
                for(QTreeWidgetItemIterator it(tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole+1).toString().toStdString()==encoded&&
                       (*it)->data(0,Qt::UserRole+3).toString().endsWith("-occurrence")){active_row=*it;break;}
                check(active_row,"Activated occurrence is absent from the Tree");
                for(auto* row=active_row;row;row=row->parent())check(row->isExpanded(),"Activation left its Tree path collapsed");
                for(int i=0;i<active_row->childCount();++i) {
                    const auto* row=active_row->child(i);const auto kind=row->data(0,Qt::UserRole+3).toString();
                    if(kind=="part-body"||kind=="assembly-model-group")check(row->isExpanded(),"Activation left its editable contents collapsed");
                }
                invoke();
                check(window.active_occurrence_path_for_test().empty(),"Nested context menu did not deactivate");
            }
        }
        // Exercise both actions on real Tree rows. The working directory is
        // deliberately different from the saved owner's destination folder.
        for(const bool nested:{false,true}) {
            QTemporaryDir project;
            check(project.isValid(),"Local copy project unavailable");
            const auto directory2=std::filesystem::path(project.path().toStdU16String());
            const auto local=directory2/"project.asmz";
            (nested?root:inner).save(local);
            const auto target_file=directory2/(nested?middle_file:part_file).filename();
            app::AssemblyWorkspaceWindow window(QString::fromStdWString(directory.wstring()));
            window.setAttribute(Qt::WA_DontShowOnScreen);window.resize(1100,850);window.show();
            const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);};
            check(window.open_document_path(QString::fromStdWString(local.wstring())),"Cannot open local copy fixture");flush();
            auto* tree=window.findChild<QTreeWidget*>("documentTree");
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());
            check(tree&&view,"Copy context missing");
            const auto original=material(view->mesh());
            const auto calculations=kernel::body_calculation_count.load();
            const auto before=window.execute_console_command("component.list").data;
            QTreeWidgetItem* row{};
            for(QTreeWidgetItemIterator it(tree);*it;++it)
                if((*it)->data(0,Qt::UserRole+3)=="part-occurrence"){row=*it;break;}
            check(row,"Missing local copy row");
            for(auto* parent=row->parent();parent;parent=parent->parent())parent->setExpanded(true);
            tree->setCurrentItem(row);tree->scrollToItem(row);flush();
            bool offered=false;
            QTimer::singleShot(0,&window,[&] {
                for(auto* menu:window.findChildren<QMenu*>())if(menu->isVisible()) {
                    auto* direct=menu->findChild<QAction*>("localComponentCopyAction");
                    auto* group=menu->findChild<QAction*>("localSubassemblyCopyAction");
                    auto* action=nested?group:direct;
                    offered=direct&&direct->isEnabled()!=nested&&action&&action->isEnabled()&&
                        !action->icon().pixmap(24,24).isNull()&&(!nested||action->text().contains("activation-middle.asmz"));
                    if(!offered){menu->close();return;}
                    std::cout<<"Local copy action "<<action->text().toStdString()<<std::endl;
                    menu->setActiveAction(action);
                    QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                    QApplication::sendEvent(menu,&enter);return;
                }
            });
            std::string modal_error;
            QTimer guard;guard.setInterval(100);
            QObject::connect(&guard,&QTimer::timeout,&window,[&]{
                for(auto* box:window.findChildren<QMessageBox*>())if(box->isVisible()) {
                    modal_error=box->text().toStdString();box->accept();
                }
            });
            guard.start();tree->customContextMenuRequested(tree->visualItemRect(row).center());guard.stop();flush();
            if(!modal_error.empty())throw std::runtime_error(modal_error);
            check(offered&&std::filesystem::exists(target_file),"Copy action or redirected file missing");
            const auto after=window.execute_console_command("component.list").data;
            check(before!=after&&material(view->mesh())==original,"Copy did not change link or changed triangle geometry");
            check(kernel::body_calculation_count.load()==calculations,"Copy calculated a Body");
            check(window.execute_console_command("undo").ok&&window.execute_console_command("component.list").data==before,
                "Undo did not restore external source");
            check(window.execute_console_command("redo").ok&&window.execute_console_command("component.list").data==after,
                "Redo did not restore the local copy");
            check(window.execute_console_command("save").ok,"Local link save failed");
            const auto reopened=assembly::AssemblyDocument::load(local);
            check(std::ranges::all_of(reopened.components,[&](const auto& c){
                return !c.source_missing&&std::filesystem::equivalent(directory2/c.source_path,target_file);
            }),"Copied file did not reopen as a shared local source");
        }
        check(document::PartDocument::load(part_file).serialized()==part.serialized()&&
            assembly::AssemblyDocument::load(inner_file).serialized()==inner.serialized()&&
            assembly::AssemblyDocument::load(middle_file).serialized()==middle.serialized()&&
            assembly::AssemblyDocument::load(root_file).serialized()==root.serialized(),"Activation changed native files");
        std::cout<<"Nested activation menus: View and Tree, Part and Assembly, repeated paths, closed owners, deactivation and unchanged geometry passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<"Nested activation menu: "<<error.what()<<'\n';return 1;}
}
