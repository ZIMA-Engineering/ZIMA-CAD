// Dedicated actions reuse the same editor and preserve private drafts.
{
    auto staged=spatial_doc;staged.document_id=kernel::make_stable_id();staged.mechanisms.clear();staged.components.resize(4);
    assembly::PlanarMechanismDefinition empty;empty.kinematics=assembly::MechanismKinematics::Spatial;empty.name="Explicit mechanism";
    staged.mechanisms.push_back(empty);
    for(auto& component:staged.components)component.placement_references.clear();
    staged.synchronize_history();const auto staged_file=motion_directory/(std::string("progressive-")+language+".asmz");staged.save(staged_file);
    check(window.open_document_path(QString::fromStdWString(staged_file.wstring())),"Progressive mechanism fixture did not open");flush();
    window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Mechanisms);flush();
    if(const auto* active=window.workspace_.open_assembly(window.workspace_.active_document_id());active&&!active->session.document().mechanisms.empty())
        window.activate_mechanism(active->session.document().mechanisms.front().id);flush();tree->clearSelection();
    auto& staged_session=window.workspace_.open_assembly(staged.document_id)->session;
    const auto native=staged_session.document().serialized();const auto calculation_count=kernel::body_calculation_count.load();
    const auto command=[&](const char* id,const char* text) {
        auto* action=window.findChild<QAction*>(id);check(action&&action->isEnabled(),"Dedicated mechanism command is unavailable");
        check(action->text()==settings.qt_translations.value(text)&&!action->icon().pixmap(24,24).isNull(),"Dedicated mechanism command is untranslated or has no icon");
        QElapsedTimer opening;opening.start();action->trigger();flush();auto* editor=dynamic_cast<MechanismDefinitionDialog*>(window.properties_dialog_);
        std::cout<<"Focused command language="<<language<<" action="<<id<<" ready_ms="<<opening.nsecsElapsed()/1e6<<'\n';
        check(editor&&editor->parentWidget()==&window&&(editor->windowFlags()&Qt::WindowType_Mask)==Qt::SubWindow,"Dedicated command bypassed the shared properties editor");
        check(editor->windowTitle()==settings.qt_translations.value(text),"Focused command title is not localized");
        for(const char* control:{"mechanismName","mechanismKinematics","mechanismPlane","mechanismAdoptedRows","mechanismDrive","mechanismCouplings","addFlexibleInput","addRotationCoupling","addScrewCoupling","addRevoluteJoint","addPrismaticJoint","addFixedJoint","removeMechanismJoint"})
            check(!editor->findChild<QWidget*>(control)->isVisible(),"Focused command exposed mechanism management controls");
        check(editor->findChild<QTableWidget*>("mechanismMembers")->isVisible()==(std::string_view(id)=="groundMechanismComponentAction"),"Focused command exposes unrelated members");
        check(editor->grab().save(QString::fromStdWString((directory/(std::string(id)+"-"+language+".png")).wstring())),"Focused command capture failed");
        return editor;
    };
    const auto path=[&](std::size_t i){return assembly::InstancePath{}.child(staged.components[i].occurrence_id).encoded();};
    dialog=command("groundMechanismComponentAction","Fix to Assembly");tree_pick(row("part-occurrence",path(0)));
    check(dialog->pending.components.size()==1&&dialog->pending.components.front().grounded,"Dedicated grounding did not stage one anchor");
    const auto id=dialog->pending.id;dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    check(!window.properties_dialog_&&staged_session.document().mechanisms.size()==1,"Single-anchor definition could not be saved");
    const auto anchor=staged_session.document().serialized();const auto revision=staged_session.revision();
    const auto anchor_row=[&]()->QTreeWidgetItem* {
        for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="mechanism-anchor"&&(*it)->data(0,Qt::UserRole+4).toString().toStdString()==id)return *it;
        return nullptr;
    };
    auto* grounding=anchor_row();check(grounding&&!grounding->icon(0).pixmap(24,24).isNull()&&grounding->text(0).startsWith(settings.qt_translations.value("Fix to Assembly")),"Mechanism anchor Tree row/icon/translation missing");
    const auto anchor_icons=[&] {return std::ranges::count_if(view->transient_screen_icons(),[&](const auto& icon){return icon.reference.owner_id==id&&icon.reference.semantic_key=="mechanism-anchor:"+staged.components[0].occurrence_id&&icon.size==QSize(24,24)&&!icon.icon.isNull();});};
    tree_pick(row("part-occurrence",path(0)));
    check(anchor_icons()==1&&grounding->isSelected()&&tree->currentItem()==row("part-occurrence",path(0)),"Component selection did not inspect its screen-sized mechanism anchor while retaining the primary component");
    auto* anchor_controller=MechanismMotionController::find(&window);check(anchor_controller,"Anchor controller missing");
    anchor_controller->inspect_members({});flush();
    check(anchor_icons()==1,"Unselected mechanism anchor lost its screen-sized status icon");
    view->grabFramebuffer().save(QString::fromStdWString((directory/(std::string("anchor-icon-")+language+".png")).wstring()));
    check(!view->rigid_motion_active()&&staged_session.revision()==revision,"Anchor inspection prepared motion or created Undo");
    window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Assembly);flush();
    check(view->transient_edges().empty(),"Mechanism anchor leaked into ordinary Assembly mode");
    window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Mechanisms);flush();
    if(const auto* active=window.workspace_.open_assembly(window.workspace_.active_document_id());active&&!active->session.document().mechanisms.empty())
        window.activate_mechanism(active->session.document().mechanisms.front().id);flush();
    tree_pick(grounding);click(tree->viewport(),tree->visualItemRect(grounding).center(),true);
    dialog=dynamic_cast<MechanismDefinitionDialog*>(window.properties_dialog_);check(dialog,"Anchor double click did not open the shared editor");
    check(dialog->findChild<QTableWidget*>("mechanismMembers")->rowCount()==1&&!dialog->findChild<QComboBox*>("mechanismDrive")->isVisible(),"Anchor edit reopened the full mechanism manager");
    field(dialog->findChild<QTableWidget*>("mechanismMembers"),0,2);tree_pick(row("part-occurrence",path(1)));
    check(!dialog->pending.components.front().grounded&&dialog->pending.components.back().grounded,"Anchor replacement retained the previous explicit anchor");
    dialog->reject();flush();check(staged_session.document().serialized()==anchor&&staged_session.revision()==revision,"Anchor replacement Cancel modified the document");
    grounding=anchor_row();tree_pick(grounding);click(tree->viewport(),tree->visualItemRect(grounding).center(),true);
    dialog=dynamic_cast<MechanismDefinitionDialog*>(window.properties_dialog_);check(dialog,"Anchor no-op editor did not reopen");
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(staged_session.document().serialized()==anchor&&staged_session.revision()==revision,"Unchanged anchor Properties changed the construction");
    window.findChild<QAction*>("prepareMechanismAction")->trigger();flush();
    check(!view->rigid_motion_active()&&staged_session.document().serialized()==anchor&&staged_session.revision()==revision,"Incomplete mechanism preparation changed the construction");
    dialog=launch(id);dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    check(!window.properties_dialog_&&staged_session.revision()==revision,"Unchanged anchor confirmation created Undo");
    tree_pick(row("part-occurrence",path(0)));
    dialog=command("groundMechanismComponentAction","Fix to Assembly");
    check(dialog->active_input()==MechanismDefinitionDialog::Input::None&&dialog->pending==staged_session.document().mechanisms.front(),"Ground command did not consume the preselected component");
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(staged_session.revision()==revision,"Repeated preselected grounding created Undo");
    // Three preselected parts create two explicit rigid connections in one
    // transaction; unrelated anchors and source placements remain unchanged.
    const auto select_batch=[&] {
        tree_pick(row("part-occurrence",path(1)));
        for(int i=2;i<4;++i) {
            auto* entry=row("part-occurrence",path(i));tree->scrollToItem(entry);flush();const QPointF point=tree->visualItemRect(entry).center();
            for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,point,tree->viewport()->mapToGlobal(point.toPoint()),Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::ControlModifier);
                QApplication::sendEvent(tree->viewport(),&event);flush();
            }
        }
        check(row("part-occurrence",path(1))->isSelected()&&row("part-occurrence",path(2))->isSelected()&&row("part-occurrence",path(3))->isSelected(),"Ctrl-click did not retain the selected batch");
    };
    select_batch();
    dialog=command("fixMechanismComponentsAction","Fix parts together");
    check(dialog->pending.components.size()==4&&dialog->pending.joints.size()==2,"Batch rigid command omitted preselected members");
    std::set<std::string> batch_partners;
    for(const auto& joint:dialog->pending.joints){check(joint.references->first.instance_path.encoded()==path(3),"Batch rigid command lost its current primary component");batch_partners.insert(joint.references->second.instance_path.encoded());}
    check(batch_partners==std::set{path(1),path(2)},"Batch rigid command lost its selected partners");
    check(dialog->findChild<QComboBox*>("mechanismJoint")->isVisible()&&dialog->findChild<QComboBox*>("mechanismJoint")->count()==2,"Batch command cannot review its own connections");
    dialog->findChild<QComboBox*>("mechanismJoint")->setCurrentIndex(0);flush();
    check(dialog->findChild<QTableWidget*>("mechanismSupports")->item(0,2)->text()==QString::fromStdString(staged.components[3].name),"Batch review does not name its primary component");
    dialog->reject();flush();check(staged_session.document().serialized()==anchor,"Batch Cancel committed private joints");
    select_batch();
    dialog=command("fixMechanismComponentsAction","Fix parts together");const auto batch_saved=dialog->pending;
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!window.properties_dialog_&&staged_session.revision()==revision+1,"Batch rigid OK did not create exactly one transaction");
    window.undo_action_->trigger();flush();check(staged_session.document().serialized()==anchor,"Batch rigid Undo failed");
    window.redo_action_->trigger();flush();check(staged_session.document().mechanisms.front()==batch_saved,"Batch rigid Redo lost identities");
    staged_session.document().save(staged_file);check(assembly::AssemblyDocument::load(staged_file).mechanisms.front()==batch_saved,"Batch rigid reopening changed connections");
    window.undo_action_->trigger();flush();tree->clearSelection();view->clear_selection();
    dialog=command("addMechanismPrismaticAction","Add sliding joint");
    tree_pick(origin_row(path(0),"origin:axis:x"));tree_pick(origin_row(path(1),"origin:axis:x"));
    check(dialog->pending.components.size()==2&&dialog->pending.joints.back().kind==assembly::MechanismJointKind::Prismatic,"Dedicated slider did not add its exact support members");
    dialog->reject();flush();check(staged_session.document().serialized()==anchor,"Slider Cancel changed the saved anchor");
    dialog=command("addMechanismRevoluteAction","Add revolute joint");
    tree_pick(origin_row(path(0),"origin:axis:x"));
    check(dialog->active_input()==MechanismDefinitionDialog::Input::SecondSupport,"Guided joint did not arm its second support");
    check(!dialog->accepts_reference({assembly::MateReferenceKind::Axis,assembly::InstancePath{}.child(staged.components[0].occurrence_id),staged.components[0].source_document_id+":origin","origin:axis:x"}),"Guided joint accepts both supports on one member");
    tree_pick(origin_row(path(1),"origin:axis:x"));
    check(dialog->pending.components.size()==2&&dialog->pending.joints.size()==1,"Revolute command did not add exactly two support members");
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    check(!window.properties_dialog_&&staged_session.document().mechanisms.front().driven_joint_id.empty(),"Undriven joint could not be saved or acquired an implicit drive");
    dialog=command("fixMechanismComponentsAction","Fix parts together");
    tree_pick(row("part-occurrence",path(1)));tree_pick(row("part-occurrence",path(2)));
    check(dialog->pending.components.size()==3&&dialog->pending.joints.back().kind==assembly::MechanismJointKind::Fixed,"Guided fixed connection did not add its partner");
    const auto& fixed=*dialog->pending.joints.back().references;
    check(fixed.first.instance_path.occurrence_ids.front()==staged.components[1].occurrence_id&&fixed.second.instance_path.occurrence_ids.front()==staged.components[2].occurrence_id,"Explicit base/partner order was lost");
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!window.properties_dialog_,"Completed progressive definition did not commit");
    dialog=command("fixMechanismComponentsAction","Fix parts together");
    tree_pick(row("part-occurrence",path(2)));tree_pick(row("part-occurrence",path(3)));
    auto complete=dialog->pending;dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    check(!window.properties_dialog_&&complete.components.size()==4,"Second fixed connection did not save its explicit partner");
    check(complete.driven_joint_id.empty(),"Manual mechanism acquired an authored motor");
    tree_pick(row("mechanism-definition",{}));
    check(std::ranges::any_of(view->transient_edges(),[&](const auto& edge){return edge.reference.semantic_key=="mechanism-joint:"+complete.joints.front().id&&edge.color=="#8ACF6A";}),"Unprepared mechanism does not display its exact joint symbol");
    // Joint Properties uses the same focused presentation, retaining native
    // support identities and limits on an unchanged confirmation.
    auto* edit=window.findChild<QAction*>("defineMechanismAction");edit->setData(QString::fromStdString(id));edit->setProperty("mechanismJoint",QString::fromStdString(complete.joints.front().id));edit->trigger();flush();
    dialog=dynamic_cast<MechanismDefinitionDialog*>(window.properties_dialog_);check(dialog&&!dialog->findChild<QComboBox*>("mechanismDrive")->isVisible()&&dialog->findChild<QTableWidget*>("mechanismSupports")->isVisible(),"Joint edit opened the full manager");
    const auto edit_revision=staged_session.revision();dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(staged_session.revision()==edit_revision&&staged_session.document().mechanisms.front()==complete,"Focused joint no-op changed the model");
    tree_pick(row("part-occurrence",path(1)));
    const auto inspection_revision=staged_session.revision();const auto inspection_native=staged_session.document().serialized();
    bool partners_action=false;
    QTimer::singleShot(0,[&] {
        auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());check(menu,"Component context menu did not open");
        auto* action=menu->findChild<QAction*>("selectMechanismPartnersAction");
        check(action&&action->isEnabled()&&action->text()==settings.qt_translations.value("Select partners"),"Partner action unavailable or untranslated");
        partners_action=true;menu->setActiveAction(action);
        QKeyEvent press(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&press);
    });
    window.show_component_context_menu(path(1),tree->viewport()->mapToGlobal(tree->visualItemRect(tree->currentItem()).center()));flush();
    check(partners_action&&row("part-occurrence",path(1))->isSelected()&&row("part-occurrence",path(2))->isSelected()&&
        !row("part-occurrence",path(0))->isSelected()&&!row("part-occurrence",path(3))->isSelected(),"Select partners followed a moving joint or a transitive rigid connection");
    check(tree->currentItem()==row("part-occurrence",path(1))&&view->confirmed_candidate()&&view->confirmed_candidate()->instance_path==path(1),"Partner selection lost its primary component");
    std::set<std::string> selected_connections;
    for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->isSelected()&&(*it)->data(0,Qt::UserRole+3)=="mechanism-joint")selected_connections.insert((*it)->data(0,Qt::UserRole).toString().toStdString());
    check(selected_connections==std::set{complete.joints[1].id},"Partner selection did not identify precisely the direct rigid relationship");
    check(staged_session.revision()==inspection_revision&&staged_session.document().serialized()==inspection_native&&!view->rigid_motion_active(),"Partner inspection modified or prepared the mechanism");
    std::size_t visible_joint_icons=0;
    for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="mechanism-joint"&&
            (*it)->data(0,Qt::UserRole+4).toString().toStdString()==id) {
        check(!(*it)->icon(0).pixmap(24,24).isNull(),"Authored joint has no Tree type icon");++visible_joint_icons;
    }
    check(visible_joint_icons==complete.joints.size(),"Authored joints are missing from the Tree");
    window.findChild<QAction*>("prepareMechanismAction")->trigger();flush();
    check(view->rigid_motion_active()&&!view->motion_node_positions().empty()&&staged_session.document().mechanisms.front().driven_joint_id.empty(),"Manual mechanism without a motor did not prepare motion controls");
    assembly::PreparedSpatialMotion prepared(staged_session,id);check(prepared.move_joint(staged_session,0,.4).valid(),"Progressively authored hinge did not move");
    const auto rigid_before=prepared.definition().bodies[1].construction.inverse()*prepared.definition().bodies[2].construction;
    const auto rigid_after=prepared.body_poses()[1].inverse()*prepared.body_poses()[2];
    test::motion_fixture::near(rigid_before.translation,rigid_after.translation,"Progressively authored fixed partner detached");
    for(const auto axis:{kernel::Vec3{1,0,0},kernel::Vec3{0,1,0},kernel::Vec3{0,0,1}})
        test::motion_fixture::near(rigid_before.direction(axis),rigid_after.direction(axis),"Progressively authored fixed partner rotated relative to its base");
    dialog=launch(id);dialog->findChild<QComboBox*>("mechanismJoint")->setCurrentIndex(0);
    dialog->findChild<QPushButton*>("removeMechanismJoint")->click();flush();
    check(dialog->pending.driven_joint_id.empty(),"Removing the driving joint retained a dangling identity");
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!window.properties_dialog_,"Removing the drive could not save a partial definition");
    window.undo_action_->trigger();flush();check(staged_session.document().mechanisms.front()==complete,"Progressive definition Undo failed");
    window.redo_action_->trigger();flush();check(staged_session.document().mechanisms.front().driven_joint_id.empty(),"Progressive definition Redo failed");
    window.undo_action_->trigger();flush();window.save_action_->trigger();flush();
    check(assembly::AssemblyDocument::load(staged_file).mechanisms==std::vector{complete},"Progressive mechanism did not survive native GUI save/reopen");
    check(staged_session.document().serialized()["components"]==native["components"]&&kernel::body_calculation_count.load()==calculation_count,"Mechanism authoring changed ordinary placements or calculated material");
    dialog=launch();const auto second_created=staged_session.document().mechanisms;
    dialog->findChild<QLineEdit*>("mechanismName")->setText("Independent mechanism");
    tree_pick(row("part-occurrence",path(3)));
    const auto second_id=dialog->pending.id;
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    check(!window.properties_dialog_&&staged_session.document().mechanisms.size()==2&&
        staged_session.document().mechanisms.front()==complete&&second_id!=id,"Context creation replaced an existing mechanism");
    for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="mechanism-definition") {
        const auto icon=(*it)->icon(0);
        check(icon.pixmap(24,24,QIcon::Normal,QIcon::On).toImage()==icon.pixmap(24,24,QIcon::Normal,QIcon::Off).toImage(),
            "Expanding a mechanism changed its icon to a toolbar checked color");
    }
    dialog=launch(second_id);check(dialog->pending.id==second_id,"Properties opened the wrong mechanism");
    dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    window.undo_action_->trigger();flush();check(staged_session.document().mechanisms==second_created,"Second mechanism Properties Undo did not restore its explicit empty definition");
    window.undo_action_->trigger();flush();check(staged_session.document().mechanisms==std::vector{complete},"Second mechanism creation Undo changed the first");
    window.redo_action_->trigger();flush();check(staged_session.document().mechanisms==second_created,"Second mechanism creation Redo failed");
    window.redo_action_->trigger();flush();check(staged_session.document().mechanisms.size()==2,"Second mechanism Redo failed");
    window.undo_action_->trigger();flush();window.undo_action_->trigger();flush();window.save_action_->trigger();flush();
    std::cout<<"Progressive authoring language="<<language<<": anchor-only save, guarded prepare, no-op, guided rotary/linear/fixed commands, Cancel, automatic members, explicit base, removal of drive, Undo/Redo and reopen passed\n";
}
