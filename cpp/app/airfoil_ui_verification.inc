int verify_airfoil(QApplication& app,QWidget& owner,const std::function<bool(const QString&)>& open) try {
    const auto require=[](bool pass,const char* why){if(!pass)throw std::runtime_error(why);};
    const auto flush=[&]{app.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);app.processEvents();};
    QTemporaryDir tmp;
    require(tmp.isValid(),"Temporary directory");
    const auto capture=qEnvironmentVariable("ZIMA_AIRFOIL_CAPTURE");
    auto* action=owner.findChild<QAction*>("airfoilFlowAction");
    require(action&&action->isEnabled(),"CFD menu");
    owner.resize(1280,900);
    owner.show();
    flush();
    QElapsedTimer timer;
    timer.start();
    action->trigger();
    flush();
    QPointer<QDialog> dialog=owner.findChild<QDialog*>("airfoilDialog");
    auto* d=dynamic_cast<AirfoilDialog*>(dialog.data());
    require(d&&d->isVisible(),"Open flow");
    std::cout<<"First presentation "<<timer.elapsed()<<" ms"<<std::endl;
    auto* chart=dynamic_cast<TimeSeriesChart*>(d->findChild<QWidget*>("airfoilChart"));
    auto* mode=d->findChild<QComboBox*>("airfoilField");
    auto* angle=d->findChild<QDoubleSpinBox*>("airfoilAngle");
    auto* speed=d->findChild<QDoubleSpinBox*>("airfoilSpeed");
    auto* play=d->findChild<QAction*>("airfoilPlayAction");
    auto* slider=d->findChild<QSlider*>("airfoilTimeline");
    require(chart&&mode&&angle&&speed&&play&&slider,"Flow controls");
    const auto pressure=[&]{return chart->value(chart->lines.at(0));};
    const auto top=pressure();
    const auto bottom=chart->value(chart->lines.at(1));
    require(top<bottom,"Lift direction");
    auto* altitude=d->findChild<QDoubleSpinBox*>("airAltitude");
    altitude->setValue(11000.);
    require(std::abs(pressure()/top-.363918/1.225)<2.e-6,"Atmospheric pressure scaling");
    altitude->setValue(0.);
    mode->setCurrentIndex(3);
    require(chart->unit=="°C"&&std::abs(pressure()-(15.+top/(1.225*3.5*flow::Air::R)))<1.e-7,
            "Static temperature follows local kinetic energy");
    mode->setCurrentIndex(0);
    action->trigger();
    require(owner.findChildren<QDialog*>("airfoilDialog").size()==1,"Duplicate tool");
    timer.restart();
    angle->setValue(-5.);flush();
    std::cout<<"Change direction "<<timer.elapsed()<<" ms"<<std::endl;
    require(std::abs(pressure()-bottom)<1.e-5,"Reverse wind");
    angle->setValue(0.);
    require(std::abs(pressure()-chart->value(chart->lines.at(1)))<1.e-5,"Symmetry");
    angle->setValue(5.);
    timer.restart();
    speed->setValue(10.);flush();
    std::cout<<"Change speed "<<timer.elapsed()<<" ms"<<std::endl;
    require(std::abs(pressure()-.25*top)<1.e-5,"Pressure scaling");
    mode->setCurrentIndex(1);
    require(pressure()>10.&&chart->unit=="m/s","Surface speed");
    speed->setValue(100.);
    require(!play->isEnabled()&&chart->isHidden()&&!d->write_loads(tmp.filePath("invalid.csv")),"Air limit");
    speed->setValue(20.);
    chart->seek(60.);
    require(chart->time==60.&&play->isEnabled(),"Probe");
    play->trigger();
    QEventLoop loop;
    QTimer::singleShot(145,&loop,&QEventLoop::quit);
    loop.exec();
    require(slider->value()>0,"Playback");
    slider->setValue(780);
    require(play->isEnabled()&&slider->value()==780,"Seek and pause");
    d->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    require(dialog.isNull(),"Cancel flow");

    const auto wing_file=[&](sketcher::Sketch sk,const QString& name,std::optional<document::FemElementOrder> order={},double half_span=250.) {
        auto part=document::PartDocument::create_default();
        part.physical_parameters["YOUNG_MODULUS"]="72.5";
        part.physical_parameter_units["YOUNG_MODULUS"]="GPa";
        part.physical_parameters["POISSON_RATIO"]="0.32";
        document::BodyHistoryGraph graph;
        const auto stock=graph.create_body("Wing");
        auto feature=document::PartDocument::create_extrusion_container(sk.id);
        feature.name="Wing";
        feature.extrusion.extent_mode=document::ProfileExtentMode::Symmetric;
        feature.extrusion.length_forward=half_span;
        if(half_span==4000.) {
            part.physical_parameters["THERMAL_EXPANSION_COEFFICIENT"]="0.000023";
            part.physical_parameter_units["THERMAL_EXPANSION_COEFFICIENT"]="1/K";
            part.physical_parameters["THERM_EXPANSION_REF_TEMPERATURE"]="20";
            part.physical_parameter_units["THERM_EXPANSION_REF_TEMPERATURE"]="C";
        }
        sk.owner_container_id=feature.id;
        graph.insert({document::PartHistoryKind::Feature,feature.id});
        part.sketches.push_back(sk);
        part.history.push_back(feature);
        part.set_body_history(graph);
        part.resolve_constructions();
        auto section=document::create_section();
        section.placement.rotation_x=-90.;
        section.placement.absolute_rotation_x=-90.;
        document::reframe_section(section);
        (void)section.sketch.add_segment(-100.,0.,1100.,0.);
        part.sections.push_back(section);
        auto calculated=kernel::OcctKernel{}.evaluate_history(part.kernel_operations());
        require(!calculated.empty()&&calculated.back().calculation_errors.empty(),"Wing extrusion");
        if(order) {
            const auto& surface=calculated.back().body_outputs.at(stock).get().mesh;
            const auto root=std::ranges::min(surface.vertices,{},&kernel::Vec3::z).z;
            document::FemCondition clamp;
            clamp.id="wing-clamp";clamp.name="Root";
            clamp.region=document::FemRegionKind::Surface;
            clamp.placement.reference_valid=true;
            for(std::size_t i=0;i<surface.triangle_references.size();++i) {
                const auto on_root=[&](unsigned j) {return std::abs(surface.vertices[surface.triangles[3*i+j]].z-root)<1.e-7;};
                if(!on_root(0)||!on_root(1)||!on_root(2))continue;
                const auto& face=surface.triangle_references[i];
                clamp.references={{face.owner_id,face.semantic_key,face.instance_path}};
                break;
            }
            require(!clamp.references.empty(),"Wing root");
            document::BodyHistory study;
            study.scope.id="wing-fem";study.name="Wing FEM";
            auto& def=study.fem.emplace();
            def.source_id=stock;def.conditions={clamp};
            def.mesh.maximum_size_mm=55.;def.mesh.minimum_size_mm=1.;
            def.mesh.order=*order;
            (void)graph.create_fem(study);
            graph.activate({});
            part.set_body_history(graph);
            calculated=kernel::OcctKernel{}.evaluate_history(part.kernel_operations());
        }
        const auto file=tmp.filePath(name+".prtz");
        part.save(std::filesystem::u8path(file.toStdString()),calculated);
        if(!capture.isEmpty())QFile::copy(file,capture+"/"+name+".prtz");
        return file;
    };
    auto sk=sketcher::Sketch::create_default();
    sketcher::set_equation(sk,{},flow::naca0012());
    sk.name="NACA 0012";
    require(open(wing_file(sk,"NACA-0012")),"Open wing");flush();
    if(!capture.isEmpty()) {
        QFile txt(capture+"/NACA-0012.txt");
        require(txt.open(QIODevice::WriteOnly|QIODevice::Truncate),"Write equation");
        txt.write(curve_equation_text(flow::naca0012()));
    }
    auto* button=owner.findChild<QToolButton*>("cfdModeButton");
    require(button&&button->isVisible()&&button->isEnabled(),"CFD mode");
    button->click();flush();
    require(button->isChecked(),"Switch to CFD");
    for(const auto* lang:{"en","de","fr","it","pl","ru","cs"}) {
        QSettings cfg(tmp.filePath("config.ini"),QSettings::IniFormat);
        cfg.setValue("Application/Language",lang);
        cfg.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));
        cfg.sync();
        auto settings=ApplicationSettings::load(tmp.path());
        apply_application_translations(app,settings);
        action->trigger();flush();
        dialog=owner.findChild<QDialog*>("airfoilDialog");
        require(dialog&&dialog->isVisible(),"Reopen");
        auto* source=dialog->findChild<QComboBox*>("airfoilSource");
        require(source&&source->count()>=2,"Native profile");
        require(source->itemText(0)==settings.qt_translations.value("NACA 0012 – example sketch"),"Translated example");
        source->setCurrentIndex(1);
        chart=dynamic_cast<TimeSeriesChart*>(dialog->findChild<QWidget*>("airfoilChart"));
        require(chart&&!chart->isHidden()&&std::abs(pressure()-top)<1.e-5,"Saved sketch");
        require(source->count()==3,"Missing body section");
        timer.restart();
        source->setCurrentIndex(2);flush();
        require(!chart->isHidden()&&std::abs(pressure()-top)<.02,"Saved wing section");
        std::cout<<lang<<" section "<<timer.elapsed()<<" ms, pressure difference "<<pressure()-top<<" Pa"<<std::endl;
        for (const auto* theme:{"light","dark"}) {
            settings.theme=theme;
            apply_application_appearance(app,settings);flush();
            auto* field=dialog->findChild<QWidget*>("airfoilView");
            require(field&&field->isVisible()&&field->width()>=440,"Field layout");
            require((field->palette().base().color().lightness()<128)==(settings.theme=="dark"),"Live palette");
            if(!capture.isEmpty()) require(dialog->grab().save(capture+"/"+lang+"-"+theme+".png"),"Capture");
        }
        auto* field=dialog->findChild<QComboBox*>("airfoilField");
        field->setCurrentIndex(2);flush();
        require(field->currentText()==settings.qt_translations.value("Skin pressure"),"Pressure mode translation");
        const auto csv=tmp.filePath("panel.csv");
        require(dynamic_cast<AirfoilDialog*>(dialog.data())->write_loads(csv),"Write loads");
        QFile loads(csv);
        require(loads.open(QIODevice::ReadOnly),"Read loads");
        const auto lines=loads.readAll().trimmed().split('\n');
        require(lines.size()==193&&lines.front().contains("delta_p_MPa"),"Load headers");
        double fy=0.,mz=0.;
        for(int i=1;i<=192;++i) {
            const auto v=lines[i].split(',');
            require(v.size()==14&&v.at(1)==(i<=96?"upper":"lower"),"Surface identity");
            require(std::abs(v[9].toDouble()-1.e6*v[10].toDouble())<1.e-9,"Pressure units");
            fy+=v[12].toDouble();mz+=v[13].toDouble();
        }
        require(std::abs(fy-146.485)<.01&&std::abs(mz-38.402)<.01,"Load equilibrium");
        if(!capture.isEmpty()) {
            if(QString(lang)=="cs")QFile::copy(csv,capture+"/NACA-0012.csv");
            require(dialog->grab().save(capture+"/"+lang+"-skin.png"),"Skin capture");
            field->setCurrentIndex(1);flush();
            require(dialog->grab().save(capture+"/"+lang+"-speed.png"),"Speed capture");
            field->setCurrentIndex(3);flush();
            require(dialog->grab().save(capture+"/"+lang+"-air.png"),"Temperature capture");
            field->setCurrentIndex(1);
        }
        auto* transfer=dialog->findChild<QPushButton*>("airfoilFem");
        auto* solve=dialog->findChild<QPushButton*>("airfoilSolve");
        auto* vtu=dialog->findChild<QPushButton*>("airfoilVtu");
        auto* span=dialog->findChild<QDoubleSpinBox*>("airfoilSpan");
        auto* young=dialog->findChild<QDoubleSpinBox*>("airfoilYoung");
        auto* nu=dialog->findChild<QDoubleSpinBox*>("airfoilPoisson");
        auto* grid=dialog->findChild<QComboBox*>("airfoilResolution");
        auto* balance=dialog->findChild<QLabel*>("airfoilBalance");
        auto* assumptions=dialog->findChild<QLabel*>("airfoilAssumptions");
        auto* graph=dynamic_cast<TimeSeriesChart*>(dialog->findChild<QWidget*>("airfoilDeflection"));
        require(transfer&&solve&&vtu&&span&&young&&nu&&grid&&balance&&assumptions&&graph,"FEM controls");
        transfer->click();flush();
        require(solve->isVisible()&&solve->isEnabled()&&!vtu->isEnabled()&&field->currentIndex()==2,"Pressure transfer");
        require(young->value()==72500.&&nu->value()==.32&&span->value()==500.,"Part elasticity and span");
        require(assumptions->text().contains(settings.qt_translations.value("Part material"))&&
            solve->text()==settings.qt_translations.value("Solve FEM"),"FEM localization");
        if(QString(lang)=="cs") {
            QTimer::singleShot(20,solve,&QPushButton::click);
            solve->click();flush();
            require(solve->isEnabled()&&!vtu->isEnabled()&&graph->isHidden(),"Cancel FEM solve");
        }
        timer.restart();
        solve->click();flush();
        std::cout<<lang<<" FEM "<<timer.elapsed()<<" ms, "<<balance->text().toStdString()<<std::endl;
        require(vtu->isEnabled()&&!solve->isEnabled()&&graph->isVisible()&&chart->isHidden(),"Solve wing FEM");
        require(graph->lines.size()==2&&graph->lines[0].y.size()==17&&graph->duration==500.&&
            graph->value(graph->lines[0])>0.&&graph->lines[0].name==settings.qt_translations.value("Leading edge – Y displacement"),
            "Span graph and translation");
        graph->seek(0.);
        require(graph->value(graph->lines[0])==0.&&graph->value(graph->lines[1])==0.,"Fixed root");
        graph->seek(500.);
        for(const auto* theme:{"light","dark"}) {
            settings.theme=theme;
            apply_application_appearance(app,settings);flush();
            if(!capture.isEmpty()) require(dialog->grab().save(capture+"/"+lang+"-fem-"+theme+".png"),"FEM capture");
        }
        auto* active=dynamic_cast<AirfoilDialog*>(dialog.data());
        if(QString(lang)=="cs") {
            const auto vtu_path=capture.isEmpty()?tmp.filePath("wing.vtu"):capture+"/NACA-0012.vtu";
            require(active->write_vtu(vtu_path)&&QFileInfo(vtu_path).size()>10000,"VTU output");
        }
        transfer->click();flush();
        require(chart->isVisible()&&graph->isHidden(),"Return to CFD plot");
        field->setCurrentIndex(0);
        transfer->click();flush();
        require(graph->isVisible()&&vtu->isEnabled()&&!solve->isEnabled(),"Display change keeps FEM");
        switch(lang[0]) {
        case 'c':source->setCurrentIndex(0);break;
        case 'e':dialog->findChild<QDoubleSpinBox*>("airfoilSpeed")->setValue(12.);break;
        case 'd':dialog->findChild<QDoubleSpinBox*>("airfoilAngle")->setValue(-5.);break;
        case 'f':span->setValue(420.);break;
        case 'i':young->setValue(69000.);break;
        case 'p':nu->setValue(.27);break;
        case 'r':grid->setCurrentIndex(1);break;
        }
        require(graph->isHidden()&&solve->isEnabled()&&!vtu->isEnabled()&&!active->write_vtu(tmp.filePath("stale.vtu")),
            "Changed input left stale FEM results");
        const QPointF pt(2,2);
        QMouseEvent click(QEvent::MouseButtonDblClick,pt,owner.mapToGlobal(pt),Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
        QApplication::sendEvent(&owner,&click);flush();
        require(dialog.isNull(),"Middle-button OK");
    }
    owner.findChild<QToolButton*>("modelingModeButton")->click();flush();
    require(owner.findChild<QAction*>("sketchAction")->isEnabled()&&
            owner.findChild<QAction*>("extrusionAction")->isEnabled(),"Restore Part commands");
    require(open(wing_file(sk,"NACA-0012-8m",{},4000.)),"Open 8 m wing");flush();
    button->click();flush();
    auto* wing_action=owner.findChild<QAction*>("finiteWingAction");
    require(wing_action&&wing_action->isEnabled(),"3D study command");
    for(const auto* lang:{"en","de","fr","it","pl","ru","cs"}) {
        QSettings cfg(tmp.filePath("config.ini"),QSettings::IniFormat);
        cfg.setValue("Application/Language",lang);cfg.sync();
        auto settings=ApplicationSettings::load(tmp.path());
        apply_application_translations(app,settings);
        timer.restart();wing_action->trigger();flush();
        dialog=owner.findChild<QDialog*>("finiteWingDialog");
        auto* wing=dynamic_cast<FiniteWingDialog*>(dialog.data());
        require(wing&&wing->isVisible(),"Open 3D study");
        auto* plan=wing->findChild<QComboBox*>("wingPlan");
        require(plan->currentText()==settings.qt_translations.value("Rectangular wing"),"Planform localization");
        auto* source=wing->findChild<QComboBox*>("airfoilSource");
        auto* plot=dynamic_cast<TimeSeriesChart*>(wing->findChild<QWidget*>("wingChart"));
        auto* view=wing->findChild<QWidget*>("wingView");
        auto* expansion=wing->findChild<QLabel*>("wingExpansion");
        auto* height=wing->findChild<QDoubleSpinBox*>("airAltitude");
        auto* ambient=wing->findChild<QDoubleSpinBox*>("airTemperature");
        auto* air=wing->findChild<QComboBox*>("airMode");
        auto* material=wing->findChild<QDoubleSpinBox*>("wingBodyTemperature");
        auto* angle3=wing->findChild<QDoubleSpinBox*>("wingAngle");
        auto* speed3=wing->findChild<QDoubleSpinBox*>("wingSpeed");
        source->setCurrentIndex(0);
        require(source->count()==3&&plot&&plot->isVisible()&&!expansion->isVisible(),"3D profile choices");
        source->setCurrentIndex(1);flush();
        const double centre=plot->lines.at(0).y.front();
        require(std::abs(centre-126.27)<.02&&plot->duration==4000.&&expansion->isVisible(),"8 m root load and material");
        std::cout<<lang<<" 3D opening + sketch "<<timer.elapsed()<<" ms, "<<centre<<" N/m"<<std::endl;
        material->setValue(-30.);flush();
        require(expansion->text().contains(wing->locale().toString(-9.2,'g',5)),"Free expansion");
        if(!capture.isEmpty())require(wing->grab().save(capture+"/"+lang+"-wing.png"),"Wing capture");
        auto* display=wing->findChild<QComboBox*>("wingField");
        const auto lift_image=view->grab().toImage();
        display->setCurrentIndex(1);flush();
        require(view->grab().toImage()!=lift_image&&plot->lines[0].y.front()==centre,"Section pressure");
        if(!capture.isEmpty())require(wing->grab().save(capture+"/"+lang+"-wing-pressure.png"),"Wing pressure");
        display->setCurrentIndex(2);flush();
        require(display->currentText()==settings.qt_translations.value("Air temperature")&&
                wing->findChild<QLabel*>("wingNote")->text().contains(settings.qt_translations.value(
                    "Section estimate at the effective angle of attack.")),"3D air localization");
        if(!capture.isEmpty())require(wing->grab().save(capture+"/"+lang+"-wing-air.png"),"Wing air");
        display->setCurrentIndex(0);
        source->setCurrentIndex(2);flush();
        require(std::abs(plot->lines.at(0).y.front()-centre)<.02,"3D section vs sketch");
        plot->seek(4000.);
        require(std::abs(plot->value(plot->lines[0]))<1.e-7,"3D tip load");
        if(QString(lang)!="cs"){wing->reject();flush();require(!dialog,"3D Cancel");continue;}
        source->setCurrentIndex(1);
        plot->seek(1000.);
        const auto csv=capture.isEmpty()?tmp.filePath("span.csv"):capture+"/NACA-0012-8m.csv";
        require(wing->write_csv(csv),"Span CSV");
        QFile loads(csv);require(loads.open(QIODevice::ReadOnly),"Read span loads");
        auto rows=loads.readAll().trimmed().split('\n');
        const auto row=rows.at(129).split(',');
        require(rows.size()==258&&row.size()==16&&std::abs(row[2].toDouble()-centre)<1.e-8&&
                std::abs(row[14].toDouble()-892.5996)<.002&&std::abs(row[15].toDouble()-17.15448)<.001,"Span integration");
        plan->setCurrentIndex(1);
        require(std::abs(plot->lines.at(0).y.front()-centre)>1.,"Elliptic load");
        if(!capture.isEmpty())require(wing->grab().save(capture+"/cs-elliptic.png"),"Elliptic capture");
        const auto before=view->grab().toImage();
        const auto mouse=[&](QEvent::Type type,QPointF p,Qt::MouseButton b) {
            QMouseEvent ev(type,p,view->mapToGlobal(p),b,Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(view,&ev);flush();
        };
        mouse(QEvent::MouseButtonPress,{100,100},Qt::LeftButton);
        timer.restart();
        mouse(QEvent::MouseMove,{145,135},Qt::NoButton);
        std::cout<<"3D rotation "<<timer.elapsed()<<" ms"<<std::endl;
        require(before!=view->grab().toImage(),"3D drag");
        mouse(QEvent::MouseButtonDblClick,{120,135},Qt::LeftButton);
        require(before==view->grab().toImage(),"Reset 3D camera");
        plan->setCurrentIndex(0);
        angle3->setValue(-5.);
        require(std::abs(plot->lines.at(0).y.front()+centre)<1.e-7,"Reverse incidence");
        angle3->setValue(0.);
        require(std::abs(plot->lines.at(0).y.front())<1.e-7,"3D symmetric zero");
        angle3->setValue(5.);
        height->setValue(11000.);
        require(ambient->value()==-56.5&&!ambient->isEnabled()&&material->value()==-30.,"Air vs body");
        speed3->setValue(95.);
        require(plot->isHidden()&&!wing->write_csv(tmp.filePath("invalid3.csv")),"High Mach");
        speed3->setValue(20.);
        air->setCurrentIndex(1);ambient->setValue(-10.);
        require(!height->isEnabled()&&std::abs(plot->lines[0].y.front()/centre-288.15/263.15)<1.e-8,"Manual air");
        wing->findChild<QDoubleSpinBox*>("wingSpan")->setValue(6000.);
        require(plot->duration==3000.,"Span edit");
        const QPointF pt(2,2);
        QMouseEvent click(QEvent::MouseButtonDblClick,pt,owner.mapToGlobal(pt),Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
        QApplication::sendEvent(&owner,&click);flush();
        require(!dialog,"3D middle button");
    }
    owner.findChild<QToolButton*>("modelingModeButton")->click();flush();
    // Keep the 0012 vertical thickness and shift both sides by the
    // same parabolic mean line. Only camber changes in this comparison.
    auto equation=flow::naca0012();
    equation.parameters+="\ncamber = 0.02";
    equation.y+="+4*camber*chord*t*t*(1-t*t)";
    auto curved=sketcher::Sketch::create_default();
    sketcher::set_equation(curved,{},equation);
    curved.name="Parabolic camber 2%";
    const auto section_profile=flow::sketch_airfoil(curved,1.);
    const auto& middle=section_profile.stations.at(48);
    require(std::abs(.5*(middle.upper+middle.lower)-.02)<1.e-7,"Camber at midchord");
    require(open(wing_file(curved,"Wing-camber-2pct")),"Open cambered wing");flush();
    QSettings cfg(tmp.filePath("config.ini"),QSettings::IniFormat);
    cfg.setValue("Application/Language","cs");cfg.sync();
    apply_application_translations(app,ApplicationSettings::load(tmp.path()));
    button->click();flush();action->trigger();flush();
    dialog=owner.findChild<QDialog*>("airfoilDialog");
    require(dialog,"Cambered wing study");
    auto* profile=dialog->findChild<QComboBox*>("airfoilSource");
    require(profile&&profile->count()==3,"Cambered section missing");
    profile->setCurrentIndex(2);
    dialog->findChild<QDoubleSpinBox*>("airfoilAngle")->setValue(0.);
    dialog->findChild<QPushButton*>("airfoilFem")->click();
    dialog->findChild<QPushButton*>("airfoilSolve")->click();flush();
    auto* edge=dynamic_cast<TimeSeriesChart*>(dialog->findChild<QWidget*>("airfoilDeflection"));
    require(edge&&edge->isVisible()&&edge->value(edge->lines[0])>0.,"Camber produced no deflection");
    std::cout<<"Cambered wing at zero: "<<dialog->findChild<QLabel*>("airfoilSummary")->text().toStdString()
        <<"  "<<dialog->findChild<QLabel*>("airfoilBalance")->text().toStdString()<<std::endl;
    if(!capture.isEmpty()) {
        const auto path=capture+"/Wing-camber-2pct";
        auto* active=dynamic_cast<AirfoilDialog*>(dialog.data());
        require(dialog->grab().save(path+".png")&&active->write_vtu(path+".vtu")&&active->write_loads(path+".csv"),"Cambered output");
        QFile txt(path+".txt");
        require(txt.open(QIODevice::WriteOnly|QIODevice::Truncate),"Cambered equation");
        txt.write(curve_equation_text(equation));
    }
    dialog->reject();flush();
    owner.findChild<QToolButton*>("modelingModeButton")->click();flush();
    require(open(wing_file(curved,"Wing-camber-2pct-8m",{},4000.)),"Open 8 m cambered sketch");flush();
    button->click();flush();wing_action->trigger();flush();
    dialog=owner.findChild<QDialog*>("finiteWingDialog");
    require(dialog,"Cambered wing 3D");
    dialog->findChild<QDoubleSpinBox*>("wingAngle")->setValue(0.);
    auto* custom=dialog->findChild<QComboBox*>("airfoilSource");
    custom->setCurrentIndex(1);
    auto* distribution=dynamic_cast<TimeSeriesChart*>(dialog->findChild<QWidget*>("wingChart"));
    const auto at_root=distribution->lines.at(0).y.front();
    require(at_root>40.&&at_root<80.,"Cambered profile at zero incidence");
    custom->setCurrentIndex(2);flush();
    std::cout<<"Cambered source count "<<custom->count()<<", root from sketch "<<at_root
        <<" N/m, from cut "<<distribution->lines.at(0).y.front()<<" N/m, visible "<<distribution->isVisible()
        <<", "<<dialog->findChild<QLabel*>("wingSummary")->text().toStdString()<<std::endl;
    require(distribution->isVisible()&&std::abs(distribution->lines.at(0).y.front()-at_root)<.03,
            "3D cambered sketch vs section");
    std::cout<<"Cambered wing 3D at zero: "<<dialog->findChild<QLabel*>("wingSummary")->text().toStdString()<<std::endl;
    if(!capture.isEmpty()) {
        const auto path=capture+"/Wing-camber-2pct-8m";
        dialog->findChild<QComboBox*>("wingField")->setCurrentIndex(1);flush();
        require(dialog->grab().save(path+".png")&&dynamic_cast<FiniteWingDialog*>(dialog.data())->write_csv(path+".csv"),
                "Custom cambered section");
    }
    dialog->reject();flush();
    owner.findChild<QToolButton*>("modelingModeButton")->click();flush();
    if(auto* generate=owner.findChild<QAction*>("femGenerateMeshAction")) {
        auto* attach=owner.findChild<QAction*>("femAirfoilAction");
        auto* clear=owner.findChild<QAction*>("femClearAirfoilAction");
        auto* solve=owner.findChild<QAction*>("femLinearStaticsAction");
        auto* result=owner.findChild<QAction*>("femShowDeformationAction");
        const auto mesh_wing=[&](const QString& name,document::FemElementOrder order) {
            require(open(wing_file(sk,name,order)),"Open FEM wing");flush();
            if(!generate->isEnabled()) {
                auto* tree=owner.findChild<QTreeWidget*>("documentTree");
                QTreeWidgetItem* item{};
                for(QTreeWidgetItemIterator it(tree);*it&&!item;++it)
                    if((*it)->data(0,Qt::UserRole+3)=="part-body"&&(*it)->data(0,Qt::UserRole)=="wing-fem")item=*it;
                require(item,"Wing FEM row");
                for(auto* p=item->parent();p;p=p->parent())tree->expandItem(p);
                tree->scrollToItem(item);
                QTimer::singleShot(0,&owner,[&owner] {
                    auto* menu=owner.findChild<QMenu*>("partActivationMenu");
                    if(!menu)return;
                    auto* cmd=menu->findChild<QAction*>("activateBodyAction");
                    if(!cmd||!cmd->isEnabled()){menu->close();return;}
                    menu->setActiveAction(cmd);
                    QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                    QApplication::sendEvent(menu,&enter);
                });
                tree->customContextMenuRequested(tree->visualItemRect(item).center());flush();
            }
            require(generate->isEnabled()&&attach&&clear&&solve&&result&&!attach->isEnabled(),"Mesh required first");
            timer.restart();generate->trigger();flush();
            std::cout<<"Wing mesh "<<timer.elapsed()<<" ms"<<std::endl;
            require(attach->isEnabled()&&!clear->isVisible(),"Generated mesh target");
        };
        mesh_wing("NACA-0012-FEM",document::FemElementOrder::Linear);
        if(!capture.isEmpty())owner.grab().save(capture+"/generated.png");
        for(const auto* lang:{"en","de","fr","it","pl","ru","cs"}) {
            cfg.setValue("Application/Language",lang);cfg.sync();
            const auto settings=ApplicationSettings::load(tmp.path());
            apply_application_translations(app,settings);
            attach->trigger();flush();
            dialog=owner.findChild<QDialog*>("airfoilDialog");
            require(dialog&&dialog->findChild<QCheckBox*>("airfoilExistingMesh")->isChecked(),"Study mesh choice");
            require(dialog->findChild<QCheckBox*>("airfoilExistingMesh")->text()==
                settings.qt_translations.value("Use existing FEM mesh – %1").arg("Wing FEM"),"Translated existing mesh");
            require(dialog->findChild<QLabel*>("airfoilBalance")->text()==settings.qt_translations.value(
                "Pressure stays on this mesh until removed or remeshed. It is not saved in the Part."),"Translated transient pressure");
            if(QString(lang)!="cs"){dialog->reject();flush();}
        }
        auto* src=dialog->findChild<QComboBox*>("airfoilSource");
        require(src->currentIndex()==2,"Select wing section");
        src->setCurrentIndex(0);
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        require(dialog&&!clear->isVisible(),"Reject example on real mesh");
        src->setCurrentIndex(2);flush();
        require(dialog->findChild<QLabel*>("propertiesSubmitError")->isHidden(),"Stale profile error");
        if(!capture.isEmpty())require(dialog->grab().save(capture+"/mesh-cs.png"),"Mesh capture");
        timer.restart();
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        std::cout<<"Transfer through section and solve "<<timer.elapsed()<<" ms"<<std::endl;

        require(!dialog&&clear->isVisible()&&solve->text().contains("CFD")&&result->isChecked(),"Solve generated mesh");
        if(!capture.isEmpty())require(owner.grab().save(capture+"/deformation-cs.png"),"Deformation capture");
        attach->trigger();flush();
        dialog=owner.findChild<QDialog*>("airfoilDialog");
        require(dialog,"Reopen transfer");
        dialog->reject();flush();
        require(clear->isVisible()&&result->isChecked(),"Cancel keeps load and solution");
        button->click();flush();action->trigger();flush();
        dialog=owner.findChild<QDialog*>("airfoilDialog");
        require(dialog,"Open CFD on generated mesh");
        dialog->findChild<QPushButton*>("airfoilFem")->click();
        dialog->findChild<QCheckBox*>("airfoilExistingMesh")->click();
        dialog->findChild<QComboBox*>("airfoilSource")->setCurrentIndex(1);
        dialog->findChild<QDoubleSpinBox*>("airfoilAngle")->setValue(-5.);
        dialog->findChild<QComboBox*>("airMode")->setCurrentIndex(1);
        dialog->findChild<QDoubleSpinBox*>("airTemperature")->setValue(-15.);
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        require(!dialog&&result->isChecked()&&clear->isVisible()&&solve->toolTip().contains("-5"),"Replace from CFD sketch");
        attach->trigger();flush();
        dialog=owner.findChild<QDialog*>("airfoilDialog");
        require(dialog&&dialog->findChild<QDoubleSpinBox*>("airfoilAngle")->value()==-5.&&
                dialog->findChild<QComboBox*>("airMode")->currentIndex()==1&&
                dialog->findChild<QDoubleSpinBox*>("airTemperature")->value()==-15.&&
                dialog->findChild<QComboBox*>("airfoilSource")->currentIndex()==1,"Reopen actual load");
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        require(!dialog&&result->isChecked(),"Reapply existing pressure");
        clear->trigger();flush();
        require(!clear->isVisible()&&!result->isEnabled()&&attach->isEnabled()&&!solve->text().contains("CFD"),"Remove and retain mesh");

        mesh_wing("NACA-0012-T10",document::FemElementOrder::Quadratic);
        attach->trigger();flush();
        dialog=owner.findChild<QDialog*>("airfoilDialog");
        require(dialog,"Quadratic target");
        timer.restart();
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        std::cout<<"Quadratic transfer and solve "<<timer.elapsed()<<" ms"<<std::endl;
        require(!dialog&&result->isChecked()&&clear->isVisible(),"Solve T10 wing");
        if(!capture.isEmpty())require(owner.grab().save(capture+"/quadratic.png"),"T10 capture");
    }
    auto assembly=assembly::AssemblyDocument::create_default();
    sk.owner_container_id.clear();
    assembly.insert_sketch(sk);
    auto open_profile=sketcher::Sketch::create_default();
    (void)open_profile.add_segment(0.,0.,100.,0.);
    assembly.insert_sketch(open_profile);
    const auto top_file=tmp.filePath("Layout.asmz");
    assembly.save(std::filesystem::u8path(top_file.toStdString()));
    require(open(top_file),"Open layout");flush();
    button->click();flush();
    require(button->isChecked(),"Assembly CFD");
    action->trigger();flush();
    dialog=owner.findChild<QDialog*>("airfoilDialog");
    require(dialog,"Assembly study");
    auto* layout=dialog->findChild<QComboBox*>("airfoilSource");
    chart=dynamic_cast<TimeSeriesChart*>(dialog->findChild<QWidget*>("airfoilChart"));
    require(layout&&layout->count()==3&&chart,"Layout sketches");
    layout->setCurrentIndex(2);
    require(chart->isHidden()&&!dialog->findChild<QPushButton*>("airfoilExport")->isEnabled(),"Invalid open profile");
    layout->setCurrentIndex(1);
    require(!chart->isHidden()&&std::abs(pressure()-top)<1.e-5,"Assembly profile");
    dialog->reject();flush();
    std::cout<<"Airfoil GUI, saved wing, assembly, pressure, playback, themes and localization passed\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<"Airfoil verification: "<<e.what()<<std::endl;
    return 1;
}
