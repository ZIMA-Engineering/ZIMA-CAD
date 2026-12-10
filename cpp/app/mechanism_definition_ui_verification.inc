// Actual authoring UI, followed by independent native equations and persistence.
{
    auto author=motion_fixture.document;author.document_id=kernel::make_stable_id();author.name="Authoring pair";
    author.components.resize(2);author.mechanisms.clear();author.synchronize_history();
    const auto file=motion_directory/(std::string("author-")+language+".asmz");author.save(file);
    check(window.open_document_path(QString::fromStdWString(file.wstring())),"Mechanism authoring fixture did not open");flush();
    window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Mechanisms);flush();
    if(const auto* active=window.workspace_.open_assembly(window.workspace_.active_document_id());active&&!active->session.document().mechanisms.empty())
        window.activate_mechanism(active->session.document().mechanisms.front().id);flush();
    for(const char* action_name:{"prepareMechanismAction","resetMechanismAction"}) {
        auto* action=window.findChild<QAction*>(action_name);auto* widget=window.tools_toolbar_->widgetForAction(action);
        check(widget&&widget->grab().save(QString::fromStdWString((directory/(std::string(action_name)+"-"+language+".png")).wstring())),"Mechanism native command capture failed");
    }
    auto* session=&window.workspace_.open_assembly(author.document_id)->session;
    auto native_before=session->document().serialized();const auto calls_before=kernel::body_calculation_count.load();
    auto revision_before=session->revision();auto* view=window.viewer_;
    const auto click=[&](QWidget* widget,QPointF point,bool twice=false) {
        for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,point,widget->mapToGlobal(point.toPoint()),Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(widget,&event);flush();
        }
        if(twice){QMouseEvent event(QEvent::MouseButtonDblClick,point,widget->mapToGlobal(point.toPoint()),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(widget,&event);flush();}
    };
    const auto field=[&](QTableWidget* table,int r,int col){table->scrollToItem(table->item(r,col));flush();click(table->viewport(),table->visualItemRect(table->item(r,col)).center());};
    const auto button=[&](QTableWidget* table,int r,int col){
        auto* widget=table->cellWidget(r,col);check(widget,"Reference control missing");
        auto* control=qobject_cast<QAbstractButton*>(widget);if(!control)control=widget->findChild<QAbstractButton*>();check(control,"Reference button missing");control->click();flush();
    };
    const auto tree_pick=[&](QTreeWidgetItem* item){item=settled_item(item);click(tree->viewport(),tree->visualItemRect(item).intersected(tree->viewport()->rect()).center());};
    const auto origin_row=[&](const std::string& path,const char* key)->QTreeWidgetItem* {
        for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="origin-reference"&&
            (*it)->data(0,Qt::UserRole+1).toString().toStdString()==path&&(*it)->data(0,Qt::UserRole+5)==key)return *it;
        return nullptr;
    };
    const auto launch=[&](std::string id={}) {
        auto* action=window.findChild<QAction*>("defineMechanismAction");check(action&&action->isEnabled(),"Mechanism editor command unavailable");
        check(action->text()==settings.qt_translations.value("Define mechanism")&&!action->icon().pixmap(24,24).isNull(),"Mechanism action is not localized or has no icon");
        if(id.empty()) {
            auto* group=settled_item(row("assembly-mechanisms-group",window.workspace_.active_occurrence_path()));bool invoked=false;
            QTimer::singleShot(0,[&] {
                auto* menu=window.findChild<QMenu*>("assemblyGroupMenu");check(menu,"Mechanisms context menu missing");
                auto* create=menu->findChild<QAction*>("createMechanismFromGroupAction");
                check(create&&create->text()==settings.qt_translations.value("Create mechanism")&&!create->icon().isNull(),"New mechanism action is unavailable or untranslated");
                invoked=true;menu->setActiveAction(create);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);
            });
            tree->customContextMenuRequested(tree->visualItemRect(group).intersected(tree->viewport()->rect()).center());flush();check(invoked,"Context creation was not invoked");
            const auto* owner=window.workspace_.open_assembly(window.workspace_.active_document_id());
            check(owner&&!owner->session.document().mechanisms.empty(),"New mechanism did not create an explicit definition");
            id=owner->session.document().mechanisms.back().id;
            check(window.selected_mechanism_id()==id&&!window.properties_dialog_,"New mechanism was not explicitly activated");
            if(owner->session.document().document_id==author.document_id) {
                check(owner->session.revision()==revision_before+1,"New mechanism did not commit exactly one definition");
                native_before=session->document().serialized();revision_before=session->revision();
            }
            action->setData(QString::fromStdString(id));action->trigger();flush();
        }else {action->setData(QString::fromStdString(id));action->trigger();flush();}
        auto* dialog=dynamic_cast<MechanismDefinitionDialog*>(window.properties_dialog_);check(dialog,"Mechanism editor did not open");
        check(dialog->parentWidget()==&window&&(dialog->windowFlags()&Qt::WindowType_Mask)==Qt::SubWindow&&window.rect().contains(dialog->geometry()),"Mechanism editor bypassed internal presentation");
        check(dialog->windowTitle()==settings.qt_translations.value("Mechanism properties"),"Mechanism title is not localized");return dialog;
    };
    tree->clearSelection();flush();auto* dialog=launch();
    dialog->findChild<QComboBox*>("mechanismKinematics")->setCurrentIndex(0);flush();
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    check(window.properties_dialog_==dialog&&session->revision()==revision_before,"Incomplete mechanism committed");
    auto* members=dialog->findChild<QTableWidget*>("mechanismMembers");
    field(members,0,2); // Changing kinematics deliberately ends reference entry.
    const auto path0=assembly::InstancePath{}.child(author.components[0].occurrence_id).encoded();
    const auto path1=assembly::InstancePath{}.child(author.components[1].occurrence_id).encoded();
    tree_pick(row("part-occurrence",path0));check(dialog->pending.components.size()==1&&dialog->pending.components[0].grounded,"Fixed member Tree input failed");
    field(members,1,2);
    view->set_view_direction({0,0,1},0,false,0);view->fit_points({{-20,-20,-5},{110,70,10}});flush();
    bool picked=false;
    for(int y=16;y<view->height()-16&&!picked;y+=8)for(int x=16;x<view->width()-16&&!picked;x+=8) {
        const auto offered=view->selection_candidates_at({double(x),double(y)});
        if(!offered.empty()&&offered.front().kind==viewer::CandidateKind::Occurrence&&offered.front().instance_path==path1) {click(view,{double(x),double(y)});picked=true;}
    }
    check(picked&&dialog->pending.components.size()==2,"Moving member View input failed");
    button(members,1,3);check(dialog->inspected_members().contains(author.components[1].occurrence_id)&&!view->transient_edges().empty(),"Member eye omitted exact occurrence wire");
    button(members,1,1);check(dialog->pending.components.size()==1&&view->transient_edges().empty()&&dialog->active_input()==MechanismDefinitionDialog::Input::Member,"Member clear retained inspection or failed to arm entry");
    tree_pick(row("part-occurrence",path1));check(dialog->pending.components.size()==2,"Member Tree re-entry failed");
    auto* adopted=dialog->findChild<QTableWidget*>("mechanismAdoptedRows");
    const auto policy=[&](int value){auto* choice=qobject_cast<QComboBox*>(adopted->cellWidget(0,1));check(choice&&choice->findData(value)>=0,"Placement policy unavailable");choice->setCurrentIndex(choice->findData(value));flush();};
    policy(1);check(dialog->pending.joints.size()==1,"Placement row adoption failed");
    button(members,0,1);check(dialog->pending.components.size()==2,"Member used as adopted target was removed");
    policy(3);check(dialog->pending.joints.empty()&&dialog->pending.released_placement_references.size()==1,"Explicit release did not replace adoption");
    policy(0);check(dialog->pending.released_placement_references.empty(),"Construction constraint restore failed");
    policy(1);const auto joint_id=dialog->pending.joints[0].id;
    // A second authored joint uses exact persisted Origin points. Clearing a
    // support retains the structural joint; picking the same Tree row works.
    dialog->findChild<QPushButton*>("addRevoluteJoint")->click();flush();
    tree_pick(origin_row(path0,"origin:point"));check(dialog->pending.joints[1].references->first.owner_id==author.components[0].source_document_id+":origin","Authored first support Tree input failed");
    auto* supports=dialog->findChild<QTableWidget*>("mechanismSupports");field(supports,1,2);tree_pick(origin_row(path1,"origin:point"));
    check(dialog->pending.joints[1].references->second.instance_path.occurrence_ids==std::vector{author.components[1].occurrence_id},"Authored second support has wrong occurrence");
    button(supports,1,3);check(dialog->inspected_references().size()==1,"Support inspection failed");
    button(supports,1,1);check(dialog->pending.joints.size()==2&&dialog->pending.joints[1].references->second.owner_id.empty()&&dialog->inspected_references().empty(),"Support clear deleted joint or retained inspection");
    tree_pick(origin_row(path1,"origin:point"));check(!dialog->pending.joints[1].references->second.owner_id.empty(),"Repeated selected Tree support did not re-enter");
    dialog->findChild<QPushButton*>("removeMechanismJoint")->click();flush();check(dialog->pending.joints.size()==1&&dialog->pending.joints[0].id==joint_id,"Removing authored joint changed adopted joint identity");
    auto* drive=dialog->findChild<QComboBox*>("mechanismDrive");drive->setCurrentIndex(drive->findData(QString::fromStdString(joint_id)));
    dialog->findChild<QCheckBox*>("mechanismLowerEnabled")->setChecked(true);dialog->findChild<QCheckBox*>("mechanismUpperEnabled")->setChecked(true);
    dialog->findChild<QDoubleSpinBox*>("mechanismLower")->setValue(-100);dialog->findChild<QDoubleSpinBox*>("mechanismUpper")->setValue(100);
    dialog->findChild<QComboBox*>("mechanismPlane")->setCurrentIndex(3);flush();
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(window.properties_dialog_==dialog&&session->revision()==revision_before,"Unselected motion plane committed a hidden default");
    tree_pick(origin_row(path0,"origin:plane:xy"));
    check(dialog->pending.plane_reference&&dialog->pending.plane_reference->instance_path.occurrence_ids==std::vector{author.components[0].occurrence_id},"Exact selected motion plane lost owner");
    auto* plane_table=dialog->findChild<QTableWidget*>("mechanismPlaneReference");button(plane_table,0,3);
    check(dialog->inspected_references().size()==1&&dialog->active_input()==MechanismDefinitionDialog::Input::None,"Plane inspection armed replacement");button(plane_table,0,3);
    const auto upper_y=members->mapTo(dialog,QPoint{}).y();dialog->resize(dialog->size()+QSize(80,100));flush();
    check(members->mapTo(dialog,QPoint{}).y()==upper_y&&window.rect().contains(dialog->geometry()),"Mechanism resize moved upper fields");
    const auto authored=dialog->pending;
    check(window.grab().save(QString::fromStdWString((directory/(std::string("mechanism-definition-")+language+".png")).wstring())),"Mechanism editor capture failed");
    QElapsedTimer confirm_timer;confirm_timer.start();dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    check(!window.properties_dialog_&&session->revision()==revision_before+1&&session->document().mechanisms==std::vector{authored},"Mechanism OK did not commit exactly one native definition");
    std::cout<<"Mechanism editor language="<<language<<" confirm_ms="<<confirm_timer.nsecsElapsed()/1e6<<'\n';
    auto expected=author;expected.mechanisms={authored};
    check(session->document().serialized()==expected.serialized(),"Mechanism policies changed construction components");
    session->document().save(file);
    check(authored.kinematics==assembly::MechanismKinematics::Planar,"Authored mechanism retained Spatial kinematics after choosing Planar");
    check(std::ranges::any_of(authored.components,[](const auto& member){return member.grounded;}),"Authored mechanism lost its fixed member");
    check(std::ranges::any_of(authored.joints,[](const auto& joint){return joint.kind!=assembly::MechanismJointKind::Fixed;}),"Authored mechanism has no movable joint");
    assembly::PreparedPlanarMotion motion(*session,authored.id);
    check(motion.move_to(*session,-.9).valid(),"GUI-authored mechanism failed native preparation/movement");
    test::motion_fixture::near(motion.poses()[1].point({20*std::cos(.7),20*std::sin(.7),0}),{20*std::cos(.9),20*std::sin(.9),0},"GUI-authored rotation violates exact pivot/radius");
    const auto retained=motion.poses();check(!motion.move_to(*session,-2).valid()&&motion.poses()==retained,"GUI-authored limits failed to retain last pose");
    const auto committed=session->document().serialized();const auto revision=session->revision();
    dialog=launch(authored.id);dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    check(!window.properties_dialog_&&session->revision()==revision,"Unchanged mechanism OK created Undo");
    dialog=launch(authored.id);dialog->findChild<QLineEdit*>("mechanismName")->setText("Cancelled edit");dialog->reject();flush();
    check(session->document().serialized()==committed,"Mechanism Cancel changed native state");
    window.undo_action_->trigger();flush();check(session->document().serialized()==native_before,"Mechanism Undo did not restore native document");
    window.redo_action_->trigger();flush();check(session->document().serialized()==committed,"Mechanism Redo did not restore definition identity");
    session->document().save(file);const auto reopened=assembly::AssemblyDocument::load(file);check(reopened.mechanisms==std::vector{authored},"Mechanism native reopening changed definitions");
    window.findChild<QAction*>("prepareMechanismAction")->trigger();flush();
    check(view->rigid_motion_active()&&view->motion_control_handle_position(),"GUI-authored definition did not prepare manual View control");
    window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Assembly);flush();
    window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Mechanisms);flush();
    if(const auto* active=window.workspace_.open_assembly(window.workspace_.active_document_id());active&&!active->session.document().mechanisms.empty())
        window.activate_mechanism(active->session.document().mechanisms.front().id);flush();
    check(kernel::body_calculation_count.load()==calls_before,"Mechanism authoring performed an OCCT body calculation");
    auto* definition_row=row("mechanism-definition",{});check(definition_row,"Definition Tree row missing after creation");
    tree_pick(definition_row);
    QTimer::singleShot(0,[&] {
        if(auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget())) {
            auto* remove=menu->findChild<QAction*>("removeMechanismDefinitionAction");
            if(remove){menu->setActiveAction(remove);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);}else menu->close();
        }
    });
    tree->customContextMenuRequested(tree->visualItemRect(definition_row).center());flush();
    check(session->document().mechanisms.empty(),"Definition Tree deletion failed");window.undo_action_->trigger();flush();check(session->document().mechanisms==std::vector{authored},"Definition deletion Undo lost native definition");
    // Author a slider with exact axis supports and limits, including explicit
    // release/restoration of source grounding without changing the source.
    auto sliding_document=slider_fixture.document;sliding_document.document_id=kernel::make_stable_id();sliding_document.mechanisms.clear();
    sliding_document.components[1].grounded=true;const auto sliding_file=motion_directory/(std::string("author-slider-")+language+".asmz");sliding_document.save(sliding_file);
    check(window.open_document_path(QString::fromStdWString(sliding_file.wstring())),"Slider authoring fixture did not open");flush();
    window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Mechanisms);flush();
    if(const auto* active=window.workspace_.open_assembly(window.workspace_.active_document_id());active&&!active->session.document().mechanisms.empty())
        window.activate_mechanism(active->session.document().mechanisms.front().id);flush();tree->clearSelection();dialog=launch();
    const auto fixed_path=assembly::InstancePath{}.child(sliding_document.components[0].occurrence_id).encoded();
    const auto sliding_path=assembly::InstancePath{}.child(sliding_document.components[1].occurrence_id).encoded();
    dialog->findChild<QComboBox*>("mechanismKinematics")->setCurrentIndex(0);flush();
    field(dialog->findChild<QTableWidget*>("mechanismMembers"),0,2);
    tree_pick(row("part-occurrence",fixed_path));members=dialog->findChild<QTableWidget*>("mechanismMembers");field(members,1,2);tree_pick(row("part-occurrence",sliding_path));
    button(members,1,4);button(members,1,5);
    check(!dialog->pending.components[1].grounded&&dialog->pending.components[1].release_grounding,"Source grounding was not explicitly released");
    dialog->findChild<QPushButton*>("addPrismaticJoint")->click();flush();
    tree_pick(origin_row(fixed_path,"origin:point"));check(dialog->pending.joints[0].references->first.owner_id.empty(),"Slider accepted a point instead of an axis");
    tree_pick(origin_row(fixed_path,"origin:axis:x"));supports=dialog->findChild<QTableWidget*>("mechanismSupports");field(supports,1,2);tree_pick(origin_row(sliding_path,"origin:axis:x"));
    drive=dialog->findChild<QComboBox*>("mechanismDrive");drive->setCurrentIndex(1);
    dialog->findChild<QCheckBox*>("mechanismLowerEnabled")->setChecked(true);dialog->findChild<QCheckBox*>("mechanismUpperEnabled")->setChecked(true);
    dialog->findChild<QDoubleSpinBox*>("mechanismLower")->setValue(25);dialog->findChild<QDoubleSpinBox*>("mechanismUpper")->setValue(5);
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(window.properties_dialog_==dialog,"Reversed slider limits committed");
    dialog->findChild<QDoubleSpinBox*>("mechanismLower")->setValue(5);dialog->findChild<QDoubleSpinBox*>("mechanismUpper")->setValue(25);
    const auto sliding_definition=dialog->pending;
    QMouseEvent middle(QEvent::MouseButtonDblClick,QPointF(30,30),view->mapToGlobal(QPoint(30,30)),Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);QApplication::sendEvent(view,&middle);flush();
    check(!window.properties_dialog_,"Shared middle double-click did not confirm mechanism properties");
    auto& sliding_session=window.workspace_.open_assembly(sliding_document.document_id)->session;
    check(sliding_session.document().components[1].grounded&&sliding_session.document().mechanisms==std::vector{sliding_definition},"Slider definition altered source grounding");
    assembly::PreparedPlanarMotion sliding_motion(sliding_session,sliding_definition.id);
    check(sliding_motion.move_to(sliding_session,23).valid(),"GUI-authored slider did not move");
    test::motion_fixture::near(sliding_motion.poses()[1].point({17,0,0}),{23,0,0},"GUI-authored slider violates independent axis coordinate");
