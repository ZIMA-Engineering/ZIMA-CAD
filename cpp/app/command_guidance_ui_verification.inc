static int verify_command_guidance_ui(QApplication& application,const std::filesystem::path& directory) {
    using namespace zima;
    try {
        const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        std::filesystem::create_directories(directory);
        const auto inherited=app::ApplicationSettings::load(QDir::currentPath());
        QTemporaryDir settings_directory;check(settings_directory.isValid(),"Cannot isolate guidance settings");
        const auto config_path=settings_directory.filePath("config.ini");
        {
            QSettings config(config_path,QSettings::IniFormat);
            config.setValue("Application/Language","cs");config.setValue("Application/Theme","light");config.setValue("Application/Vladimir","YES");
            // The local fixture overlays the developer's application preferences.
            config.setValue("Application/CadRain","NO");
            config.setValue("Application/CadRainMinutes",0); // invalid input falls back to five minutes
            config.setValue("Browser/OpenOnStartup",false);config.setValue("Updates/CheckAtStartup",false);
            for(auto it=inherited.resolved_paths.cbegin();it!=inherited.resolved_paths.cend();++it)config.setValue("Paths/"+it.key(),it.value());
            config.setValue("Paths/WorkingDirectory",QString::fromStdString(document::path_to_utf8(directory)));config.sync();
        }
        auto part=document::PartDocument::create_default();auto feature=test::rectangular_feature(part,{40,30,10});
        part.history={feature};document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Guidance fixture"));
        graph.insert({document::PartHistoryKind::Feature,feature.id});part.set_body_history(graph);part.resolve_constructions();
        part.relations="d42 = 1\nlabel = d42 & model.mass\nmass = model.mass\n";
        kernel::OcctKernel kernel;const auto cache=kernel.evaluate_history(part.kernel_operations());
        const auto source=directory/"guidance.prtz";part.save(source,cache);
        app::AssemblyWorkspaceWindow window(QString::fromStdString(document::path_to_utf8(directory)),settings_directory.path());window.resize(1200,900);window.show();
        auto* guidance=dynamic_cast<app::CommandGuidance*>(window.findChild<QWidget*>("vladimirGuidanceOverlay"));
        const auto check_empty_guidance=[&] {
            flush();check(guidance&&guidance->isVisible(),"Empty-workspace guidance is missing");
            const auto position=guidance->mapTo(window.centralWidget(),QPoint{});
            check(position.x()>=0&&position.x()<=24&&position.y()>=0&&position.y()<=24,
                "Empty-workspace guidance is not anchored at the upper-left canvas corner");
            check(guidance->message()==QObject::tr("Set your working directory. Then choose New File, Open File or File Manager."),
                "Empty-workspace guidance does not explain the working directory, New/Open and File Manager");
        };
        for(const auto size:{QSize(800,600),QSize(2400,1300),QSize(1200,900)}) {
            window.resize(size);check_empty_guidance();
        }
        for(const auto* theme:{"light","dark","light"}) {
            auto settings=app::ApplicationSettings::load(settings_directory.path());settings.theme=theme;
            app::apply_application_appearance(application,settings);check_empty_guidance();
            check(window.grab().save(QString::fromStdString(document::path_to_utf8(directory/(std::string("guidance-empty-")+theme+".png")))),"Cannot capture empty-workspace guidance");
        }
        for(const auto* language:{"cs","en","de","fr","ru","pl","it"}) {
            {QSettings config(config_path,QSettings::IniFormat);config.setValue("Application/Language",language);config.sync();}
            const auto settings=app::ApplicationSettings::load(settings_directory.path());
            app::apply_application_translations(application,settings);
            dynamic_cast<app::CommandStatusLabel*>(window.findChild<QLabel*>("workspaceState"))->setText(QObject::tr("Připraveno."));
            check_empty_guidance();
            check(guidance->message()==settings.qt_translations.value("Set your working directory. Then choose New File, Open File or File Manager.")
                &&guidance->message().contains(settings.qt_translations.value("Správce souborů")),"Startup guidance is missing the localized File Manager action");
            window.grab().save(QString::fromStdString(document::path_to_utf8(directory/(std::string("guidance-empty-")+language+".png"))));
        }
        struct SettingsCase { const char* language; const char* theme; bool rtl; };
        constexpr SettingsCase settings_cases[]={{"ar","light",true},{"fa","dark",true},{"he","light",true},
                                                  {"cs","dark",false},{"cs","light",false}};
        for(const auto [language,theme,rtl]:settings_cases) {
            {QSettings config(config_path,QSettings::IniFormat);config.setValue("Application/Language",language);config.sync();}
            auto settings=app::ApplicationSettings::load(settings_directory.path());settings.theme=theme;
            app::apply_application_translations(application,settings);
            app::apply_application_appearance(application,settings);
            app::GlobalSettingsDialog dialog(settings,&window);dialog.setAttribute(Qt::WA_DeleteOnClose,false);dialog.show();flush();
            const auto suffix=std::string(theme)+(dialog.isRightToLeft()?std::string("-")+language:"")+".png";
            dialog.grab().save(QString::fromStdString(document::path_to_utf8(directory/("settings-icons-"+suffix))));
            for(const auto* name:{"globalSettingsLanguage","globalApplicationTheme"}) {
                auto* combo=dialog.findChild<QComboBox*>(name);
                check(combo,"Settings selector missing");
                combo->showPopup();flush();
                if(combo->objectName()=="globalSettingsLanguage"){
                    check(combo->currentText()==language&&combo->count()==16,"Incorrect application language selection");
                    check(combo->view()->isRightToLeft()==rtl,"Incorrect language list direction");
                    QList<QImage> flags;
                    for(int i=0;i<combo->count();++i){
                        const auto flag=combo->itemIcon(i).pixmap(combo->iconSize()).toImage();
                        check(!flag.isNull()&&!flags.contains(flag),"Missing or duplicate language flag");
                        flags.append(flag);
                    }
                }
                combo->view()->window()->grab().save(QString::fromStdString(document::path_to_utf8(directory/(std::string(name)+"-"+suffix))));
                combo->hidePopup();flush();
            }
            dialog.reject();flush();
        }
        check(window.open_document_path(QString::fromStdString(document::path_to_utf8(source))),"Cannot open guidance fixture");flush();
        check(guidance&&guidance->isVisible(),"Initial command guidance is missing");
        const auto revision=window.execute_console_command("documents").data;
        window.findChild<QAction*>("relationsAction")->trigger();flush();
        check(guidance->message().contains("d42")&&guidance->message().contains(QObject::tr("Check the dimension reference in Relations; affected expressions are skipped until it is restored.")),"Relations did not publish its real missing-dimension guidance");
        auto* relations=window.findChild<QDialog*>("relationsDialog");
        if(!relations)for(auto* dialog:window.findChildren<QDialog*>())if(dynamic_cast<app::RelationsDialog*>(dialog))relations=dialog;
        check(relations,"Relations dialog is missing");relations->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        check(window.execute_console_command("documents").data==revision,"Inspecting guidance changed the document revision");
        for(const auto* language:{"cs","en","de","fr","ru","pl","it"}) {
            {QSettings config(config_path,QSettings::IniFormat);config.setValue("Application/Language",language);config.sync();}
            auto settings=app::ApplicationSettings::load(settings_directory.path());app::apply_application_translations(application,settings);
            app::GlobalSettingsDialog dialog(settings,&window);dialog.setAttribute(Qt::WA_DeleteOnClose,false);dialog.show();flush();
            auto* rain=dialog.findChild<QCheckBox*>("globalCadRain");
            auto* brackets=dialog.findChild<QCheckBox*>("globalToleranceParentheses");
            check(brackets&&!brackets->isChecked()&&brackets->text()==settings.qt_translations.value("Tolerance in parentheses"),
                "Tolerance setting is untranslated or enabled by default");
            brackets->click();
            check(rain&&!rain->isChecked()&&rain->text()==settings.qt_translations.value("Digital rain in the view")&&
                rain->toolTip()==settings.qt_translations.value("Show falling CAD symbols after the selected idle time. During STEP import, they appear after 4 seconds."),
                "Global digital rain setting is missing, unexpectedly enabled or untranslated");
            check(QObject::tr("Cancelling STEP import…")==settings.qt_translations.value("Cancelling STEP import…")&&
                QObject::tr("STEP import cancelled")==settings.qt_translations.value("STEP import cancelled"),
                "STEP cancellation feedback is untranslated");
            auto* minutes=dialog.findChild<QSpinBox*>("globalCadRainMinutes");
            check(minutes&&!minutes->isEnabled()&&minutes->value()==5&&minutes->minimum()==1&&minutes->maximum()==1440&&
                  minutes->suffix()==settings.qt_translations.value(" min"),"Missing idle period or unit");
            rain->setChecked(true);
            check(minutes->isEnabled(),"Idle time stays disabled");
            minutes->setValue(12);
            if(QString::fromLatin1(language)=="cs")
                dialog.grab().save(QString::fromStdWString((directory/"rain-settings.png").wstring()));
            auto* control=dialog.findChild<QCheckBox*>("globalVladimirGuidance");
            check(control&&control->text()==settings.qt_translations.value("Show Vladimír guidance")&&control->toolTip()==settings.qt_translations.value("Show idle hints from Vladimír. Operation results and errors remain visible."),"Global guidance control is untranslated");
            control->setChecked(false);dialog.buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            check(app::ApplicationSettings::load(settings_directory.path()).vladimir,"Global Settings Cancel saved the guidance toggle");
            const auto canceled=app::ApplicationSettings::load(settings_directory.path());
            check(!canceled.tolerance_parentheses,"Cancel saved the tolerance checkbox");
            check(!canceled.cad_rain&&canceled.cad_rain_minutes==5,"Settings Cancel saved digital rain");
            for(const auto* theme:{"light","dark"}) {
                settings.theme=theme;app::apply_application_appearance(application,settings);
                guidance->set_message(QObject::tr("You can select an object or start a command."));flush();
                check(guidance->message()==settings.qt_translations.value("You can select an object or start a command."),"Guidance text is untranslated");
                window.grab().save(QString::fromStdString(document::path_to_utf8((directory/(std::string("guidance-")+language+"-"+theme+".png")))));
            }
        }
        {QSettings config(config_path,QSettings::IniFormat);config.setValue("Application/Language","cs");config.sync();}
        app::apply_application_translations(application,app::ApplicationSettings::load(settings_directory.path()));
        for(bool enabled:{false,true}) {
            window.findChild<QAction*>("globalSettingsAction")->trigger();flush();
            auto* dialog=dynamic_cast<app::GlobalSettingsDialog*>(window.findChild<QDialog*>("globalSettingsDialog"));check(dialog,"Global Settings did not open");
            dialog->findChild<QCheckBox*>("globalVladimirGuidance")->setChecked(enabled);
            auto* rain=dialog->findChild<QCheckBox*>("globalCadRain");
            auto* brackets=dialog->findChild<QCheckBox*>("globalToleranceParentheses");
            check(brackets&&brackets->isChecked()==enabled,"Saved tolerance checkbox did not reopen");
            brackets->click();
            auto* minutes=dialog->findChild<QSpinBox*>("globalCadRainMinutes");
            check(minutes&&minutes->value()==(enabled?17:5),"Stored idle time did not reopen");
            rain->setChecked(true);
            minutes->setValue(enabled?2:17);
            rain->setChecked(enabled);
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            guidance->set_message(QObject::tr("You can select an object or start a command."));flush();
            check(guidance->isVisible()==enabled,"Global Settings did not update guidance immediately");
            check(app::ApplicationSettings::load(settings_directory.path()).vladimir==enabled,"Guidance toggle did not persist");
            const auto saved=app::ApplicationSettings::load(settings_directory.path());
            check(saved.tolerance_parentheses==!enabled&&application.property("zimaToleranceParentheses").toBool()==!enabled,
                "Tolerance checkbox was not saved and applied immediately");
            check(saved.cad_rain==enabled&&saved.cad_rain_minutes==(enabled?2:17),"Digital rain settings did not persist");
            guidance->set_message(QObject::tr("Dokument je uložen, ale miniaturu nelze vytvořit."),true);flush();
            check(guidance->isVisible(),"Disabling hints hid an operation warning");
            guidance->set_notice("<a href=\"updates\">2026120702</a>");flush();
            check(guidance->notice_label()->isVisible(),"Update notice was lost with the bottom strip");
            guidance->set_notice({});
        }
        check(!window.statusBar()->isVisible(),"Bottom status strip remains visible");
        auto* activity=ui::OperationActivity::find(&window);
        check(activity,"Central activity is missing");
        const auto token=activity->begin(QObject::tr("Pracuji…"),nullptr,ui::OperationActivity::Presentation::Immediate);
        flush();
        auto* seconds=activity->overlay()->findChild<QLabel*>();
        auto* progress=window.findChild<QProgressBar*>("fileOperationProgress");
        check(seconds&&seconds->isVisible()&&seconds->text()==QObject::tr("%1 s").arg(0),"Elapsed seconds were not presented centrally");
        check(progress&&!progress->isVisible(),"Percentage progress remains visible");
        check(!guidance->isVisible(),"Central progress duplicates the guidance message");
        const auto nested=activity->begin(QObject::tr("Pracuji…"));flush();
        check(seconds->isVisible()&&!progress->isVisible(),"Nested work changed the seconds-only presentation");
        activity->end(nested);flush();
        check(seconds->isVisible()&&activity->active(),"Nested operation retired the parent's elapsed time");
        activity->end(token);flush();
        check(!seconds->isVisible()&&!progress->isVisible()&&!activity->active(),"Finished activity remained visible");
        check(guidance->isVisible(),"Finishing the activity did not restore command feedback");
        window.findChild<QAction*>("newFileManagerTabAction")->trigger();flush();
        guidance->set_message(QString(8,' ') + QObject::tr("Dokument je uložen, ale miniaturu nelze vytvořit.").repeated(12),true);flush();
        auto* feedback=window.findChild<QWidget*>("workspaceFeedbackHeader");
        auto* files=window.findChild<QWidget*>("fileManagerStack");
        check(feedback&&feedback->isHidden()&&guidance->isHidden()&&files&&files->isVisible(),"File Manager displays Vladimir or reserves an empty feedback row");
        guidance->set_guidance_enabled(true);window.resize(1300,800);flush();
        check(guidance->isHidden()&&feedback->isHidden(),"Settings or resizing restored File Manager guidance");
        guidance->set_notice("<a href=\"updates\">2026120702</a>");flush();
        check(guidance->isHidden()&&feedback->isVisible()&&guidance->notice_label()->isVisible(),"Hiding File Manager guidance also hid its independent update notice");
        QMetaObject::invokeMethod(guidance->notice_label(),"linkActivated",Qt::DirectConnection,Q_ARG(QString,QStringLiteral("updates")));flush();
        auto* update_settings=window.findChild<QDialog*>("globalSettingsDialog");
        check(update_settings&&update_settings->isVisible(),"Update notice no longer opens Settings");
        update_settings->reject();guidance->set_notice({});flush();
        check(window.execute_console_command("documents").data==revision,"Guidance settings changed document history");
        window.findChild<QAction*>("closeDocumentAction")->trigger();flush(); // File Manager
        check(guidance->isVisible(),"Leaving File Manager did not restore model guidance");
        check(window.execute_console_command("save").ok,"Cannot save private guidance fixture before closing its last tab");flush();
        window.findChild<QAction*>("closeDocumentAction")->trigger();flush(); // Part
        check(!window.findChild<QAction*>("closeDocumentAction")->isEnabled(),"Last tab did not close");
        check_empty_guidance();
        std::cout<<"Workspace guidance, Relations, seven languages, themes and live Settings OK/Cancel passed\n";return 0;
    } catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
