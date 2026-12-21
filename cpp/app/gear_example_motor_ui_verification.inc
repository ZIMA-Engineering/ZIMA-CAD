// Validate a saved native example through production activation, timer and View.
auto& session=window.workspace_.open_assembly(window.workspace_.active_document_id())->session;
check(session.document().mechanisms.size()==1,"Gear example has no unique mechanism");
const auto definition=session.document().mechanisms.front();
check(definition.joints.size()==2&&definition.couplings.size()==1,"Gear example joint/coupling count changed");
const auto native=session.document().serialized();const auto revision=session.revision();
const auto calculations=kernel::body_calculation_count.load();
std::uint64_t rotor_calculations=0;
auto* mechanismMode=window.findChild<QToolButton*>("mechanismsModeButton");
check(mechanismMode&&mechanismMode->isEnabled(),"Mechanisms mode unavailable");
mechanismMode->click();flush();
check(window.selected_mechanism_id()==definition.id&&session.revision()==revision&&
      kernel::body_calculation_count.load()==calculations,"First mechanism was not activated without recalculation");
auto* create=window.findChild<QAction*>("createMechanismAction");
check(create&&create->isEnabled()&&window.tools_toolbar_->actions().contains(create)&&
    window.command_insert_menu_->actions().contains(create),"Missing mechanism creation command");
