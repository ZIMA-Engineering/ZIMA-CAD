// Run via --verify-startup against the real application menu, without opening a model.
int verify_venturi(QApplication& app,QWidget& owner) try {
    const auto require=[](bool pass,const char* why){if(!pass)throw std::runtime_error(why);};
    const auto flush=[&]{app.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);app.processEvents();};
    QTemporaryDir tmp;
    require(tmp.isValid(),"Temporary directory");
    const auto capture=qEnvironmentVariable("ZIMA_VENTURI_CAPTURE");
    auto* action=owner.findChild<QAction*>("venturiFlowAction");
    require(action&&action->isEnabled(),"CFD menu");
    owner.resize(1200,820);
    owner.show();
    flush();
    QElapsedTimer timer;
    timer.start();
    action->trigger();
    flush();
    QPointer<QDialog> dialog=owner.findChild<QDialog*>("venturiDialog");
    auto* d=dynamic_cast<VenturiDialog*>(dialog.data());
    require(d&&d->isVisible(),"Open flow");
    std::cout<<"First presentation "<<timer.elapsed()<<" ms\n";
    auto* chart=dynamic_cast<TimeSeriesChart*>(d->findChild<QWidget*>("venturiChart"));
    auto* mode=d->findChild<QComboBox*>("venturiQuantity");
    auto* medium=d->findChild<QComboBox*>("venturiFluid");
    auto* throat=d->findChild<QDoubleSpinBox*>("venturiThroat");
    auto* speed=d->findChild<QDoubleSpinBox*>("venturiSpeed");
    auto* save=d->findChild<QPushButton*>("venturiSave");
    auto* play=d->findChild<QAction*>("venturiPlayAction");
    auto* slider=d->findChild<QSlider*>("venturiTimeline");
    require(chart&&mode&&medium&&throat&&speed&&save&&play&&slider,"Flow controls");
    require(std::abs(chart->value(chart->lines.at(0))-8.)<.002,"Throat speed");
    action->trigger();
    require(owner.findChildren<QDialog*>("venturiDialog").size()==1,"Duplicate tool");
    mode->setCurrentIndex(1);
    require(std::abs(chart->value(chart->lines.at(0))+30000.)<10.,"Throat pressure");
    chart->seek(250.);
    require(chart->time==250.&&std::abs(chart->value(chart->lines[0])-chart->value(chart->lines[1]))>10.,"Probe");
    medium->setCurrentIndex(1);
    chart->seek(400.);
    require(std::abs(chart->value(chart->lines.at(0))+36.75)<.02,"Air density");
    speed->setValue(40.);
    require(!play->isEnabled()&&!save->isEnabled()&&chart->isHidden(),"Air limit");
    speed->setValue(2.);
    throat->setValue(10.);
    require(!play->isEnabled()&&!save->isEnabled()&&chart->isHidden(),"Bad throat");
    throat->setValue(100.);
    require(!chart->isHidden()&&chart->value(chart->lines[1])==0.,"Straight pipe");
    throat->setValue(50.);
    play->trigger();
    require(!play->isEnabled(),"Start playback");
    QEventLoop loop;
    QTimer::singleShot(145,&loop,&QEventLoop::quit);
    loop.exec();
    require(slider->value()>0,"Animation tick");
    slider->setValue(780);
    require(play->isEnabled()&&slider->value()==780,"Seek and pause");
    d->findChild<QAction*>("venturiStopAction")->trigger();
    require(slider->value()==0,"Stop");
    const auto file=tmp.filePath("tube.txt");
    require(d->write_profile(file),"Write profile");
    QFile input(file);
    require(input.open(QIODevice::ReadOnly),"Profile file");
    auto eq=parse_curve_equation(input.readAll());
    require(eq.has_value(),"Load profile");
    const auto spline=sketcher::equation_geometry(*eq);
    const Venturi tube(.5);
    for(int i=0;i<=1000;++i) {
        const auto p=kernel::bspline_value(spline,i/1000.);
        const auto t=16.*i/1000.;
        const auto x=50.*(t+2.-2.*std::pow(std::max(0.,1.-t),2)+2.*std::pow(std::max(0.,t-15.),2));
        require(std::abs(p.x-x)<1.e-6&&std::abs(p.y-50.*tube.radius_ratio(x/1000.))<1.e-6,"Profile mismatch");
    }
    auto* inlet=d->findChild<QDoubleSpinBox*>("venturiInlet");
    require(inlet&&d->findChild<QPushButton*>("venturiLoad"),"Load control");
    input.close();
    for(auto values:std::array<std::array<double,2>,4>{{{1.,.25},{127.543,41.151},{125.,125.},{10000.,2500.}}}) {
        inlet->setValue(values[0]); throat->setValue(values[1]);
        std::cout<<"Profile "<<values[0]<<" / "<<values[1]<<" mm\n";
        require(d->write_profile(file),"Save profile across diameter range");
        inlet->setValue(100.); throat->setValue(50.);
        require(d->read_profile(file)&&inlet->value()==values[0]&&throat->value()==values[1],"Round trip");
    }
    for(const auto& other:{wankel_equation(),profile_equation(120.,10.)}) {
        require(input.open(QIODevice::WriteOnly|QIODevice::Truncate),"Invalid profile file");
        input.write(curve_equation_text(other));
        input.close();
        require(!d->read_profile(file)&&inlet->value()==10000.&&throat->value()==2500.,"Reject unrelated or invalid profile");
    }
    d->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    require(dialog.isNull(),"Cancel flow");
    for(const auto* lang:{"cs","en","de","fr","it","pl","ru"}) {
        QSettings cfg(tmp.filePath("config.ini"),QSettings::IniFormat);
        cfg.setValue("Application/Language",lang);
        cfg.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));
        cfg.sync();
        auto settings=ApplicationSettings::load(tmp.path());
        apply_application_translations(app,settings);
        action->trigger();flush();
        dialog=owner.findChild<QDialog*>("venturiDialog");
        require(dialog&&dialog->isVisible(),"Reopen");
        require(dialog->findChild<QComboBox*>("venturiFluid")->itemText(0).startsWith(
            settings.qt_translations.value("Water"))&&settings.qt_translations.contains("Water"),"Translated fluid");
        for (const auto* theme:{"light","dark","light"}) {
            settings.theme=theme;
            apply_application_appearance(app,settings);flush();
            auto* field=dialog->findChild<QWidget*>("venturiField");
            require(field&&field->isVisible()&&field->width()>=440,"Field layout");
            require((field->palette().base().color().lightness()<128)==(settings.theme=="dark"),"Live palette");
            if(!capture.isEmpty()) require(dialog->grab().save(capture+"/"+lang+"-"+theme+".png"),"Capture");
        }
        if(!capture.isEmpty()){
            dialog->findChild<QComboBox*>("venturiQuantity")->setCurrentIndex(1);flush();
            require(dialog->grab().save(capture+"/"+lang+"-pressure.png"),"Pressure capture");
        }
        const QPointF pt(2,2);
        QMouseEvent click(QEvent::MouseButtonDblClick,pt,owner.mapToGlobal(pt),Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
        QApplication::sendEvent(&owner,&click);flush();
        require(dialog.isNull(),"Middle-button OK");
    }
    std::cout<<"Venturi GUI, flow, pressure, playback, profile, themes and localization passed\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<"Venturi verification: "<<e.what()<<std::endl;
    return 1;
}
