#include "global_settings_dialog.hpp"

int verify_drawing_precision_settings_ui(QApplication& application,const std::filesystem::path& directory) {
    using namespace zima::app;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    QTemporaryDir temporary(QString::fromStdString((directory/"precision-XXXXXX").string()));
    check(temporary.isValid(),"Cannot create precision settings fixture");
    const auto initial=ApplicationSettings::load();
    QWidget owner;owner.resize(1400,1050);owner.show();
    desktop::Context context;context.launcher=temporary.path()+"/zima-cad.exe";context.id=desktop::installation_id(temporary.path());
    context.data=temporary.path()+"/data";context.programs=temporary.path()+"/programs";
    context.registry=temporary.path()+"/registry.ini";context.registry_format=QSettings::IniFormat;
    for(const QString language:{"cs","en","de","fr","ru","pl","it","es","pt","zh","ja","ar","fa","he","tr","hi"}) {
        const auto folder=temporary.path()+"/"+language;QDir().mkpath(folder);
        QSettings config(folder+"/config.ini",QSettings::IniFormat);
        config.setValue("Application/Language",language);
        config.setValue("Paths/Localization",initial.resolved_paths.value("Localization"));config.sync();
        auto settings=ApplicationSettings::load(folder);apply_application_translations(application,settings);
        {
            GlobalSettingsDialog dialog(settings,&owner,false,false,&context);dialog.show();flush();
            auto* precision=dialog.findChild<QComboBox*>("globalDrawingDimensionPrecision");
            check(precision&&precision->currentData().toInt()==3,"Global Drawing precision default differs");
            auto* tabs=dialog.findChild<QTabWidget*>("globalSettingsSections");
            for(int i=0;i<tabs->count();++i)if(tabs->widget(i)->isAncestorOf(precision))tabs->setCurrentIndex(i);
            flush();check(precision->isVisible(),"Drawing precision is hidden");
            check(std::ranges::any_of(dialog.findChildren<QLabel*>(),[&](const auto* label){return label->text()==settings.qt_translations.value("Default dimension precision");}),"Drawing precision label is not translated");
            check(precision->toolTip()==settings.qt_translations.value("Automatic dimensions use a linear distance when the angle from parallel is below one increment of this precision in degrees. Existing dimensions retain their own precision."),"Drawing precision tooltip is not translated");
            for(int n:{0,3,6,12})check(precision->itemData(n).toInt()==n&&precision->itemText(n)==dialog.locale().toString(0.,'f',n),"Drawing precision increments differ");
            precision->setCurrentIndex(6);
            check(dialog.grab().save(QString::fromStdString((directory/("drawing-precision-"+language.toStdString()+".png")).string())),"Cannot capture Drawing precision settings");
            dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            check(ApplicationSettings::load(folder).drawing_dimension_decimal_places==3,"Cancel saved Drawing precision");
        }
        for(int n:{6,3}) {
            GlobalSettingsDialog dialog(ApplicationSettings::load(folder),&owner,false,false,&context);dialog.show();flush();
            dialog.findChild<QComboBox*>("globalDrawingDimensionPrecision")->setCurrentIndex(n);
            dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(dialog.result()==QDialog::Accepted&&ApplicationSettings::load(folder).drawing_dimension_decimal_places==n,"OK failed to save Drawing precision");
        }
    }
    apply_application_translations(application,initial);
    std::cout<<"Global Drawing precision: seven languages, decimal increments, Cancel, OK and reopened settings passed\n";
    return 0;
}