if(qEnvironmentVariableIsSet("ZIMA_VERIFY_WANKEL_GEARS")) {
    auto* pick=window.findChild<QAction*>("mechanismGearPairAction");
    check(pick&&pick->isEnabled()&&window.tools_toolbar_->actions().contains(pick),"Gear picker missing");
    auto* tree=window.findChild<QTreeWidget*>("documentTree");check(tree,"Missing gear tree");
    tree->clearSelection();
    QElapsedTimer clock;clock.start();pick->trigger();flush();
    auto* d=window.properties_dialog_;
    check(d&&d->objectName()=="mechanismDefinitionDialog","No gear picker");
    std::cout<<"Gear command open (ms) "<<clock.elapsed()<<std::endl;
    auto* gears=d->findChild<QTableWidget*>("mechanismMembers");
    const auto select=[&](int wheel) {
        const auto id=session.document().components.at(wheel).occurrence_id;
        const auto path=QString::fromStdString(assembly::InstancePath{{id}}.encoded());
        for(QTreeWidgetItemIterator it(tree);*it;++it) {
            if((*it)->data(0,Qt::UserRole+1).toString()!=path||
                !(*it)->data(0,Qt::UserRole+3).toString().endsWith("-occurrence"))continue;
            tree->scrollToItem(*it);flush();
            const auto pt=tree->visualItemRect(*it).center();
            for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,pt,tree->viewport()->mapToGlobal(pt),Qt::LeftButton,
                    type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(tree->viewport(),&event);
            }
            flush();return;
        }
        check(false,"Gear component unavailable in tree");
    };
    select(3);select(2);
    check(gears&&gears->item(0,5)&&gears->item(0,5)->text()=="40"&&gears->item(1,5)&&gears->item(1,5)->text()=="60","Actual gear selection failed");
    check(d->grab().save(QString::fromStdWString((directory/"gear-command.png").wstring())),"Gear capture failed");
    clock.restart();d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
    std::cout<<"Gear command unchanged OK (ms) "<<clock.elapsed()<<std::endl;
    check(!window.properties_dialog_&&session.revision()==revision,"Unchanged Wankel pair caused an edit");
}
auto* prepare=window.findChild<QAction*>("prepareMechanismAction");
check(prepare&&prepare->isEnabled(),"Example Prepare action unavailable");prepare->trigger();flush();
auto* motion=window.mechanism_controller(definition.id);
if(motion&&!motion->active())std::cerr<<"Gear preparation: "<<motion->status().toStdString()<<std::endl;
check(motion&&motion->active(),"Native gear example did not prepare");
const auto frame=view->grabFramebuffer();const auto camera=view->camera_state();
// A language-independent preview of the authored pair for Guides / Work examples.
check(frame.save(QString::fromStdWString((directory/"gear-pair.png").wstring())),"Gear preview capture failed");
const auto uploads=view->property("gpuMeshUploadCount").toULongLong();
const auto* vertices=view->mesh().vertices.data();
check(window.grab().save(QString::fromStdWString((directory/"gear-construction.png").wstring())),"Construction capture failed");
check(motion->start_motor(),"Native gear motor failed to start");
for(int step=1;step<=120;++step) {
    const double t=step*.01;
    check(motion->advance_motor(t),"Gear motor step failed");
    const double q=definition.drive_speed*t;
    check(std::abs(*motion->joint_coordinate(definition.joints[0].id)-q)<1e-10&&
        std::abs(*motion->joint_coordinate(definition.joints[1].id)-definition.couplings[0].value*q)<1e-10,
        "Displayed motor violated the gear ratio");
}
motion->pause_motor();flush();
check(view->grabFramebuffer()!=frame,"Native gear motor did not visibly move");
check(window.grab().save(QString::fromStdWString((directory/"gear-moving.png").wstring())),"Motion capture failed");
auto* run=window.findChild<QAction*>("mechanismPlayerAction");
check(run&&run->isEnabled(),"Native gear player missing");run->trigger();flush();
auto* player=dynamic_cast<MechanismPlayer*>(window.properties_dialog_);
check(player&&!motion->motor_running(),"Gear player did not open paused");
auto* slider=player->findChild<QSlider*>("mechanismPlayerTimeline");
auto* play=player->findChild<QToolButton*>("mechanismPlayerPlayButton");
auto* pause=player->findChild<QToolButton*>("mechanismPlayerPauseButton");
auto* stop=player->findChild<QToolButton*>("mechanismPlayerStopButton");
check(slider&&play&&pause&&stop,"Gear player controls missing");
const double base=*motion->joint_coordinate(definition.joints[0].id);
play->click();
QElapsedTimer wait;wait.start();while(wait.elapsed()<150)flush();
check(motion->motor_running()&&slider->value()>0,"Real gear motor timer did not start");pause->click();flush();
check(!motion->motor_running(),"Gear player did not pause the motor");
if(qEnvironmentVariableIsSet("ZIMA_VERIFY_WANKEL_GEARS")) {
    for(int tick:{900,125,1000,250}) {
        slider->setValue(tick);flush();
        const auto angle=base+std::copysign(6*std::numbers::pi*tick/1000.,definition.drive_speed);
        check(std::abs(*motion->joint_coordinate(definition.joints[0].id)-angle)<1e-8&&
            std::abs(*motion->joint_coordinate(definition.joints[1].id)+angle*2/3)<1e-8,"Wankel seek failed");
    }
    check(window.grab().save(QString::fromStdWString((directory/"gear-player.png").wstring())),"Player capture failed");
    auto* graphs=player->findChild<QPushButton*>("mechanismGraphs");
    auto* chart=dynamic_cast<MechanismChart*>(player->findChild<QWidget*>("mechanismChart"));
    auto* quantity=player->findChild<QComboBox*>("mechanismQuantity");
    auto* signal=player->findChild<QComboBox*>("mechanismSignal");
    auto* toggle=player->findChild<QPushButton*>("mechanismToggleCurve");
    check(graphs&&chart&&quantity&&signal&&toggle&&window.tools_toolbar_->actions().last()==run,
          "Graph controls missing or player out of order");
    check(graphs->text()==QObject::tr("Graphs"),"Graphs button not translated");
    const auto paused=motion->joint_coordinate(definition.joints[0].id);
    QElapsedTimer sample;sample.start();graphs->click();flush();
    std::cerr<<"Graph open and paint: "<<sample.elapsed()<<" ms, channels: "<<chart->lines.size()<<std::endl;
    check(graphs->isChecked()&&chart->isVisible()&&chart->lines.size()==2&&
          motion->joint_coordinate(definition.joints[0].id)==paused&&slider->value()==250,"Graph sampling changed pose or failed");
    const auto sign=std::copysign(1.,definition.drive_speed);
    const auto verify_series=[&](int row,double end,bool linear,double tolerance) {
        const auto& values=chart->lines.at(row).y;
        for(std::size_t i=0;i<values.size();++i)
            check(std::abs(values[i]-(linear?end*i/(values.size()-1):end))<tolerance,"Wankel plot samples diverged");
    };
    check(quantity->currentText()==QObject::tr("Angle change")&&toggle->text()==QObject::tr("Remove curve"),
        "Graph selector localization");
    verify_series(0,sign*1080,true,1.e-7);verify_series(1,sign*360,true,1.e-7);
    check(player->grab().save(QString::fromStdWString((directory/"gear-graph.png").wstring())),"Graph capture failed");
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_GRAPH_THEME")) {
        const auto initial=ApplicationSettings::load(QDir::currentPath());
        auto palette=initial;
        for(const auto* theme:{"light","dark","light"}) {
            palette.theme=theme;
            apply_application_appearance(application,palette);flush();
            const auto background=chart->grab().toImage().pixelColor(1,1);
            check((background.lightness()>128)==(palette.theme=="light")&&
                paused==motion->joint_coordinate(definition.joints[0].id),"Graph theme or pose changed incorrectly");
        }
        apply_application_appearance(application,initial);flush();
    }
    const auto choose=[&](int q){quantity->setCurrentIndex(quantity->findData(q));flush();};
    choose(MechanismSamples::AngularSpeed);
    const auto speed=definition.drive_speed;
    verify_series(0,speed*180/std::numbers::pi,false,1.e-7);
    verify_series(1,speed*60/std::numbers::pi,false,1.e-7);
    choose(MechanismSamples::AngularAcceleration);
    verify_series(0,0,false,1.e-6);verify_series(1,0,false,1.e-6);
    choose(MechanismSamples::Speed);
    signal->setCurrentIndex(1);toggle->click();flush();
    check(chart->lines.size()==2,"Adding rotor origin failed");
    verify_series(1,15*std::abs(speed),false,5.e-5);
    choose(MechanismSamples::Acceleration);
    verify_series(1,15*speed*speed,false,5.e-4);
    choose(MechanismSamples::Distance);
    verify_series(1,90*std::numbers::pi,true,1.e-4);
    toggle->click();flush();check(chart->lines.size()==1,"Removing graph line failed");
    choose(MechanismSamples::Rotation);
    const auto scrub=[&](QEvent::Type type,double phase) {
        const auto pos=QPointF(chart->plot.left()+phase*chart->plot.width(),chart->plot.center().y());
        QMouseEvent e(type,pos,chart->mapToGlobal(pos),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
            type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(chart,&e);flush();
        check(!motion->motor_running()&&slider->value()==qRound(phase*1000)&&
            std::abs(*motion->joint_coordinate(definition.joints[0].id)-base-sign*6*std::numbers::pi*phase)<1e-8&&
            std::abs(chart->value(chart->lines.at(1))-sign*360*phase)<1e-7,"Chart seek lost synchronisation");
    };
    scrub(QEvent::MouseButtonPress,.71);scrub(QEvent::MouseMove,.3456);scrub(QEvent::MouseButtonRelease,.25);
    auto* axis=player->findChild<QComboBox*>("loadAxis");
    auto* output=player->findChild<QComboBox*>("loadOutput");
    auto* knots=player->findChild<QLineEdit*>("loadKnots");
    auto* cycle=player->findChild<QCheckBox*>("loadRepeat");
    auto* section=player->findChild<QWidget*>("wankelSection");
    auto* transfer=player->findChild<QPushButton*>("copyLoadToFem");
    check(axis&&output&&knots&&cycle&&section&&transfer,"Missing load controls");
    choose(MechanismGraph::Load);
    check(quantity->currentText()==QObject::tr("Load history")&&axis->count()==2&&
        axis->currentText()==QObject::tr("Time [s]")&&output->count()==4&&knots->isVisible()&&
        !section->isVisible()&&cycle->text()==QObject::tr("Repeat"),"Load controls or translation");
    const auto value=[&] {
        check(chart->lines.size()==1&&chart->load_value.has_value(),"Missing load readout");
        return chart->value(chart->lines.front());
    };
    knots->setText("0=0; 0=1");flush();
    check(chart->lines.empty()&&!chart->error.isEmpty()&&!transfer->isEnabled(),"Duplicate times accepted");
    knots->setText("0=1; 0.00001=3,5; 0.00002=0");
    check(value()==0.&&std::abs(std::ranges::max(chart->lines.front().y)-3.5)<1.e-10,"Lost short load pulse");
    cycle->click();
    check(chart->lines.empty(),"Open cycle accepted");
    cycle->click();
    const auto verify_transfer=[&](document::FemConditionKind kind,double expected,bool accept) {
        transfer->click();flush();
        document::FemCondition condition;
        condition.id="load-target";condition.name="Load";condition.kind=kind;
        condition.region=document::FemRegionKind::Surface;
        condition.references.push_back({"body","surface",{}});
        condition.placement.reference_valid=true;
        std::optional<document::FemCondition> result;
        auto* dialog=new FemConditionDialog(condition,[&](auto v){result=std::move(v);},&window,true);
        dialog->show();flush();
        auto* take=dialog->findChild<QPushButton*>("takeFemLoad");
        auto* spin=dialog->findChild<QDoubleSpinBox*>("femLoadPosition");
        check(take&&spin&&take->isVisible()&&take->isEnabled()&&take->text()==QObject::tr("Use value"),"Load handoff missing");
        using K=document::FemConditionKind;
        const auto read=[&]{
            const auto v=dialog->pending_value();
            return kind==K::Pressure?(v.pressure_reversed?-v.pressure_MPa:v.pressure_MPa):kind==K::Force?v.force_N:v.heat_W;
        };
        const auto old=read();
        if(kind==K::Pressure&&accept) {
            check(std::abs(std::remainder(spin->value()-225.,1080.))<1.e-6,"Copied drive coordinate changed");
            spin->setValue(45.);
            check(read()==old,"Selecting a position applied the load");
            take->click();
            check(std::abs(read()-.05)<1.e-8,"Interpolated pressure");
            dialog->findChild<QSlider*>("femLoadRange")->setValue(125);
            check(spin->value()==135.,"Load position slider");
            check(dialog->grab().save(QString::fromStdWString((directory/"fem-load-picker.png").wstring())),"Load picker capture");
        }
        take->click();
        check(std::abs(read()-expected)<1.e-8&&!result,"Wrong signed FEM value or premature commit");
        dialog->findChild<QDialogButtonBox*>()->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
        check(bool(result)==accept,"Load confirmation or Cancel failed");
        if(result)check(result->pressure_MPa==expected&&!result->pressure_reversed,"Pressure not committed");
    };
    for(int q=1;q<=3;++q) {
        output->setCurrentIndex(q);knots->setText("0=-2,5");
        check(value()==-2.5,"Load type or decimal comma");
        if(q==3)check(!transfer->isEnabled(),"Electric current offered as thermal power");
        else verify_transfer(q==1?document::FemConditionKind::Pressure:document::FemConditionKind::HeatSource,-2.5,false);
    }
    output->setCurrentIndex(0);
    check(value()==0.,"Load drafts leaked between units");
    knots->setText("0=-10");
    verify_transfer(document::FemConditionKind::Force,-10.,false);
    axis->setCurrentIndex(1);knots->setText("-10000=-10000; 10000=10000");
    check(std::abs(value()-*paused*180/std::numbers::pi)<1.e-8,"Drive phase reset to zero");
    sample.restart();choose(MechanismGraph::Wankel);
    std::cerr<<"Chamber plot and paint: "<<sample.elapsed()<<" ms"<<std::endl;
    check(quantity->currentText()==QObject::tr("Wankel · example")&&section->isVisible()&&
          axis->currentText()==QObject::tr("Drive angle [°]")&&output->currentText()==QObject::tr("Shaft torque")&&
          cycle->isChecked()&&motion->joint_coordinate(definition.joints[0].id)==paused,"Wankel example setup");
    const auto phase=std::fmod(1.+std::fmod(sign*(225.-base*180/std::numbers::pi)/1080.,1.),1.);
    const auto pos=QPointF(chart->plot.left()+phase*chart->plot.width(),chart->plot.center().y());
    for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
        QMouseEvent e(type,pos,chart->mapToGlobal(pos),Qt::LeftButton,
            type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(chart,&e);flush();
    }
    check(std::abs(value()-21.82384018)<1.e-6&&chart->plot.width()>100&&chart->plot.height()>50&&
        player->rect().contains(section->mapTo(player,section->rect().bottomRight())),"Wankel torque, layout or scrub");
    check(player->grab().save(QString::fromStdWString((directory/"wankel-load.png").wstring())),"Load capture failed");
    verify_transfer(document::FemConditionKind::Pressure,.1,true);
#ifdef ZIMA_ENABLE_FEM_MESHER
    auto* solve=player->findChild<QPushButton*>("solveRotor");
    check(solve&&solve->isVisible()&&solve->isEnabled()&&solve->text()==QObject::tr("Solve rotor"),"Rotor study not offered");
    const auto before=kernel::body_calculation_count.load();
    sample.restart();solve->click();flush();
    rotor_calculations=kernel::body_calculation_count.load()-before;
    std::cerr<<"Rotor solve and paint: "<<sample.elapsed()<<" ms, material calculations "<<rotor_calculations<<", "
             <<player->findChild<QLabel*>("mechanismPlayerStatus")->text().toStdString()<<std::endl;
    check(rotor_calculations<=1&&!solve->isEnabled()&&output->currentIndex()==MechanismLoadPlot::Stress&&
          value()>.1&&value()<1.&&chart->unit=="MPa","FEM pressure response unavailable");
    const auto stress=value();
    check(player->grab().save(QString::fromStdWString((directory/"wankel-fem.png").wstring())),"Rotor capture failed");
    // Keep the pose and range identical. Only the field intensity can change.
    const auto full_map=section->grab().toImage();
    const auto saved_cycle=knots->text();
    knots->setText("0=0; 90=0.1; 225=0.05; 360=0; 1080=0");
    flush();
    auto half_map=section->grab().toImage();
    int changed_pixels=0;
    for(int y=0;y<full_map.height()/2;++y)for(int x=0;x<full_map.width();++x)
        changed_pixels+=half_map.pixel(x,y)!=full_map.pixel(x,y);
    check(std::abs(value()-.5*stress)<1.e-8&&changed_pixels>500,"FEM field ignored load intensity");
    knots->setText(saved_cycle);
    output->setCurrentIndex(MechanismLoadPlot::Displacement);
    check(value()>.01&&value()<.2&&chart->unit=="µm","Peak displacement scale");
    output->setCurrentIndex(MechanismLoadPlot::Reaction);
    check(std::abs(value()-1454.92267836)<.01,"Bore reaction magnitude");
    const auto original=knots->text();
    knots->setText("0=-0.2; 1080=-0.2");
    check(std::abs(value()+2909.84536)<.02,"Reaction sign");
    output->setCurrentIndex(MechanismLoadPlot::Stress);
    check(std::abs(value()-2.*stress)<1.e-8,"Equivalent stress sign");
    knots->setText("0=0; 1080=0");
    check(value()==0.,"Residual stress under zero pressure");
    knots->setText("0=-0.1; 287=0.1; 1080=-0.1");
    check(std::ranges::min(chart->lines.front().y)==0.,"Stress graph missed a pressure sign change");
    knots->setText(original);
    check(std::abs(value()-stress)<1.e-8,"Restoring the pressure changed the response");
#endif
    output->setCurrentIndex(0);check(std::abs(value()-.1)<1.e-10,"Pressure at cursor");
    output->setCurrentIndex(1);check(std::abs(value()-1454.92267836)<1.e-6,"Force at cursor");
    output->setCurrentIndex(3);check(value()>300.&&value()<500.,"Volume at cursor");
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_GRAPH_THEME")) {
        const auto initial=ApplicationSettings::load(QDir::currentPath());
        auto palette=initial;
        for(const auto* theme:{"light","dark","light"}) {
            palette.theme=theme;
            apply_application_appearance(application,palette);flush();
            check((section->grab().toImage().pixelColor(1,1).lightness()>128)==(palette.theme=="light"),
                "Chamber section did not follow theme");
        }
        apply_application_appearance(application,initial);flush();
    }
    knots->setText("0=0; 10=0.1; 20=0");
    output->setCurrentIndex(2);check(std::abs(value()-10.91192009)<1.e-6,"Edited cycle or output sharing");
    slider->setValue(250);flush();
    choose(MechanismSamples::Rotation);
    verify_series(0,sign*1080,true,1.e-7);verify_series(1,sign*360,true,1.e-7);
    graphs->click();flush();
    check(!chart->isVisible()&&slider->value()==250,"Closing graphs changed time");
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PLAYER_VIDEO")) {
        player->findChild<QDoubleSpinBox*>("mechanismPlayerSpeed")->setValue(8.);
        player->export_video(QString::fromStdWString((directory/"gear-player.mp4").wstring()));
        check(slider->value()==250&&!motion->motor_running(),"Export moved the paused mechanism");
    }
}
stop->click();flush();
check(std::abs(*motion->joint_coordinate(definition.joints[0].id)-base)<1e-10,"Stop did not rewind");
player->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
motion->reset();flush();
check(std::abs(*motion->joint_coordinate(definition.joints[0].id))<1e-12&&
    std::abs(*motion->joint_coordinate(definition.joints[1].id))<1e-12,"Gear motor Reset drifted");