#include "spatial_definition_ui_verification.inc"
#include "progressive_definition_ui_verification.inc"
    // Existing branch definitions are preserved in both root and nested owners.
    for(bool nested_edit:{false,true}) {
        check(window.open_document_path(QString::fromStdWString((motion_directory/(nested_edit?"parent.asmz":"linkage.asmz")).wstring())),"Mechanism edit fixture failed to open");flush();
        const auto prefix=nested_edit?assembly::InstancePath{}.child(moving_group.occurrence_id).encoded():std::string{};
        if(nested_edit){check(window.activate_occurrence_for_test(prefix),"Mechanism nested owner failed to activate");flush();}
        window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Mechanisms);flush();
    if(const auto* active=window.workspace_.open_assembly(window.workspace_.active_document_id());active&&!active->session.document().mechanisms.empty())
        window.activate_mechanism(active->session.document().mechanisms.front().id);flush();
        auto* owner=window.workspace_.open_assembly(motion_fixture.document.document_id);const auto baseline=owner->session.document().serialized();
        const auto top_baseline=window.workspace_.open_assembly(window.workspace_.displayed_document_id())->session.document().serialized();
        auto* entry=row("mechanism-definition",prefix);check(entry,"Authored mechanism Tree row is missing");tree_pick(entry);
        check(!window.properties_dialog_&&owner->session.document().serialized()==baseline,"Mechanism single click edited native data");
        click(tree->viewport(),tree->visualItemRect(entry).center(),true);
        check(!window.properties_dialog_&&window.selected_mechanism_id()==motion_fixture.document.mechanisms[0].id,
            "Mechanism Tree double click did not activate its explicit definition");
        dialog=launch(motion_fixture.document.mechanisms[0].id);
        auto* joint=dialog->findChild<QComboBox*>("mechanismJoint");joint->setCurrentIndex(1);flush();
        const auto joints=dialog->pending.joints;dialog->findChild<QPushButton*>("removeMechanismJoint")->click();flush();
        check(dialog->pending.joints==joints&&dialog->pending.branches==motion_fixture.document.mechanisms[0].branches,"Branch-protected joint removal altered the solution");
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(!window.properties_dialog_&&owner->session.document().serialized()==baseline&&window.workspace_.open_assembly(window.workspace_.displayed_document_id())->session.document().serialized()==top_baseline,"Unchanged nested editor changed native owner or parent");
        if(nested_edit) {
            dialog=launch(motion_fixture.document.mechanisms[0].id);dialog->findChild<QLineEdit*>("mechanismName")->setText("Nested authoring edit");
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!window.properties_dialog_&&owner->session.document().mechanisms[0].name=="Nested authoring edit"&&window.workspace_.open_assembly(window.workspace_.displayed_document_id())->session.document().serialized()==top_baseline,"Nested edit did not stay in immediate owner");
            window.undo_action_->trigger();flush();check(owner->session.document().serialized()==baseline,"Nested definition Undo failed");
        }
    }
}
