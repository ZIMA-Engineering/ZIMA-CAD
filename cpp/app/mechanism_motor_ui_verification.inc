// Runs through the real workspace, dialog, timer, prepared solver and View.
if(qEnvironmentVariableIsSet("ZIMA_VERIFY_MECHANISM_MOTOR_ONLY")) {
    for(const auto* language:{"cs","en","de","fr","ru"})for(int variant=0;variant<5;++variant)for(double sign:{-1.,1.}) {
        auto native=variant==0?motion_fixture.document:slider_fixture.document;
        native.document_id=kernel::make_stable_id();auto& definition=native.mechanisms.front();definition.joints.reserve(5);
        auto& joint=definition.joints.front();const auto joint_id=joint.id;
        const bool angular=variant!=1;
        if(variant>0) {
            definition.kinematics=assembly::MechanismKinematics::Spatial;
            // Independent spatial coordinates are deltas from construction.
            joint.lower=-12.;joint.upper=8.;
            if(angular) {
                native.components[1].placement={};joint.kind=assembly::MechanismJointKind::Revolute;
                joint.references->first.semantic_key=joint.references->second.semantic_key="origin:axis:z";
                joint.lower=-8*std::numbers::pi;joint.upper=8*std::numbers::pi;
            }
        }
        std::string coupled_joint;double coupled_factor{};
        if(variant>=3) {
            auto follower=native.components[1];const auto previous=follower.occurrence_id;
            follower.occurrence_id=kernel::make_stable_id();follower.name="Driven follower";native.components.push_back(follower);
            definition.components.push_back({follower.occurrence_id,false,false});
            auto second_joint=joint;second_joint.id=kernel::make_stable_id();second_joint.name="Coupled output";
            for(auto* support:{&second_joint.references->first,&second_joint.references->second})
                if(support->instance_path.occurrence_ids.front()==previous)support->instance_path.occurrence_ids.front()=follower.occurrence_id;
            assembly::MechanismCoupling coupling;coupling.first_joint=joint.id;coupling.second_joint=second_joint.id;
            if(variant==3) {
                coupling.kind=assembly::MechanismCouplingKind::RotationRatio;coupling.value=-2.;coupled_factor=-2.;
                second_joint.lower=-4*std::numbers::pi;second_joint.upper=4*std::numbers::pi;
            }else {
                coupling.kind=assembly::MechanismCouplingKind::Screw;coupling.value=6.;coupling.handedness=-1;
                coupled_factor=-6./(2*std::numbers::pi);second_joint.kind=assembly::MechanismJointKind::Prismatic;
                second_joint.references->first.semantic_key=second_joint.references->second.semantic_key="origin:axis:z";
                second_joint.lower=-6.;second_joint.upper=6.;
            }
            coupled_joint=second_joint.id;definition.joints.push_back(second_joint);definition.couplings.push_back(coupling);
        }
        definition.drive_speed=sign*(angular?.5:2.);
        const auto mechanism_id=definition.id;
        const auto file=motion_directory/(std::string("motor-")+language+"-"+std::to_string(variant)+(sign<0?"-negative.asmz":"-positive.asmz"));
        native.synchronize_history();native.save(file);
        QTemporaryDir settings_dir;check(settings_dir.isValid(),"Motor settings directory failed");
        QSettings ini(settings_dir.filePath("config.ini"),QSettings::IniFormat);
        ini.setValue("Application/Language",QString::fromLatin1(language));
        ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));ini.sync();
        auto settings=ApplicationSettings::load(settings_dir.path());apply_application_translations(application,settings);
        AssemblyWorkspaceWindow window(QString::fromStdWString(directory.wstring()),settings_dir.path());
        window.resize(1400,950);window.show();
        check(window.open_document_path(QString::fromStdWString(file.wstring())),"Motor fixture did not open");flush();
        window.activate_mechanism(mechanism_id);flush();
        auto* view=window.viewer_;auto* owner=window.workspace_.open_assembly(native.document_id);
        auto* properties=window.findChild<QAction*>("defineMechanismMotorAction");
        auto* run=window.findChild<QAction*>("mechanismPlayerAction");
        check(properties&&run&&properties->isEnabled()&&run->isEnabled(),"Motor toolbar actions unavailable");
        check(properties->text()==settings.qt_translations.value("Motor properties")&&run->text()==settings.qt_translations.value("Player"),"Motor action localization failed");
        const auto revision=owner->session.revision();const auto stored=owner->session.document().serialized();
        const auto camera=view->camera_state();const auto anchor=view->camera_viewport_anchor();
        const auto calculations=kernel::body_calculation_count.load();
        const auto open_properties=[&] {
            auto* button=qobject_cast<QToolButton*>(window.tools_toolbar_->widgetForAction(properties));
            check(button&&button->isVisible(),"Motor properties control is not visible");button->click();flush();
            auto* dialog=dynamic_cast<MechanismDefinitionDialog*>(window.properties_dialog_);
            check(dialog&&dialog->windowType()==Qt::SubWindow,"Motor did not reuse internal Properties");
            auto* speed=dynamic_cast<ui::UnitDoubleSpinBox*>(dialog->findChild<QDoubleSpinBox*>("mechanismMotorSpeed"));
            check(speed&&speed->isVisible()&&speed->isEnabled()&&speed->suffix().endsWith("/s"),"Motor speed unit missing");
            check(std::abs(speed->value()-definition.drive_speed*(angular?180/std::numbers::pi:1))<1e-10,"Motor speed unit conversion failed");
            check(!dialog->findChild<QTableWidget*>("mechanismSupports")->isVisible(),"Motor exposes unrelated joint supports");
            if(variant==0&&sign>0)check(window.grab().save(QString::fromStdWString((directory/(std::string("motor-properties-")+language+".png")).wstring())),"Motor properties screenshot failed");
            return dialog;
        };
        const auto motor_row=[&]()->QTreeWidgetItem* {
            for(QTreeWidgetItemIterator it(window.tree_);*it;++it)
                if((*it)->data(0,Qt::UserRole+3)=="mechanism-motor"&&(*it)->data(0,Qt::UserRole).toString().toStdString()==joint_id)return *it;
            return nullptr;
        };
        if(variant==0&&sign>0) {
            auto* item=motor_row();check(item&&item->text(0)==settings.qt_translations.value("Motor"),"Localized motor Tree row missing");
            for(auto* parent=item->parent();parent;parent=parent->parent())parent->setExpanded(true);
            window.tree_->doItemsLayout();window.tree_->scrollToItem(item);flush();
            auto* viewport=window.tree_->viewport();const auto point=window.tree_->visualItemRect(motor_row()).center();
            for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,QPointF(point),QPointF(viewport->mapToGlobal(point)),Qt::LeftButton,
                    type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
                QApplication::sendEvent(viewport,&event);flush();
            }
            check(window.tree_->currentItem()==motor_row()&&!window.properties_dialog_&&owner->session.revision()==revision,"Motor single click opened Properties or changed history");
            QMouseEvent double_click(QEvent::MouseButtonDblClick,QPointF(point),QPointF(viewport->mapToGlobal(point)),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(viewport,&double_click);flush();
            auto* opened=dynamic_cast<MechanismDefinitionDialog*>(window.properties_dialog_);
            check(opened&&opened->findChild<QDoubleSpinBox*>("mechanismMotorSpeed")->isVisible(),"Motor Tree double click did not open its Properties");
            opened->reject();flush();
            bool menu_found=false;
            QTimer::singleShot(0,[&] {
                auto* menu=window.findChild<QMenu*>("mechanismDefinitionMenu");check(menu,"Motor context menu missing");
                auto* action=menu->findChild<QAction*>("editMechanismDefinitionAction");
                check(action&&action->text()==settings.qt_translations.value("Motor properties")&&!menu->findChild<QAction*>("removeMechanismDefinitionAction"),"Motor menu exposes the wrong object actions");
                menu_found=true;menu->setActiveAction(action);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);
            });
            window.tree_->customContextMenuRequested(window.tree_->visualItemRect(motor_row()).center());flush();
            opened=dynamic_cast<MechanismDefinitionDialog*>(window.properties_dialog_);
            check(menu_found&&opened,"Motor context Properties did not open");opened->reject();flush();
            check(owner->session.revision()==revision&&owner->session.document().serialized()==stored,"Motor Tree inspection changed native data");
        }
        auto* dialog=open_properties();
        dialog->findChild<QDoubleSpinBox*>("mechanismMotorSpeed")->setValue(123.25);
        dialog->reject();flush();
        check(owner->session.revision()==revision&&owner->session.document().serialized()==stored,"Motor Cancel changed native data");
        dialog=open_properties();dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(owner->session.revision()==revision&&owner->session.document().serialized()==stored,"Unchanged motor OK changed native data");
        dialog=open_properties();
        auto* speed=dialog->findChild<QDoubleSpinBox*>("mechanismMotorSpeed");
        speed->setValue(0);dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(window.properties_dialog_==dialog&&owner->session.revision()==revision,"Zero motor speed was committed");
        speed->setValue(definition.drive_speed*(angular?180/std::numbers::pi:1)*2);dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(!window.properties_dialog_&&owner->session.revision()>revision,"Motor speed edit did not commit");
        check(std::abs(owner->session.document().mechanisms.front().drive_speed-definition.drive_speed*2)<1e-12,"Motor speed stored in incorrect units");
        window.undo_action_->trigger();flush();check(owner->session.document().serialized()==stored,"Motor Undo lost native definition");
        window.redo_action_->trigger();flush();
        owner->session.document().save(file);
        check(assembly::AssemblyDocument::load(file).mechanisms==owner->session.document().mechanisms,"Motor save/reopen changed definition");
        window.undo_action_->trigger();flush();window.activate_mechanism(mechanism_id);flush();
        auto* motion=window.mechanism_controller(mechanism_id);check(motion,"Motor controller unavailable");
        motion->prepare();flush();
        if(!motion->active())std::cout<<"Motor preparation status: "<<motion->status().toStdString()<<std::endl;
        check(motion->active(),"Motor mechanism preparation failed");
        const auto initial=*motion->joint_coordinate(joint_id);
        const auto before=view->grabFramebuffer();const auto uploads=view->property("gpuMeshUploadCount").toULongLong();
        const auto* vertices=view->mesh().vertices.data();const auto model=owner->session.document().serialized();
        const auto generation=owner->session.revision();
        // Deterministic time steps use the same path as the real timer. No
        // event processing until paused, so the wall clock cannot interleave.
        check(motion->start_motor(),"Motor Start failed");QElapsedTimer measured;measured.start();
        for(int i=1;i<=100;++i) {
            const double seconds=i*.01;
            check(motion->advance_motor(seconds),"Motor time step failed");
            check(std::abs(*motion->joint_coordinate(joint_id)-(initial+definition.drive_speed*seconds))<2e-8,"Motor coordinate does not match signed time equation");
            if(!coupled_joint.empty())check(std::abs(*motion->joint_coordinate(coupled_joint)-coupled_factor*(initial+definition.drive_speed*seconds))<2e-8,"Motor output violated its transmission equation");
        }
        motion->pause_motor();flush();view->grabFramebuffer();
        const double elapsed_ms=measured.nsecsElapsed()/1e6;
        check(!motion->motor_running()&&view->grabFramebuffer()!=before,"Motor did not visibly move or pause");
        check(view->camera_state()==camera&&view->camera_viewport_anchor()==anchor,"Motor changed the camera");
        check(owner->session.revision()==generation&&owner->session.document().serialized()==model&&kernel::body_calculation_count.load()==calculations,"Motor playback changed native history or recalculated material");
        check(view->mesh().vertices.data()==vertices&&view->property("gpuMeshUploadCount").toULongLong()==uploads,"Motor uploaded source mesh again");
        const auto mark=[&] {
            return std::ranges::count_if(view->transient_screen_icons(),[&](const auto& icon) {
                return icon.reference.semantic_key=="mechanism-motor:"+joint_id&&icon.size==QSize(24,24)&&icon.pixel_offset==QPoint(28,0)&&!icon.icon.isNull();
            });
        };
        check(mark()==1,"Motor screen-sized symbol missing");
        if(variant==0&&sign>0)check(window.grab().save(QString::fromStdWString((directory/(std::string("motor-paused-")+language+".png")).wstring())),"Motor paused screenshot failed");
        view->navigate_camera({},QQuaternion{},.5,view->rect().center());flush();check(mark()==1,"Zoom changed motor symbol dimensions");
        view->set_camera_state(camera);view->set_camera_viewport_anchor(anchor);
        const auto paused=*motion->joint_coordinate(joint_id);
        check(motion->start_motor()&&motion->advance_motor(.25),"Motor resume failed");motion->pause_motor();
        check(std::abs(*motion->joint_coordinate(joint_id)-(paused+definition.drive_speed*.25))<2e-8,"Motor resume jumped to construction pose");
        if(variant>0) {
            check(motion->start_motor()&&motion->advance_motor(1000),"Motor did not reach exact limit");
            const double expected_limit=variant>=3?sign*2*std::numbers::pi:(sign>0?*joint.upper:*joint.lower);
            check(!motion->motor_running()&&std::abs(*motion->joint_coordinate(joint_id)-expected_limit)<1e-10,"Motor crossed its own or coupled limit or stopped early");
        }
        motion->reset();flush();
        check(std::abs(*motion->joint_coordinate(joint_id)-initial)<1e-10&&view->camera_state()==camera,"Motor reset changed construction pose or camera");
        // Exercise the real asynchronous Qt timer and toolbar pause separately.
        run->trigger();flush();
        auto* player=window.properties_dialog_;
        check(player&&player->windowType()==Qt::SubWindow&&!motion->motor_running(),"Player must open paused");
        auto* play=player->findChild<QAction*>("mechanismPlayerPlayAction");
        auto* pause=player->findChild<QAction*>("mechanismPlayerPauseAction");
        auto* stop=player->findChild<QAction*>("mechanismPlayerStopAction");
        auto* slider=player->findChild<QSlider*>("mechanismPlayerTimeline");
        check(play&&pause&&stop&&slider&&play->text()==settings.qt_translations.value("Start playback")&&
            pause->text()==settings.qt_translations.value("Pause playback")&&stop->text()==settings.qt_translations.value("Stop playback"),"Player controls not localized");
        slider->setValue(200);const double early=*motion->joint_coordinate(joint_id);
        slider->setValue(400);slider->setValue(200);
        check(std::abs(early-initial)>1e-5&&std::abs(*motion->joint_coordinate(joint_id)-early)<1e-8,"Motor seek drifted");
        stop->trigger();check(std::abs(*motion->joint_coordinate(joint_id)-initial)<1e-8,"Player stop did not rewind");
        play->trigger();QElapsedTimer wait;wait.start();while(wait.elapsed()<100)flush();
        check(motion->motor_running()&&pause->isEnabled()&&!play->isEnabled(),"Motor timer or Pause action unavailable");
        pause->trigger();flush();check(!motion->motor_running()&&std::abs(*motion->joint_coordinate(joint_id)-initial)>1e-5,"Actual timer did not move mechanism");
        const double stopped=*motion->joint_coordinate(joint_id);wait.restart();while(wait.elapsed()<40)flush();
        check(*motion->joint_coordinate(joint_id)==stopped,"Paused motor kept moving");
        player->reject();flush();
        check(motion->active()&&std::abs(*motion->joint_coordinate(joint_id)-initial)<1e-8,"Player Cancel lost pose");
        if(variant==0&&sign>0) {
            const auto before_removal=owner->session.document().serialized();const auto before_revision=owner->session.revision();
            dialog=open_properties();dialog->findChild<QComboBox*>("mechanismDrive")->setCurrentIndex(0);
            check(!dialog->findChild<QDoubleSpinBox*>("mechanismMotorSpeed")->isEnabled(),"Absent motor still enables its speed");
            dialog->reject();flush();
            check(owner->session.revision()==before_revision&&owner->session.document().serialized()==before_removal,"Motor removal Cancel changed native data");
            dialog=open_properties();dialog->findChild<QComboBox*>("mechanismDrive")->setCurrentIndex(0);
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(owner->session.document().mechanisms.front().driven_joint_id.empty()&&!motor_row(),"Motor removal retained definition or Tree row");
            auto* removed=window.mechanism_controller(mechanism_id);check(removed&&!removed->start_motor(),"Motor started without an explicit drive");
            owner->session.document().save(file);check(assembly::AssemblyDocument::load(file).mechanisms.front().driven_joint_id.empty(),"Removed motor returned after reopen");
            window.undo_action_->trigger();flush();check(owner->session.document().serialized()==before_removal&&motor_row(),"Motor removal Undo failed");
            window.redo_action_->trigger();flush();check(owner->session.document().mechanisms.front().driven_joint_id.empty()&&!motor_row(),"Motor removal Redo failed");
            window.undo_action_->trigger();flush();window.activate_mechanism(mechanism_id);flush();
            motion=window.mechanism_controller(mechanism_id);check(motion,"Restored motor controller missing");motion->prepare();flush();
        }
        check(motion->start_motor(),"Motor restart before source change failed");
        auto changed=owner->session.document();changed.mechanisms.front().drive_speed*=2;owner->session.commit(std::move(changed));
        check(!motion->advance_motor(.01)&&!motion->motor_running(),"Motor continued with obsolete source definition");
        std::cout<<"Motor language="<<language<<" variant="<<variant<<" sign="<<sign<<" steps=100 complete_dispatch_ms="<<elapsed_ms<<" PASS\n";
    }
    std::cout<<"Motor GUI: 50 signed planar/spatial revolute/slider/ratio/screw cases, exact timing and coupled limits, real timer, five languages, Cancel/no-op/Undo/Redo/reopen, stable camera and zero material work passed\n";
    return 0;
}