check(view->camera_state()==camera&&view->mesh().vertices.data()==vertices&&
    view->property("gpuMeshUploadCount").toULongLong()==uploads,"Motor rebuilt its source mesh or moved the camera");
window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Assembly);flush();
check(!view->rigid_motion_active(),"Gear motion remained active outside Mechanisms");
check(session.document().serialized()==native&&session.revision()==revision&&
    kernel::body_calculation_count.load()==calculations+rotor_calculations,"Gear GUI motion changed native data or calculated geometry");
if(qEnvironmentVariableIsSet("ZIMA_VERIFY_WANKEL_GEARS")) {
    mechanismMode->click();flush();
    check(window.selected_mechanism_id()==definition.id,"Mechanism reactivation failed");
    window.close_document(window.tabs_->currentIndex());flush();
    check(window.open_document_path(qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE")),"Gear reopen failed");
    flush();
    check(window.active_application_==AssemblyWorkspaceWindow::ApplicationMode::Assembly&&
        !mechanismMode->isChecked()&&window.selected_mechanism_id().empty()&&
        !window.tools_toolbar_->actions().contains(run),"Reopened Assembly retained stale mechanism mode");
    mechanismMode->click();flush();
    check(mechanismMode->isChecked()&&window.selected_mechanism_id()==definition.id&&run->isEnabled(),"Explicit mechanism reactivation failed");
}
std::cout<<"Native gear example: activation, 120 signed ratio steps, visible motion, real timer Start/Pause, Reset, camera, mesh and native-state invariants passed"<<std::endl;
return 0;