int verify_system_setup_ui(QApplication& application,const std::filesystem::path& directory) {
    using namespace zima::app;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    try {
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_DRAWING_PRECISION_ONLY"))return verify_drawing_precision_settings_ui(application,directory);
        QTemporaryDir temporary(QString::fromStdString((directory/"setup-XXXXXX").string()));
        check(temporary.isValid(),"Cannot create setup fixture");
        auto settings=ApplicationSettings::load();
        settings.document_naming={};
        apply_application_translations(application,settings);
        const auto root=temporary.path();QDir().mkpath(root+"/config");
        settings.installation_root=root;settings.config_path=root+"/config/config.ini";
        settings.base_config_path=settings.config_path;settings.platform_config_path.clear();settings.local_config_path.clear();
        settings.configured_paths["Templates"]=settings.resolved_paths.value("Templates");
        settings.configured_paths["WorkingDirectory"]=root+"/Projects";
        auto custom=zima::drawing::DrawingDocument::load(std::filesystem::u8path(
            QDir(settings.resolved_paths.value("Templates")).absoluteFilePath(settings.drawing_template).toStdString()));
        custom.sheets.front().default_scale=.375;
        const auto custom_path=root+"/custom-start.drwz";custom.save(std::filesystem::u8path(custom_path.toStdString()));
        check(GlobalSettingsDialog::needs_initial_setup(settings),"New installation did not offer setup");
        QWidget owner;owner.resize(1200,900);owner.show();
        desktop::Context context;context.launcher=root+"/zima-cad.exe";context.id=desktop::installation_id(root);
        context.data=root+"/data";context.programs=root+"/programs";context.registry=root+"/registry.ini";
        context.registry_format=QSettings::IniFormat;context.installed=true;
        QFile launcher(context.launcher);check(launcher.open(QIODevice::WriteOnly),"Cannot create isolated launcher");launcher.write("fixture");launcher.close();
        {GlobalSettingsDialog dialog(settings,&owner,true,false,&context);dialog.show();flush();
            check(dialog.windowFlags().testFlag(Qt::SubWindow),"Setup escaped internal properties presentation");
            auto* buttons=dialog.findChild<QDialogButtonBox*>();check(buttons&&!buttons->button(QDialogButtonBox::Apply),"Setup exposes Apply");
            auto* drawing=dialog.findChild<QComboBox*>("setupDrawingTemplate");check(drawing,"Setup Start Drawing field is missing");
            drawing->setCurrentText(custom_path);
            buttons->button(QDialogButtonBox::Cancel)->click();check(!QFileInfo::exists(settings.config_path),"Menu Cancel saved setup");}
        for(const auto& preset:{QString("mm"),QString("in")}) {
            GlobalSettingsDialog dialog(settings,&owner,true,false,&context);dialog.show();flush();
            auto* combo=dialog.findChild<QComboBox*>("setupUnitPreset");check(combo,"Preset missing");combo->setCurrentIndex(combo->findData(preset));
            check(dialog.findChild<QComboBox*>("setupPartTemplate")->currentText()=="START_PART_"+preset+".prtz","Preset did not select matching Part template");
            check(dialog.findChild<QComboBox*>("setupAssemblyTemplate")->currentText()=="START_ASSEMBLY_"+preset+".asmz","Preset did not select matching Assembly template");
            check(dialog.findChild<QComboBox*>("setupSkeletonTemplate")->currentText()=="START_SKELETON_"+preset+".prtz","Preset did not select matching Skeleton template");
            auto* drawing=dialog.findChild<QComboBox*>("setupDrawingTemplate");
            check(drawing&&drawing->currentText()==settings.drawing_template,"Unit preset reset the Start Drawing selection");
            drawing->setCurrentText(custom_path);
            dialog.grab().save(QString::fromStdString((directory/("setup-"+preset.toStdString()+".png")).string()));
            dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            check(dialog.result()==QDialog::Accepted,"Setup OK did not save");
            settings=dialog.settings();QSettings saved(settings.config_path,QSettings::IniFormat);
            check(saved.value("Setup/Status")=="completed","Completion was not persisted");
            check(saved.value("Templates/Drawing")==custom_path,"Setup did not save the shared Start Drawing setting");
            {GlobalSettingsDialog global(ApplicationSettings::load(root+"/config"),&owner,false,false,&context);
                check(global.findChild<QComboBox*>("globalDrawingTemplate")->currentText()==custom_path,
                    "Global Settings disagrees with System Setup about Start Drawing");}
            check(!GlobalSettingsDialog::needs_initial_setup(settings),"Completed setup offered again");
            const auto part=zima::document::PartDocument::load(std::filesystem::u8path((settings.resolved_paths.value("Templates")+"/"+settings.part_template).toStdString()));
            check(part.document_units.at("Length")==preset.toStdString(),"Native template units differ from preset");
            AssemblyWorkspaceWindow window(root+"/config");window.resize(1200,900);window.show();flush();
            QString drawing_source;
            for(const QString type:{"part","assembly","skeleton"}) {
                window.findChild<QAction*>("newDocumentAction")->trigger();flush();
                auto* creation=window.findChild<QDialog*>("newDocumentDialog");check(creation,"New Document missing after setup");
                creation->findChild<QLineEdit*>("newDocumentFileName")->setText(type+"_"+preset);
                for(auto* radio:creation->findChildren<QRadioButton*>())if(radio->property("documentType").toString()==(type=="skeleton"?"part":type))radio->setChecked(true);
                if(type=="skeleton")creation->findChild<QLineEdit*>("newDocumentFileName")->setText("skeleton_"+preset+"_skeleton");
                creation->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                if(type!="assembly")check(window.findChild<QAction*>("sketchAction")->isEnabled()&&window.findChild<QAction*>("featurePrototypeAction")->isEnabled(),"Preset Part did not activate editable Body");
                window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
                QDirIterator files(root,{type+"_"+preset+(type=="skeleton"?"_skeleton.prtz":type=="part"?".prtz":".asmz")},QDir::Files,QDirIterator::Subdirectories);
                check(files.hasNext(),"GUI did not save the new preset document");
                const auto path=std::filesystem::u8path(files.next().toStdString());
                if(type=="part")drawing_source=QString::fromStdString(path.generic_string());
                const auto units=type!="assembly"?zima::document::PartDocument::load(path).document_units:zima::assembly::AssemblyDocument::load(path).document_units;
                check(units.at("Length")==preset.toStdString(),"GUI new document overrode selected template units");
            }
            std::cerr<<"Setup "<<preset.toStdString()<<": creating Drawing from selected start file\n";
            window.findChild<QAction*>("newDocumentAction")->trigger();flush();
            auto* creation=window.findChild<QDialog*>("newDocumentDialog");check(creation,"New Drawing dialog is missing after setup");
            creation->findChild<QLineEdit*>("newDocumentFileName")->setText("drawing_"+preset);
            for(auto* radio:creation->findChildren<QRadioButton*>())if(radio->property("documentType").toString()=="drawing")radio->setChecked(true);
            QTimer picker;QObject::connect(&picker,&QTimer::timeout,&window,[&] {
                if(auto* file=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
                    picker.stop();file->selectFile(drawing_source);QMetaObject::invokeMethod(file,"accept",Qt::QueuedConnection);
                }
            });
            picker.start(10);creation->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();picker.stop();flush();
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            QDirIterator drawings(root,{"drawing_"+preset+".drwz"},QDir::Files,QDirIterator::Subdirectories);
            check(drawings.hasNext(),"GUI did not save the Drawing after setup");
            const auto result=zima::drawing::DrawingDocument::load(std::filesystem::u8path(drawings.next().toStdString()));
            check(result.sheets.front().default_scale==.375&&result.sheets.front().frame_definition==custom.sheets.front().frame_definition&&
                result.sheets.front().title_block_definition==custom.sheets.front().title_block_definition,
                "New Drawing ignored the template selected in System Setup");
        }
        QFile original(settings.config_path);check(original.open(QIODevice::ReadOnly),"Cannot read saved setup");const auto bytes=original.readAll();original.close();
        {GlobalSettingsDialog dialog(settings,&owner,true,false,&context);dialog.show();flush();
            dialog.findChild<QComboBox*>("setupPartTemplate")->setCurrentText("START_PART_mm.prtz");
            QTimer::singleShot(0,[]{for(auto* widget:QApplication::topLevelWidgets())if(auto* box=qobject_cast<QMessageBox*>(widget))box->accept();});
            dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
            check(dialog.result()!=QDialog::Accepted,"Mismatched template was accepted");dialog.reject();}
        original.open(QIODevice::ReadOnly);check(original.readAll()==bytes,"Rejected template changed shared settings");original.close();
        {GlobalSettingsDialog dialog(settings,&owner,true,false,&context);dialog.show();flush();
            dialog.findChild<QComboBox*>("setupDrawingTemplate")->setCurrentText(root+"/missing.drwz");
            dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
            check(dialog.result()!=QDialog::Accepted,"Setup accepted a missing Start Drawing");dialog.reject();}
        original.open(QIODevice::ReadOnly);check(original.readAll()==bytes,"Invalid Start Drawing changed shared settings");original.close();
        {GlobalSettingsDialog dialog(settings,&owner,true,false,&context);dialog.show();flush();
            dialog.findChild<QComboBox*>("desktopIntegrationAction")->setCurrentIndex(1);
            dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();check(dialog.result()==QDialog::Accepted,"Isolated registration failed");}
        check(desktop::registered(context),"Setup did not call the existing registration service");desktop::remove(context);
        QFile::remove(settings.config_path);
        {GlobalSettingsDialog dialog(settings,&owner,true,true,&context);dialog.show();flush();dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();}
        check(!GlobalSettingsDialog::needs_initial_setup(settings),"Explicit skipping was not persisted");
        check(!desktop::registered(context),"Setup registered without an explicit registration request");
        for(const QString language:{"cs","en","de","fr","ru","pl","it","es","pt","zh","ja","ar","fa","he","tr","hi"}) {
            const auto folder=root+"/locale-"+language;QDir().mkpath(folder);
            QSettings config(folder+"/config.ini",QSettings::IniFormat);config.setValue("Application/Language",language);
            config.setValue("Paths/Localization",settings.resolved_paths.value("Localization"));
            config.setValue("Paths/Templates",settings.resolved_paths.value("Templates"));
            const auto starter_language=QStringList{"cs","en","de","fr","ru","it","pl"}.contains(language)?language:QStringLiteral("en");
            config.setValue("Templates/Drawing","START_DRAWING_"+starter_language+".drwz");config.sync();
            auto localized=ApplicationSettings::load(folder);apply_application_translations(application,localized);
            GlobalSettingsDialog dialog(localized,&owner,true,false,&context);dialog.show();flush();
            check(dialog.windowTitle()==localized.qt_translations.value("System Setup"),"Setup title not translated");
            check(dialog.findChild<QComboBox*>("setupUnitPreset")->itemText(1)==localized.qt_translations.value("Metrické jednotky (mm)"),"Setup preset not translated");
            check(std::ranges::any_of(dialog.findChildren<QLabel*>(),[&](const auto* label){
                return label->text()==localized.qt_translations.value("Výchozí šablona Skeletonu");
            }),"Skeleton template label not translated");
            check(std::ranges::any_of(dialog.findChildren<QLabel*>(),[&](const auto* label){
                return label->text()==localized.qt_translations.value("Startovací výkres");
            }),"Start Drawing label not translated");
            auto* drawing=dialog.findChild<QComboBox*>("setupDrawingTemplate");
            auto* tabs=dialog.findChild<QTabWidget*>("globalSettingsSections");tabs->setCurrentIndex(1);flush();
            check(drawing&&drawing->isVisible()&&drawing->currentText()=="START_DRAWING_"+starter_language+".drwz","Localized Start Drawing is missing");
            auto* units=dialog.findChild<QComboBox*>("setupUnitPreset");
            units->setCurrentIndex(units->findData("in"));flush();
            check(drawing->currentText()=="START_DRAWING_in_"+starter_language+".drwz","Missing localized inch drawing");
            units->setCurrentIndex(units->findData("mm"));flush();
            check(drawing->currentText()==localized.drawing_template,"Metric drawing was not restored");
            for(const auto* theme:{"light","dark","light"}) {
                auto appearance=localized;appearance.theme=theme;apply_application_appearance(application,appearance);flush();
                check(drawing->isVisible()&&drawing->currentText()==localized.drawing_template,"Theme change reset the Start Drawing");
                check(dialog.grab().save(QString::fromStdString((directory/("setup-templates-"+language.toStdString()+"-"+theme+".png")).string())),"Cannot capture Setup templates");
            }
            dialog.reject();
            {
                GlobalSettingsDialog sheet_options(localized,&owner);sheet_options.show();flush();
                auto* sections=sheet_options.findChild<QTabWidget*>("globalSettingsSections");
                auto* suffix=sheet_options.findChild<QLineEdit*>("globalSheetFlatVariantSuffix");
                check(suffix,"Missing flat variant suffix preference");
                for(int i=0;i<sections->count();++i)if(sections->tabText(i)==localized.qt_translations.value("Plechy"))sections->setCurrentIndex(i);
                suffix->setText("_laser");flush();
                check(suffix->isVisible()&&std::ranges::any_of(sheet_options.findChildren<QLabel*>(),[&](const auto* label) {
                    return label->text()==localized.qt_translations.value("Přípona názvu rozvinuté varianty");
                }),"Flat variant suffix label not translated/visible");
                for(const auto* theme:{"light","dark","light"}) {
                    auto appearance=localized;appearance.theme=theme;apply_application_appearance(application,appearance);flush();
                    check(suffix->text()=="_laser"&&suffix->isVisible(),"Theme reset the flat variant suffix");
                    sheet_options.grab().save(QString::fromStdString((directory/("sheet-flat-settings-"+language.toStdString()+"-"+theme+".png")).string()));
                }
                sheet_options.reject();
                check(ApplicationSettings::load(folder).sheet_flat_variant_suffix==localized.sheet_flat_variant_suffix,"Suffix Cancel changed configuration");
            }
            {
                GlobalSettingsDialog sheet_options(localized,&owner);sheet_options.show();flush();
                sheet_options.findChild<QLineEdit*>("globalSheetFlatVariantSuffix")->setText("_laser");
                sheet_options.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                check(sheet_options.result()==QDialog::Accepted&&ApplicationSettings::load(folder).sheet_flat_variant_suffix=="_laser",
                    "Suffix OK did not save the project preference");
            }
        }
        apply_application_translations(application,ApplicationSettings::load());
        std::cout<<"System Setup: internal dialog, metric/inch templates, shared Start Drawing, native Drawing creation, invalid-file rejection, seven languages/themes, transactional OK, menu Cancel and persisted first-launch skipping passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
