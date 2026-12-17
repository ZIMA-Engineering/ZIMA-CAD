static int verify_component_source_ui(QApplication& application,const std::filesystem::path& directory) {
    using namespace zima;
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    try {
        app::AssemblyWorkspaceWindow window(QString::fromStdWString(directory.wstring()));window.resize(1400,1000);window.show();flush();
        const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
            const auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",args}}.dump()));
            check(result.ok,result.message.c_str());flush();return result.data;
        };
        const auto editor=[&]()->app::ComponentPropertiesDialog* {
            for(auto* widget:window.findChildren<QDialog*>())if(auto* dialog=dynamic_cast<app::ComponentPropertiesDialog*>(widget);dialog&&dialog->isVisible())return dialog;
            return nullptr;
        };
        const auto run_suffix=std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        {
            // A file picked for insertion stays in the Assembly until explicitly opened.
            run("new",{{"type","assembly"},{"name","gui-insertion-"+run_suffix}});
            const auto file=directory/("insert-"+run_suffix+".prtz");
            const auto figure=qEnvironmentVariable("ZIMA_VERIFY_INSERT_FIGURE");
            if(figure.isEmpty())document::PartDocument::create_default().save(file,{});
            else std::filesystem::copy_file(std::filesystem::path(figure.toStdWString()),file);
            auto* tabs=window.findChild<QTabBar*>("documentTabs");check(tabs,"Document tabs missing");
            const auto count=tabs->count();
            const auto top=tabs->tabData(tabs->currentIndex());
            const auto in_assembly=[&] {return tabs->count()==count&&tabs->tabData(tabs->currentIndex())==top;};
            const auto insert_file=[&] {
                auto* menu=window.findChild<QMenu*>("insertComponentMenu");check(menu,"Insert menu missing");
                menu->aboutToShow();flush();
                auto* action=menu->findChild<QAction*>("insertComponentFromFileAction");check(action,"Insert file action missing");
                action->trigger();flush();
                auto* picker=dynamic_cast<app::ComponentFileDialog*>(window.findChild<QDialog*>("componentFileDialog"));
                check(picker,"Insert browser missing");select_component_file(*picker,file,flush);
                picker->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                check(editor()&&in_assembly(),"Insertion preview opened a Part tab");
            };
            insert_file();editor()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            check(in_assembly()&&run("component.list").at("total")==0,"Cancel opened a tab or kept the occurrence");
            insert_file();
            const auto path=assembly::InstancePath{}.child(editor()->pending_value().occurrence_id).encoded();
            editor()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(in_assembly()&&run("component.list").at("total")==1,"Insertion OK opened a tab or lost the occurrence");
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());
            check(view,"Assembly view missing");
            const auto context=[&](const QString& name) {
                bool offered=false;
                QTimer::singleShot(0,&window,[&] {
                    auto* popup=qobject_cast<QMenu*>(QApplication::activePopupWidget());
                    if(!popup)return;
                    auto* action=popup->findChild<QAction*>(name);
                    const bool copying=name=="copyComponentAction";
                    offered=action&&action->isEnabled()&&(copying?
                        (popup->actions().front()->objectName()=="activateComponentAction"&&
                         !popup->findChild<QAction*>("assemblyShowAllAction")):
                        (popup->objectName()=="assemblyBackgroundMenu"&&
                         popup->actions().front()==action&&popup->findChild<QAction*>("assemblyShowAllAction")));
                    if(!offered){popup->close();return;}
                    popup->grab().save(QString::fromStdString((directory/(name.toStdString()+".png")).string()));
                    popup->setActiveAction(action);
                    QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                    QApplication::sendEvent(popup,&enter);
                });
                const QPointF point(17,21);
                for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                    QMouseEvent event(type,point,QPointF(view->mapToGlobal(point.toPoint())),Qt::RightButton,
                        type==QEvent::MouseButtonPress?Qt::RightButton:Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(view,&event);
                }
                flush();
                check(offered,name=="copyComponentAction"?"Missing Copy on selected Part":"Missing Paste on Assembly background");
            };
            view->confirm_occurrence(path);
            context("copyComponentAction");
            check(in_assembly()&&run("component.list").at("total")==1,"Copy changed the original Assembly");
            check(window.activate_occurrence_for_test(path),"Cannot activate inserted Part");flush();
            check(in_assembly(),"Activation opened a tab or replaced the Assembly");
            check(window.open_document_path(QString::fromStdWString(file.wstring())),"Explicit Open failed");flush();
            check(tabs->count()==count+1&&tabs->tabData(tabs->currentIndex())!=top,"Explicit Open did not promote the source");
            std::cout<<"Insert from file: preview, Cancel, OK, activation and explicit Open passed"<<std::endl;
            run("new",{{"type","assembly"},{"name","gui-paste-"+run_suffix}});
            const auto receiver=tabs->tabData(tabs->currentIndex());
            const auto source_id=document::PartDocument::load(file).document_id;
            for(bool accept:{false,true}) {
                view->clear_selection();flush();context("pasteComponentAction");
                check(editor()&&editor()->pending_value().source_document_id==source_id&&
                    assembly::InstancePath{}.child(editor()->pending_value().occurrence_id).encoded()!=path,
                    "Paste did not open placement on a fresh instance of the source");
                editor()->buttons()->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                check(!editor()&&run("component.list").at("total")==int(accept)&&tabs->tabData(tabs->currentIndex())==receiver,
                    "Pasted component did not respect OK, Cancel or tab ownership");
            }
            run("undo");check(run("component.list").at("total")==0,"Paste Undo failed");
            run("redo");check(run("component.list").at("total")==1,"Paste Redo failed");
            std::cout<<"Assembly Copy and Paste: inactive and active tabs, placement, Cancel, OK, Undo and Redo passed"<<std::endl;
        }
        run("new",{{"type","part"},{"name","gui-empty-source-"+run_suffix}});run("save");
        run("new",{{"type","assembly"},{"name","gui-empty-owner-"+run_suffix}});
        auto* menu=window.findChild<QMenu*>("insertComponentMenu");check(menu,"Component insert menu missing");
        menu->aboutToShow();flush();QAction* insert{};
        for(auto* action:menu->actions())if(action->objectName()=="insertSourceAction"&&action->text().contains("gui-empty-source",Qt::CaseInsensitive))insert=action;
        check(insert&&insert->isEnabled(),"Empty Part is disabled in the actual insertion menu");
        insert->trigger();flush();check(editor(),"Empty Part did not open component Properties");
        editor()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
        check(run("component.list").at("total")==0,"Canceled empty insertion retained a component");
        menu->aboutToShow();flush();insert=nullptr;
        for(auto* action:menu->actions())if(action->objectName()=="insertSourceAction"&&action->text().contains("gui-empty-source",Qt::CaseInsensitive))insert=action;
        check(insert&&insert->isEnabled(),"Empty insertion source disappeared after Cancel");
        insert->trigger();flush();check(editor(),"Empty Part retry failed");
        editor()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(!editor()&&run("component.list").at("total")==1,"Empty Part OK did not commit");
        run("undo");check(run("component.list").at("total")==0,"Empty insertion Undo failed");
        run("redo");run("save");

        // Source replacement starts in the ordinary component browser. Nothing
        // is committed until the subsequent existing Properties dialog accepts.
        auto alternate=document::PartDocument::create_default();
        alternate.name="Picker replacement";
        const auto alternate_file=directory/"gui-picker-replacement.prtz";
        alternate.save(alternate_file,{});
        const auto before_picker=run("component.list");
        const auto source_picker=[&] {
            auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
            for(QTreeWidgetItemIterator it(tree);*it;++it)
                if((*it)->data(0,Qt::UserRole+3)=="part-occurrence"){row=*it;break;}
            check(row,"Source picker occurrence missing");
            for(auto* parent=row->parent();parent;parent=parent->parent())parent->setExpanded(true);
            tree->setCurrentItem(row);tree->scrollToItem(row);flush();
            bool selected{},icon{};QTimer timeout;timeout.setSingleShot(true);
            QObject::connect(&timeout,&QTimer::timeout,&window,[&]{for(auto* popup:window.findChildren<QMenu*>())if(popup->isVisible())popup->close();});
            QTimer::singleShot(0,&window,[&]{
                for(auto* popup:window.findChildren<QMenu*>())if(popup->isVisible())
                    for(auto* action:popup->actions())if(action->objectName()=="componentSourceFileAction"&&action->isEnabled()) {
                        selected=true;icon=!action->icon().isNull();popup->setActiveAction(action);
                        QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(popup,&enter);return;
                    }
            });
            timeout.start(5000);tree->customContextMenuRequested(tree->visualItemRect(row).center());timeout.stop();flush();
            auto* picker=dynamic_cast<app::ComponentFileDialog*>(window.findChild<QDialog*>("componentSourceFileDialog"));
            check(selected&&icon&&picker&&picker->isVisible()&&!editor(),"Source action did not open the component picker before Properties");
            check(run("component.list")==before_picker,"Opening source picker changed the occurrence");
            return picker;
        };
        source_picker()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
        check(!editor()&&run("component.list")==before_picker,"Cancel source picker changed the occurrence or opened Properties");
        const auto select_replacement=[&] {
            auto* picker=source_picker();picker->browser()->navigate(QString::fromStdWString(directory.wstring()));flush();
            auto* files=picker->browser()->findChild<QTreeWidget*>("fileManagerFiles");QTreeWidgetItem* selected{};
            for(int index=0;index<files->topLevelItemCount();++index) {
                auto* item=files->topLevelItem(index);if(item->text(0)=="gui-picker-replacement.prtz"){selected=item;break;}
            }
            check(selected,"Replacement source missing from picker");files->setCurrentItem(selected);flush();
            check(picker->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),"Selected replacement did not enable OK");
            picker->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(editor()&&run("component.list")==before_picker,"Source selection committed before Properties OK");
        };
        select_replacement();editor()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
        check(run("component.list")==before_picker,"Replacement Properties Cancel changed the occurrence");
        select_replacement();editor()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(!editor()&&run("component.list")!=before_picker,"Replacement Properties OK did not commit");
        run("undo");check(run("component.list")==before_picker,"Source replacement Undo did not restore the occurrence");
        run("redo");check(run("component.list")!=before_picker,"Source replacement Redo failed");
        std::cout<<"Source picker GUI: icon, picker before Properties, picker Cancel, Properties Cancel/OK and Undo/Redo passed\n";
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_COMPONENT_SOURCE_PICKER_ONLY"))return 0;

        kernel::OcctKernel kernel;
        auto source=document::PartDocument::create_default();source.history.clear();source.sketches.clear();source.constructions.clear();source.history_order.clear();
        auto stock=test::rectangular_feature(source,{20,10,4});auto cut=test::rectangular_feature(source,{2,20,8});cut.combine_mode=document::CombineMode::Subtract;
        source.history={stock,cut};document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Split source"));
        graph.insert({document::PartHistoryKind::Feature,stock.id});graph.insert({document::PartHistoryKind::Feature,cut.id});source.set_body_history(graph);source.resolve_constructions();
        source.body_color="#4D1E88E5";source.appearance.body.color=source.body_color;
        const auto source_geometry=workspace::calculate_part(kernel,source);
        check(!source_geometry.back().calculation_errors.size(),"Split source calculation failed");
        check(std::ranges::any_of(source_geometry.back().mesh.triangle_references,[](const auto& face){return kernel::boolean_face_parent(face.semantic_key).has_value();}),
            "Real subtraction fixture did not produce explicit face fragments");
        const auto source_file=directory/"gui-fragment_skeleton.prtz";source.save(source_file,source_geometry);
        auto moving=document::PartDocument::create_default();auto box=test::rectangular_feature(moving,{8,6,4});moving.history={box};
        const auto center=moving.sketches.front().add_point(0,0);
        const auto contact=moving.sketches.front().add_point_reference_constraint(center,"sketch_origin");
        document::BodyHistoryGraph moving_graph;static_cast<void>(moving_graph.create_body("Moving Body"));
        moving_graph.insert({document::PartHistoryKind::Feature,box.id});moving.set_body_history(std::move(moving_graph));
        moving.resolve_constructions();
        const auto moving_geometry=workspace::calculate_part(kernel,moving);const auto moving_file=directory/"gui-fragment-moving.prtz";moving.save(moving_file,moving_geometry);
        auto group=assembly::AssemblyDocument::create_default();
        auto fixed=assembly::AssemblyDocument::create_part_occurrence("gui-fragment_skeleton",source.document_id,source_file,source_geometry.back());fixed.grounded=true;
        auto placed=assembly::AssemblyDocument::create_part_occurrence("Moving",moving.document_id,moving_file,moving_geometry.back());placed.placement.x=30;placed.placement.z=15;
        group.components={fixed,placed};const auto file=directory/"gui-fragment-owner.asmz";group.save(file);
        check(window.open_document_path(QString::fromStdWString(file.wstring())),"Fragment Assembly cannot open");flush();
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());check(view,"Fragment View missing");view->fit_all();flush();
        auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
        for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==placed.occurrence_id&&
                (*i)->data(0,Qt::UserRole+3).toString().endsWith("-occurrence")){row=*i;break;}
        check(row,"Moving component Tree row missing");window.show_tree_item_properties(row);flush();auto* dialog=editor();check(dialog,"Fragment component Properties missing");
        auto* table=dialog->findChild<QTableWidget*>("componentPlacementTable");check(table,"Fragment placement table missing");
        const auto before=run("documents");viewer::ViewerCandidate selected_fragment;
        const auto mouse=[&](QPointF p,QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons held){
            QMouseEvent event(type,p,QPointF(view->mapToGlobal(p.toPoint())),button,held,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();
        };
        for(int column:{1,2}) {
            table->cellClicked(0,column);flush();const auto path=assembly::InstancePath{}.child(column==1?placed.occurrence_id:fixed.occurrence_id).encoded();
            std::optional<QPointF> pixel;
            for(int y=15;y<view->height()&&!pixel;y+=12)for(int x=15;x<view->width()&&!pixel;x+=12) {
                const QPointF point(x,y);const auto candidates=view->selection_candidates_at(point);
                const auto offered=std::ranges::find_if(candidates,[&](const auto& candidate) {
                    return candidate.kind==viewer::CandidateKind::Face&&candidate.geometry==viewer::CandidateGeometry::Display&&candidate.instance_path==path&&
                        (column==1||kernel::boolean_face_parent(candidate.semantic_key).has_value());
                });
                if(offered==candidates.end())continue;
                mouse(point,QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
                for(std::size_t cycle=0;cycle<candidates.size();++cycle) {
                    if(view->hovered_candidate()==std::optional{*offered})break;
                    mouse(point,QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);
                    mouse(point,QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);
                }
                check(view->hovered_candidate()==std::optional{*offered},"Actual mouse cycling changed the offered fragment");
                pixel=point;if(column==2)selected_fragment=*offered;
            }
            check(pixel.has_value(),"Actual component picker did not offer the required current face fragment");
            mouse(*pixel,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);mouse(*pixel,QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
        }
        check(run("documents")==before,"Pending fragment placement changed the document");
        const auto canonical=app::placement_reference_source_candidate(selected_fragment);const auto& target=dialog->placement_references().front().target_reference;
        check(target.owner_id==canonical.owner_id&&target.semantic_key==canonical.semantic_key&&target.instance_path.encoded()==canonical.instance_path&&
            !kernel::boolean_face_parent(target.semantic_key),"Component placement did not store the oldest explicit original face");
        const auto pending=dialog->pending_value();auto solved=assembly::AssemblyDocument::load(file);*solved.find_occurrence(placed.occurrence_id)=pending;
        const auto& mate=pending.placement_references.front();const auto a=solved.resolve_plane(mate.component_reference),b=solved.resolve_plane(mate.target_reference);
        check(a.status==assembly::MateStatus::Valid&&b.status==assembly::MateStatus::Valid,"Canonical fragment mate cannot resolve");
        check(std::abs(kernel::dimension_dot(kernel::dimension_sub(a.plane.point,b.plane.point),b.plane.normal))<1e-6&&
            std::abs(std::abs(kernel::dimension_dot(a.plane.normal,b.plane.normal))-1)<1e-6,"Fragment placement violates its independent plane equation");
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Fragment placement OK did not close");
        run("undo");run("redo");run("save");const auto saved=assembly::AssemblyDocument::load(file);
        check(saved.find_occurrence(placed.occurrence_id)->placement_references==pending.placement_references,"Fragment reference changed after native reopen/Undo/Redo");
        const auto* skeleton=saved.find_occurrence(fixed.occurrence_id);
        check(skeleton&&!skeleton->appearance_override&&!skeleton->body_color_override&&skeleton->appearance.body.color==source.appearance.body.color,
            "Assembly source color does not inherit the native Skeleton appearance");
        const auto active_path=assembly::InstancePath{}.child(placed.occurrence_id).encoded();
        run("component.activate",{{"instance_path",active_path}});
        const auto active_body=moving.body_history.active_body_id();check(!active_body.empty(),"Active source has no Body");
        run("body.activate",{{"body",active_body}});
        const auto feature_row=[&]()->QTreeWidgetItem* {
            for(QTreeWidgetItemIterator item(tree);*item;++item)
                if((*item)->data(0,Qt::UserRole).toString().toStdString()==box.id&&
                   (*item)->data(0,Qt::UserRole+3)=="part-container") {
                    for(auto* parent=*item;parent;parent=parent->parent())
                        if(parent->data(0,Qt::UserRole+1).toString().toStdString()==active_path)return *item;
                }
            return nullptr;
        };
        check(feature_row(),"Activated Part feature row missing");
        feature_row()->setExpanded(true);for(auto* p=feature_row()->parent();p;p=p->parent())p->setExpanded(true);
        const auto expanded=[&] {
            auto* current=feature_row();check(current&&current->isExpanded(),"Active feature collapsed after an operation");
            for(auto* p=current->parent();p;p=p->parent())check(p->isExpanded(),"Active occurrence/Body collapsed after an operation");
        };
        run("construction.create",{{"kind","plane"},{"name","Tree refresh probe"},{"base_plane","xy"},{"offset_mm",12.5}});expanded();
        run("undo");expanded();run("redo");expanded();
        window.show_tree_item_properties(feature_row());flush();
        app::PrimitivePropertiesDialog* properties{};
        for(auto* widget:window.findChildren<QDialog*>())if(auto* p=dynamic_cast<app::PrimitivePropertiesDialog*>(widget);p&&p->isVisible())properties=p;
        check(properties,"Active source Properties missing");auto* sketch_button=properties->findChild<QPushButton*>("primitiveOwnSketchButton");
        check(sketch_button,"Active source Sketch button missing");sketch_button->click();flush();
        QEventLoop animation;QTimer::singleShot(950,&animation,&QEventLoop::quit);animation.exec();flush();
        const auto marker=std::ranges::find_if(view->mesh().constraint_markers,[&](const auto& value) {
            return value.reference.owner_id==moving.sketches.front().id&&value.reference.semantic_key=="constraint:"+contact;
        });
        check(marker!=view->mesh().constraint_markers.end()&&marker->label=="C"&&marker->reference.instance_path==active_path,
            "Activated Assembly Sketch lost its visible native point constraint");
        check(std::ranges::count_if(view->mesh().constraint_markers,[&](const auto& value){return value.reference==marker->reference;})==1,
            "Active Part override duplicated its point constraint marker");
        window.findChild<QAction*>("finishSketchAction")->trigger();flush();
        for(auto* widget:window.findChildren<QDialog*>())if(auto* p=dynamic_cast<app::PrimitivePropertiesDialog*>(widget);p&&p->isVisible())p->reject();flush();
        std::cout<<"Component GUI: empty menu insertion/Cancel/OK/Undo/Redo, real split-face picking/original identity/plane equation, source color and native reopen passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<"Component source GUI: "<<error.what()<<std::endl;return 1;}
}
