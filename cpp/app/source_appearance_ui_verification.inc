if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SOURCE_APPEARANCE_ONLY")) {
    auto other=part;other.document_id=document::PartDocument::create_default().document_id;other.name="Second source";
    const auto& original=window.workspace_.open_part(part.document_id)->session;
    const auto calculated=original.calculated_boundaries();
    window.workspace_.add_part(other,calculated,directory/"second-source.prtz");
    auto owner=assembly::AssemblyDocument::create_default();owner.name="Source colour batch";
    for(unsigned i=0;i<3;++i) {
        const auto& source=i==2?other:part;
        auto occurrence=assembly::AssemblyDocument::create_part_occurrence(source.name,source.document_id,
            i==2?directory/"second-source.prtz":path,document::component_source(source,calculated));
        occurrence.placement.x=double(i)*150;owner.components.push_back(std::move(occurrence));
    }
    assembly::PlanarMechanismDefinition selection_mechanism;selection_mechanism.name="Selection inspection";
    selection_mechanism.plane_reference=assembly::MateReference{assembly::MateReferenceKind::Face,{},owner.document_id+":origin","origin:plane:xy"};
    owner.mechanisms.push_back(selection_mechanism);
    window.workspace_.add_assembly(owner,directory/"colour-batch.asmz");window.workspace_.display_top_level(owner.document_id);window.workspace_.activate(owner.document_id);
    window.refresh_tabs();window.refresh_scene();view->fit_all();flush();
    // Camera animation and initial idle analysis are fixture setup, not selection.
    QElapsedTimer settle;settle.start();while(settle.elapsed()<1000)flush();
    window.run_background_physical_analysis();
    wait([&]{return !workspace::save_properties_pending(*window.workspace_.open_assembly(owner.document_id),window.workspace_)&&window.background_physical_analysis_jobs_.empty();});
    const auto appearance=[&](const std::string& id){return workspace::part_appearance(window.workspace_.open_part(id)->session.document());};
    const auto first_initial=appearance(part.document_id),second_initial=appearance(other.document_id);
    const auto native_count=kernel::body_calculation_count.load();
    const auto select_two_in_view=[&](bool event_only=false) {
        tree->clearSelection();view->clear_selection();
        const auto release=qScopeGuard([&]{qt_handleKeyEvent(window.windowHandle(),QEvent::KeyRelease,Qt::Key_Control,Qt::NoModifier,{},false,1);});
        for(unsigned i:{0u,2u}) {
            const auto path=assembly::InstancePath{}.child(owner.components[i].occurrence_id).encoded();
            const auto mods=i==0?Qt::NoModifier:Qt::ControlModifier;
            qt_handleKeyEvent(window.windowHandle(),i==0||event_only?QEvent::KeyRelease:QEvent::KeyPress,Qt::Key_Control,event_only?Qt::NoModifier:mods,{},false,1);flush();
            check(QApplication::keyboardModifiers().testFlag(Qt::ControlModifier)==(i==2&&!event_only),"Private View test did not establish the Ctrl modifier");
            std::optional<QPointF> hit;
            for(int y=16;y<view->height()-16&&!hit;y+=8)for(int x=16;x<view->width()-16&&!hit;x+=8) {
                const auto candidates=view->selection_candidates_at({double(x),double(y)});
                if(!candidates.empty()&&candidates.front().kind==viewer::CandidateKind::Occurrence&&candidates.front().instance_path==path)hit=QPointF(x,y);
            }
            check(hit.has_value(),"Colour source has no selectable whole-Part region in View");
            for(const auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,*hit,view->mapToGlobal(hit->toPoint()),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                    type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,mods);QApplication::sendEvent(view,&event);flush();
            }
        }
        if(tree->selectedItems().size()!=2||!window.custom_body_color_action_->isEnabled()) {
            std::cout<<"Ctrl selection diagnostic: mode="<<int(window.active_application_)<<" event-only="<<event_only
                <<" selected="<<tree->selectedItems().size()<<" colour-enabled="<<window.custom_body_color_action_->isEnabled()<<std::endl;
            for(auto* item:tree->selectedItems())std::cout<<"Selected role="<<item->data(0,Qt::UserRole+3).toString().toStdString()<<std::endl;
        }
        check(tree->selectedItems().size()==2&&window.custom_body_color_action_->isEnabled(),"Ctrl View selection did not retain both source Parts for colour editing");
    };
    const auto select_two=[&] {
        tree->clearSelection();
        for(unsigned i:{0u,2u}) {
            auto* item=row(owner.components[i].occurrence_id);check(item,"Part occurrence Tree row missing");
            for(auto* parent=item->parent();parent;parent=parent->parent())parent->setExpanded(true);
            tree->scrollToItem(item);flush();const QPointF at=tree->visualItemRect(item).center();
            const QPointF global=tree->viewport()->mapToGlobal(at.toPoint());
            for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,at,global,Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,
                    i==0?Qt::NoModifier:Qt::ControlModifier);QApplication::sendEvent(tree->viewport(),&event);flush();
            }
        }
        check(tree->selectedItems().size()==2,"Ctrl Tree selection did not retain both Parts");
        check(window.custom_body_color_action_->isEnabled(),"Selected Parts did not enable appearance");
    };
    unsigned opened_dialogs=0;
    const auto open=[&] {
        ++opened_dialogs;
        window.custom_body_color_action_->trigger();flush();auto* dialog=dynamic_cast<AppearanceDialog*>(window.properties_dialog_);
        if(!dialog)std::cout<<"Colour open diagnostic: attempt="<<opened_dialogs<<" enabled="<<window.custom_body_color_action_->isEnabled()
            <<" selected="<<tree->selectedItems().size()<<" properties="<<(window.properties_dialog_?window.properties_dialog_->objectName().toStdString():"none")<<std::endl;
        check(dialog,"Assembly colour dialog did not open");
        check(!dialog->findChild<QTableWidget*>("appearanceGroups")->isVisible()&&
            !dialog->findChild<QPushButton*>("appearanceAddGroup")&&
            !dialog->findChild<QPushButton*>("appearanceClearFaces")&&
            !dialog->findChild<QPushButton*>("appearanceDefaults")->isVisible(),"Assembly colour dialog exposes face groups");
        return dialog;
    };
    const auto choose=[&](AppearanceDialog* dialog) {
        auto* categories=dialog->findChild<QComboBox*>("appearanceCategory");
        categories->setCurrentIndex(categories->findData(QString::fromUtf8("Plasty")));flush();
        auto* palette=dialog->findChild<QListWidget*>("appearancePalette");
        const auto styles=document::default_surface_palette();QListWidgetItem* selected=nullptr;
        for(int i=0;i<palette->count();++i)if(styles.at(palette->item(i)->data(Qt::UserRole).toUInt()).id=="plastic-smoked")selected=palette->item(i);
        check(selected,"Smoked plastic swatch missing");palette->scrollToItem(selected);flush();click(palette->viewport(),palette->visualItemRect(selected).center());
    };
    const auto close=[&](AppearanceDialog* dialog,bool accept) {
        auto* actions=dialog->findChild<QDialogButtonBox*>();check(actions,"Appearance confirmation controls missing");
        click(actions->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel),actions->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->rect().center());
        wait([&]{return !window.properties_dialog_;});
    };
    // Mouse events own their modifiers even when the global key cache differs.
    // Repeated clicks toggle the current row as well as a non-current row.
    const auto view_toggle=[&](unsigned i,Qt::KeyboardModifiers mods) {
        const auto path=assembly::InstancePath{}.child(owner.components[i].occurrence_id).encoded();
        std::optional<QPointF> hit;
        for(int y=16;y<view->height()-16&&!hit;y+=8)for(int x=16;x<view->width()-16&&!hit;x+=8) {
            const auto candidates=view->selection_candidates_at({double(x),double(y)});
            if(!candidates.empty()&&candidates.front().kind==viewer::CandidateKind::Occurrence&&candidates.front().instance_path==path)hit=QPointF(x,y);
        }
        check(hit.has_value(),"Toggle target missing from View");
        for(const auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,*hit,view->mapToGlobal(hit->toPoint()),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,mods);QApplication::sendEvent(view,&event);flush();
        }
    };
    for(const auto mode:{AssemblyWorkspaceWindow::ApplicationMode::Assembly,AssemblyWorkspaceWindow::ApplicationMode::Mechanisms}) {
        if(mode==AssemblyWorkspaceWindow::ApplicationMode::Mechanisms)window.activate_mechanism(selection_mechanism.id);
        else window.set_active_application(mode);
        flush();
        const auto revision=window.workspace_.open_assembly(owner.document_id)->session.revision();
        select_two_in_view(true);
        const auto group_frame=view->grabFramebuffer();
        std::set<viewer::EdgeKey> expected_edges;
        for(const auto& edge:view->mesh().edges)if(!edge.construction&&!edge.parameter_seam)
            for(const auto i:{0u,2u})if(edge.reference.instance_path==assembly::InstancePath{}.child(owner.components[i].occurrence_id).encoded())
                expected_edges.insert(viewer::edge_key(edge.reference));
        check(!expected_edges.empty(),"Selection fixture has no authored occurrence wires");
        view->set_feature_selected_edges(expected_edges);flush();
        const auto expected_frame=view->grabFramebuffer();
        // Compare confirmed azure wires, not sub-byte rounding of shaded pixels.
        const auto selected_pixel=[](QRgb pixel){return qRed(pixel)<80&&qGreen(pixel)>130&&qBlue(pixel)>180;};
        std::size_t selected_pixels=0;bool same_wire=expected_frame.size()==group_frame.size();
        for(int y=0;y<expected_frame.height()&&same_wire;++y)for(int x=0;x<expected_frame.width();++x) {
            const bool expected=selected_pixel(expected_frame.pixel(x,y));selected_pixels+=expected;
            if(selected_pixel(group_frame.pixel(x,y))!=expected){same_wire=false;break;}
        }
        check(same_wire&&selected_pixels>100,"Selected group wire was overwritten by individual mechanism inspection");
        view_toggle(2,Qt::ControlModifier);check(tree->selectedItems().size()==1,"Ctrl did not remove the current occurrence");
        view_toggle(2,Qt::ControlModifier);check(tree->selectedItems().size()==2,"Ctrl did not re-add the current occurrence");
        view_toggle(0,Qt::ControlModifier);check(tree->selectedItems().size()==1,"Ctrl did not remove the other occurrence");
        view_toggle(1,Qt::NoModifier);check(tree->selectedItems().size()==1,"Plain click did not replace the group");
        check(window.workspace_.open_assembly(owner.document_id)->session.revision()==revision,"Selection changed document history");
    }
    window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Assembly);flush();
    for(const auto* language:{"cs","en","de","fr","ru"}) {
        QTemporaryDir temporary;QSettings ini(temporary.filePath("config.ini"),QSettings::IniFormat);
        ini.setValue("Application/Language",language);ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));ini.sync();
        const auto localized=ApplicationSettings::load(temporary.path());apply_application_translations(application,localized);
        select_two();select_two_in_view();const auto revision=window.workspace_.open_assembly(owner.document_id)->session.revision();
        auto* dialog=open();choose(dialog);close(dialog,false);
        check(appearance(part.document_id)==first_initial&&appearance(other.document_id)==second_initial,"Cancel changed a source Part");
        dialog=open();close(dialog,true);
        check(window.workspace_.open_assembly(owner.document_id)->session.revision()==revision,"Unchanged mixed-source OK created history");
        dialog=open();choose(dialog);check(dialog->grab().save(QString::fromStdWString((directory/(std::string("source-colours-")+language+".png")).wstring())),"Colour screenshot failed");close(dialog,true);
        for(const auto& id:{part.document_id,other.document_id}) {
            const auto value=appearance(id);check(value.body.color=="#80000000"&&value.bodies.empty()&&value.groups.empty(),"Batch did not colour the whole source Part");
        }
        for(const auto& occurrence:owner.components) {
            const auto value=window.workspace_.occurrence_appearance(owner.document_id,assembly::InstancePath{}.child(occurrence.occurrence_id));
            check(value&&value->body.color=="#80000000","Repeated occurrence did not inherit source colour");
        }
        window.undo_action_->trigger();flush();check(appearance(part.document_id)==first_initial&&appearance(other.document_id)==second_initial,"Assembly GUI Undo did not restore both sources");
        window.redo_action_->trigger();flush();check(appearance(part.document_id).body.color=="#80000000","Assembly GUI Redo lost source colour");
        window.undo_action_->trigger();flush();
        check(kernel::body_calculation_count.load()==native_count,"Assembly colours/Undo/Redo calculated material");
        check(window.workspace_.active_document_id()==owner.document_id&&window.workspace_.displayed_document_id()==owner.document_id,"Colour action left the active Assembly");
    }
    // Both context-menu routes and Delete consume the same ordinary selection.
    for(unsigned route=0;route<3;++route) {
        for(const bool accept:{false,true}) {
            select_two_in_view(true);const auto before=window.workspace_.open_assembly(owner.document_id)->session.revision();
            bool menu_seen=route==0,prompt_seen=false;QString failure;
            QTimer driver;driver.setInterval(10);
            QObject::connect(&driver,&QTimer::timeout,&window,[&] {
                if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                    if(box->standardButtons().testFlag(QMessageBox::Yes)) {
                        prompt_seen=true;box->button(accept?QMessageBox::Yes:QMessageBox::No)->click();
                    } else {failure=box->text();box->accept();}
                } else if(auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());menu&&!menu_seen) {
                    check(menu->actions().contains(window.custom_body_color_action_),"Batch context menu lacks appearance");
                    for(auto* action:menu->actions())if(action->objectName()=="removeComponentAction") {
                        menu_seen=true;menu->setActiveAction(action);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                        QApplication::sendEvent(menu,&enter);return;
                    }
                    menu->close();
                }
            });
            driver.start();
            if(route==0) {view->setFocus();QKeyEvent key(QEvent::KeyPress,Qt::Key_Delete,Qt::NoModifier);QApplication::sendEvent(view,&key);}
            else if(route==1) {auto* current=tree->currentItem();tree->customContextMenuRequested(tree->visualItemRect(current).center());}
            else click(view,view->rect().center(),Qt::RightButton);
            driver.stop();flush();
            check(failure.isEmpty()&&menu_seen&&prompt_seen,"Batch delete did not complete through the expected UI");
            auto* state=window.workspace_.open_assembly(owner.document_id);
            check(state->session.document().components.size()==(accept?1u:3u),"Batch delete affected the wrong occurrences");
            if(!accept)check(state->session.revision()==before,"Declined batch created history");
            else {
                check(state->session.document().find_occurrence(owner.components[1].occurrence_id),"Batch removed the unselected occurrence");
                window.undo_action_->trigger();flush();check(window.workspace_.open_assembly(owner.document_id)->session.document().components.size()==3,"Batch did not undo in one step");
                window.redo_action_->trigger();flush();check(window.workspace_.open_assembly(owner.document_id)->session.document().components.size()==1,"Batch redo failed");
                window.undo_action_->trigger();flush();
            }
        }
    }
    std::cout<<"Source colours GUI: Ctrl View/Tree toggle, Assembly/Mechanisms, context menus, Delete No/Yes, atomic Undo/Redo and five-language appearance passed\n";
    return 0;
}
