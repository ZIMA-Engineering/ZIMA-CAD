int verify_new_document_options(QApplication& application) {
    using namespace zima;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto stage_factory=[&](QSettings& config) {
        if(const auto templates=qEnvironmentVariable("ZIMA_VERIFY_START_TEMPLATE_DIRECTORY");!templates.isEmpty()) {
            config.setValue("Paths/Templates",templates);
            // New Document also enumerates the native Drawing Families.
            // Keep every test window in the same staged factory.
            const auto formats=QDir(templates).absoluteFilePath("../formats");
            check(QDir(formats).exists(),"Staged Drawing format directory is missing");
            config.setValue("Paths/Formats",formats);
        }
    };
    try {
        const auto guide_directory=qEnvironmentVariable("ZIMA_CAPTURE_GUIDE_DIALOGS");
        check(guide_directory.isEmpty()||QDir::isAbsolutePath(guide_directory),
            "ZIMA_CAPTURE_GUIDE_DIALOGS requires an absolute output directory");
        const auto length=qEnvironmentVariable("ZIMA_VERIFY_NEW_DOCUMENT_LENGTH","in");
        check(length=="mm"||length=="in","Unsupported start-template units");
        for(const QString language:{"cs","en","de","fr","ru","pl","es","pt","zh","ja","ar","fa","he","tr","hi","it"}) {
            const bool fallback=QStringList{"es","pt","zh","ja","ar","fa","he","tr","hi"}.contains(language);
            const auto drawing_language=fallback?QStringLiteral("en"):language;
            if(fallback && guide_directory.isEmpty())continue;
            QTemporaryDir directory(QDir::current().filePath(
                QStringLiteral("build/new-document-test-XXXXXX")));
            check(directory.isValid(),"Cannot create New Document test directory");
            QSettings config(directory.filePath("config.ini"),QSettings::IniFormat);
            config.setValue("Application/Language",language);
            config.setValue("Application/UseISOFont",guide_directory.isEmpty());
            if(!guide_directory.isEmpty())config.setValue("Application/Theme","dark");
            config.setValue("Units/Length",length);config.setValue("Units/Angle","rad");
            config.setValue("Paths/WorkingDirectory",directory.path());
            config.setValue("Templates/Part","START_PART_"+length+".prtz");
            config.setValue("Templates/Skeleton","START_SKELETON_"+length+".prtz");
            config.setValue("Templates/Assembly","START_ASSEMBLY_"+length+".asmz");
            // Override any personal installation-level drawing choice for each language.
            config.setValue("Templates/Drawing",QString(length=="in"?"START_DRAWING_in_":"START_DRAWING_")+drawing_language+".drwz");
            config.setValue("Drawing/ViewOrientation","isometric");config.setValue("Drawing/TangentEdges","hidden");
            config.setValue("Drawing/PropertiesAfterPlacement",true);
            if(language=="cs") {
                document::BendingCatalogue catalogue;
                catalogue.groups.push_back({"ui-steel","Test steel",{},{1}});
                document::BendingToolRecord tool;tool.id="ui-v8";tool.group_id="ui-steel";tool.group_name="Test steel";
                tool.name="UI die V8";tool.thickness_mm=1;tool.opening_mm=8;tool.inside_radius_mm=1;tool.k_factor=.44;tool.preferred=true;
                catalogue.tools.push_back(tool);
                const auto tools_directory=directory.filePath("bending");check(QDir().mkpath(tools_directory),"Cannot create test tool directory");
                QFile tools(QDir(tools_directory).filePath("bending-tools.json"));check(tools.open(QIODevice::WriteOnly),"Cannot save test tool catalogue");
                tools.write(QByteArray::fromStdString(document::serialize_bending_catalogue(catalogue)));tools.close();
                config.setValue("Paths/Bending",tools_directory);config.setValue("SheetMetal/UseBendingTables",true);
                config.setValue("SheetMetal/BendingMaterialGroup","ui-steel");
            }
            stage_factory(config);
            for(const auto* key:{"Uppercase","RemoveDiacritics","ReplaceSpaces"})config.setValue(QString("DocumentNames/")+key,false);
            config.sync();
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_START_TEMPLATE_DIRECTORY")) {
                const auto loaded=app::ApplicationSettings::load(directory.path());
                std::cerr<<"Staged templates "<<language.toStdString()<<" "<<length.toStdString()<<": "
                    <<loaded.resolved_paths.value("Templates").toStdString()<<" / "<<loaded.part_template.toStdString()<<'\n';
                static_cast<void>(document::PartDocument::load(std::filesystem::u8path(
                    QDir(loaded.resolved_paths.value("Templates")).filePath(loaded.part_template).toStdString())));
            }
            app::AssemblyWorkspaceWindow window(directory.path());window.resize(1366,768);window.show();flush();
            for (bool accept : {false, true}) {
                window.findChild<QAction*>("globalSettingsAction")->trigger();flush();
                auto* options=window.findChild<QDialog*>("globalSettingsDialog");check(options,"Naming settings missing");
                const auto loaded=app::ApplicationSettings::load(directory.path());
                auto* tabs=options->findChild<QTabWidget*>("globalSettingsSections");
                for(const auto* page:{"globalPartSettings","globalAssemblySettings","globalDrawingSettings"})
                    check(tabs&&tabs->indexOf(options->findChild<QWidget*>(page))>=0,"Document settings page is missing");
                for(const auto* kind:{"Part","Assembly","Skeleton","Drawing"}) {
                    check(options->findChild<QComboBox*>(QString("global")+kind+"Template")&&
                        options->findChild<QPushButton*>(QString("browse")+kind+"Template")&&
                        options->findChild<QPushButton*>(QString("create")+kind+"Template")&&
                        options->findChild<QPushButton*>(QString("open")+kind+"Template"),"Start-file actions are missing");
                }
                tabs->setCurrentWidget(options->findChild<QWidget*>("globalDrawingSettings"));flush();
                auto* orientation=options->findChild<QComboBox*>("globalDrawingViewOrientation");
                auto* tangent=options->findChild<QComboBox*>("globalDrawingTangentEdges");
                auto* after=options->findChild<QCheckBox*>("globalDrawingPropertiesAfterPlacement");
                check(orientation&&orientation->count()==7&&orientation->currentData()=="isometric"&&tangent&&tangent->currentData()=="hidden"&&after&&after->isChecked(),
                    "First-view preferences did not load defaults");
                orientation->setCurrentIndex(orientation->findData("top"));tangent->setCurrentIndex(tangent->findData("thin"));after->setChecked(false);
                check(after->text()==loaded.qt_translations.value(QString::fromUtf8("Po umístění pohledu otevřít vlastnosti")),"First-view setting is not translated");
                const auto capture=QDir::current().filePath("build/global-drawing-"+language+".png");
                check(options->grab().save(capture),"Cannot capture document settings");
                if(language=="cs"&&!accept) {
                    auto appearance=loaded;
                    for(const auto* theme:{"light","dark","light"}) {
                        appearance.theme=QString::fromLatin1(theme);app::apply_application_appearance(application,appearance);flush();
                        check(orientation->currentData()=="top"&&tangent->currentData()=="thin"&&!after->isChecked(),
                            "A live theme change reset pending Drawing preferences");
                        check(options->grab().save(QDir::current().filePath(QString("build/global-drawing-cs-")+theme+".png")),
                            "Cannot capture Drawing preferences after a theme change");
                    }
                    app::apply_application_appearance(application,loaded);flush();
                }
                for(const auto& pair : {std::pair{"globalNamesUppercase","Převádět názvy na velká písmena"},
                        std::pair{"globalNamesRemoveDiacritics","Odstraňovat diakritiku z názvů"},
                        std::pair{"globalNamesReplaceSpaces","Nahrazovat mezery v názvech podtržítkem"}}) {
                    auto* field=options->findChild<QCheckBox*>(pair.first);
                    check(field&&!field->isChecked(),"Naming options did not load disabled settings");
                    check(field->text()==loaded.qt_translations.value(QString::fromUtf8(pair.second)),"Naming option translation differs");
                    field->setChecked(true);
                }
                if(accept)options->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();else options->reject();
                flush();
                const auto saved=app::ApplicationSettings::load(directory.path());
                check(saved.drawing_view_orientation==(accept?"top":"isometric")&&saved.drawing_tangent_edges==(accept?"thin":"hidden")&&
                    saved.drawing_view_properties_after_placement!=accept,"First-view settings OK/Cancel failed");
                check(saved.document_naming.uppercase==accept&&saved.document_naming.remove_diacritics==accept&&saved.document_naming.replace_spaces==accept,"Naming OK/Cancel persistence failed");
            }
            window.findChild<QAction*>("newDocumentAction")->trigger();flush();
            auto* typing=window.findChild<QDialog*>("newDocumentDialog");
            auto* name=typing->findChild<QLineEdit*>("newDocumentFileName");
            check(name&&name->text().isEmpty(),"New filename must start empty");
            name->insert(QString::fromUtf8("Příruba čelní"));
            check(name->text()=="PRIRUBA_CELNI","Typing did not apply updated naming settings");
            typing->reject();flush();
            auto* model_view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));
            check(model_view,"New document viewer missing");
            const auto turn_view=[&] {
                auto camera=model_view->camera_state();
                camera[0]=camera[2]=camera[3]=0;camera[1]=1;
                model_view->set_camera_state(camera);
            };
            const auto check_start_orientation=[&] {
                const auto c=model_view->camera_state();
                const QQuaternion q(c[0],c[1],c[2],c[3]);
                const auto x=q.rotatedVector({1,0,0}),y=q.rotatedVector({0,1,0}),z=q.rotatedVector({0,0,1});
                check(x.x()<0 && x.y()<0 && y.x()>0 && y.y()<0 && std::abs(z.x())<1.e-6f && z.y()>0,
                    "New model inherited a previous camera instead of the Z-up isometric view");
            };
            turn_view();
            check(window.execute_console_command("new part rename-source").ok,"Rename fixture creation failed");
            check_start_orientation();
            const auto check_origin=[&] {
                auto* canvas=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));
                check(canvas,"New document viewer missing");
                double extent=0;
                for(const auto& axis:canvas->mesh().axes)
                    if(axis.reference.semantic_key.starts_with("origin:axis:"))extent=std::max(extent,axis.display_length);
                std::cerr<<"Origin extent="<<extent<<" baseline="<<canvas->camera_state()[7]<<" zoom="<<canvas->camera_state()[4]<<'\n';
                canvas->grabFramebuffer().save("build/new-document-origin.png");
                check(extent>0&&canvas->camera_state()[7]>=extent*2-1e-5,
                    "New document Origin exceeds its intended viewport size");
            };
            flush();check_origin();
            check(window.execute_console_command("save").ok,"Rename fixture save failed");flush();
            QString current_name="RENAME-SOURCE.prtz";
            const auto rename_check=[&](const QString& entered,const QString& expected,bool accept) {
                window.findChild<QAction*>("renameDocumentAction")->trigger();flush();
                auto* dialog=window.findChild<QDialog*>("renameDocumentDialog");check(dialog,"Rename dialog missing");
                auto* field=dialog->findChild<QLineEdit*>("renameDocumentName");
                check(field&&field->text()==current_name,"Rename did not retain the existing filename on opening");
                field->selectAll();field->insert(entered);
                check(field->text()==expected,"Rename typing did not follow configured naming rules");
                check(field->cursorPosition()==expected.size(),"Rename normalization moved the cursor incorrectly");
                dialog->findChild<QDialogButtonBox*>()->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                check(!window.findChild<QDialog*>("renameDocumentDialog"),"Rename did not close");
                const auto path=directory.filePath(accept?expected:current_name);
                check(QFileInfo::exists(path),"Rename did not preserve or publish the expected filename");
                if(accept) {
                    check(!QFileInfo::exists(directory.filePath(current_name)),"Rename retained the old file");
                    check(document::PartDocument::load(std::filesystem::u8path(path.toStdString())).name==QFileInfo(path).completeBaseName().toStdString(),"Renamed document metadata differs from its filename");
                    current_name=expected;
                } else check(!QFileInfo::exists(directory.filePath(expected)),"Rename Cancel created a file");
            };
            rename_check(QString::fromUtf8("Držák přední.PRTZ"),"DRZAK_PREDNI.prtz",false);
            rename_check(QString::fromUtf8("Držák přední.PRTZ"),"DRZAK_PREDNI.prtz",true);
            window.findChild<QAction*>("globalSettingsAction")->trigger();flush();
            auto* reset=window.findChild<QDialog*>("globalSettingsDialog");
            for(const auto* id:{"globalNamesUppercase","globalNamesRemoveDiacritics","globalNamesReplaceSpaces"}) {
                auto* field=reset->findChild<QCheckBox*>(id);check(field&&field->isChecked(),"Naming options did not reopen enabled");field->setChecked(false);
            }
            reset->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            rename_check(QString::fromUtf8("Přejmenovaný díl.prtz"),QString::fromUtf8("Přejmenovaný díl.prtz"),true);
            const auto create=[&](const QString& type,const QString& name,int mode=0,bool a3=false) {
                window.findChild<QAction*>("newDocumentAction")->trigger();flush();
                auto* dialog=window.findChild<QDialog*>("newDocumentDialog");check(dialog,"New Document did not open");
                auto* input=dialog->findChild<QLineEdit*>("newDocumentFileName");
                check(input->text().isEmpty(),"New Document prefilled a filename");
                input->insert(name);
                check(input->text()==name,"Disabled naming policy changed typed text");
                for(auto* radio:dialog->findChildren<QRadioButton*>())
                    if(radio->property("documentType").toString()==type)radio->setChecked(true);
                auto* modes=dialog->findChild<QComboBox*>("newDocumentPartMode");
                auto* formats=dialog->findChild<QComboBox*>("newDocumentDrawingFormat");
                check(modes&&formats&&modes->count()==5,"New Document option controls missing");
                const auto labels=app::ApplicationSettings::load(directory.path()).qt_translations;
                for(const auto& option:{std::pair{"modeling","Modelování"},std::pair{"sheet_metal","Plech"},
                        std::pair{"skeleton","Skeleton"},std::pair{"surface","Plochy"},std::pair{"mech","MECH"}}) {
                    const int index=modes->findData(QString::fromLatin1(option.first));
                    check(index>=0&&!modes->itemIcon(index).isNull(),"New Part workspace icon is missing");
                    check(modes->itemText(index)==labels.value(QString::fromUtf8(option.second)),"New Part workspace label is not localized");
                }
                check(modes->isEnabled()==(type=="part")&&formats->isEnabled()==(type=="drawing"),"Options do not follow document type");
                if(type=="part")modes->setCurrentIndex(mode);
                if(type=="part"&&mode==0) {
                    auto settings=app::ApplicationSettings::load(directory.path());
                    const auto original_theme=settings.theme;
                    for(const auto* theme:{"light","dark","light"}) {
                        settings.theme=QString::fromLatin1(theme);app::apply_application_appearance(application,settings);flush();
                        for(int i=0;i<modes->count();++i)
                            check(!modes->itemIcon(i).pixmap(24,24).isNull(),"New Part icon disappeared after a theme change");
                        modes->showPopup();flush();
                        const auto image=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"build"/
                            ("new-part-modes-"+language.toStdString()+"-"+theme+".png");
                        check(modes->view()->window()->grab().save(QString::fromStdString(image.generic_string())),"New Part menu capture failed");
                        modes->hidePopup();flush();
                    }
                    settings.theme=original_theme;app::apply_application_appearance(application,settings);flush();
                }
                if(a3) {
                    int index=-1;for(int i=0;i<formats->count();++i)
                        if(formats->itemData(i).toString().endsWith("ZE-DRAWING-FRAME.frmz#ze-frame-variant-A3"))index=i;
                    check(index>=0,"Configured A3 frame is missing from chooser");formats->setCurrentIndex(index);
                }
                const auto capture=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"build"/("new-document-"+language.toStdString()+"-"+type.toStdString()+".png");
                dialog->grab().save(QString::fromStdString(capture.generic_string()));
                if(!guide_directory.isEmpty()) {
                    const QDir output(QDir(guide_directory).filePath(language));
                    check(QDir().mkpath(output.absolutePath()),"Cannot create New Document guide capture directory");
                    // Keep Modeling separate from the subsequent Sheet Metal
                    // and Skeleton Part cases that overwrite the legacy image.
                    const auto slug=type=="part"?
                        (mode==0?QStringLiteral("getting-started"):
                            mode==1?QStringLiteral("new-document-sheet-metal"):
                            mode==2?QStringLiteral("new-document-skeleton"):
                            mode==3?QStringLiteral("new-document-surface"):QStringLiteral("new-document-mechanics")):
                        QStringLiteral("new-document-")+type;
                    flush();
                    check(dialog->grab().save(output.filePath(slug+".png")),
                        "New Document guide screenshot failed");
                }
                QTimer picker;
                QObject::connect(&picker,&QTimer::timeout,&window,[&]{
                    if(auto* file=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
                        picker.stop();file->selectFile(directory.filePath("model.prtz"));
                        QMetaObject::invokeMethod(file,"accept",Qt::QueuedConnection);
                    }
                });
                if(type=="drawing")picker.start(10);
                if(type=="part"||type=="assembly")turn_view();
                dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();picker.stop();flush();
                check(!window.findChild<QDialog*>("newDocumentDialog"),"New Document failed to commit");
                if(type=="part"||type=="assembly")check_start_orientation();
                window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            };
            const auto check_drawing=[&](drawing::SheetFormat expected,const QString& name) {
                auto* view=dynamic_cast<app::DrawingWindow*>(window.findChild<QWidget*>("drawingWorkspace"));
                check(view,"Drawing workspace is missing");
                const auto& sheet=view->document_for_test().sheets.front();
                check(sheet.format==expected&&!sheet.frame_lines.empty()&&!sheet.title_block_lines.empty(),"New Drawing lacks selected frame or title block");
                if(length=="in") {
                    check(sheet.projection_method==drawing::ProjectionMethod::ThirdAngle,"Wrong inch projection");
                    check(std::ranges::any_of(sheet.title_block_fields,[](const auto& f){return f.expression.find("&document.length_unit")!=std::string::npos;}),
                          "Inch start drawing lost its model units field");
                }
                check(sheet.title_block_locale==drawing_language.toStdString(),"New Drawing has the wrong title-block language");
                check(!sheet.frame_definition.empty()&&!sheet.title_block_definition.empty(),"New Drawing did not use native library Families");
                check(!sheet.title_block_images.empty(),"New Drawing did not embed the company logo");
                check(!view->document_for_test().source_document_id.empty()&&sheet.views.empty(),"Drawing source or initial view state is wrong");
                window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
                const auto saved=drawing::DrawingDocument::load(std::filesystem::u8path(directory.filePath(name+".drwz").toStdString()));
                check(saved.sheets.front().format==expected&&saved.sheets.front().title_block_locale==drawing_language.toStdString()&&
                      !saved.sheets.front().frame_lines.empty()&&!saved.sheets.front().title_block_images.empty(),"Drawing defaults did not survive native save/reopen");
            };
            create("part","model");
            check_origin();
            const auto tree_labels=app::ApplicationSettings::load(directory.path()).qt_translations;
            auto* part_group=zima::app::model_tree_root(window.findChild<QTreeWidget*>("documentTree"));
            check(part_group&&part_group->text(0)==tree_labels.value(QString::fromUtf8("Díl"))&&
                part_group->toolTip(0)=="model.prtz","Part group label or filename tooltip is incorrect");
            window.findChild<QAction*>("newDocumentAction")->trigger();flush();
            auto* duplicate=window.findChild<QDialog*>("newDocumentDialog");
            check(duplicate,"Duplicate-file New Document dialog missing");
            duplicate->findChild<QLineEdit*>("newDocumentFileName")->setText("model");
            duplicate->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            auto* duplicate_error=duplicate->findChild<QLabel*>("newDocumentError");
            auto* content_scroll=duplicate->findChild<QScrollArea*>("propertiesContentScrollArea");
            auto* actions=duplicate->findChild<QDialogButtonBox*>();
            const QRect error_in_view(duplicate_error->mapTo(content_scroll->viewport(),QPoint{}),
                duplicate_error->size());
            const QRect error_in_dialog(duplicate_error->mapTo(duplicate,QPoint{}),duplicate_error->size());
            const QRect actions_in_dialog(actions->mapTo(duplicate,QPoint{}),actions->size());
            check(duplicate_error->isVisible()&&!duplicate_error->text().isEmpty()&&
                    content_scroll->viewport()->rect().contains(error_in_view)&&
                    error_in_dialog.bottom()<actions_in_dialog.top(),
                "Duplicate-file New Document message is clipped or covered");
            duplicate->reject();flush();
            check(window.findChild<QAction*>("materialAction")->isEnabled(),"Part material action is disabled");
            check(window.findChild<QAction*>("sketchAction")->isEnabled()&&window.findChild<QAction*>("featurePrototypeAction")->isEnabled(),
                  "Part start template must activate its Body and enable normal modeling commands");
            check(window.findChild<QToolButton*>("modelingModeButton")->isChecked(),"Modeling selection was ignored");
            auto* surface_mode=window.findChild<QToolButton*>("surfaceModeButton");
            check(surface_mode&&surface_mode->isEnabled(),"New Part template must enable the Surface workspace for its active Body");
            surface_mode->click();flush();
            check(window.findChild<QAction*>("featurePrototypeAction")->isEnabled()&&!window.findChild<QAction*>("planarSurfaceAction"),"New Part template must enable the shared Surface Feature in its active Body");
            check(window.findChild<QAction*>("surfaceThickenAction")&&window.findChild<QAction*>("surfaceThickenAction")->isEnabled(),"New Part template must enable Thicken Surface in its active Body");
            window.findChild<QToolButton*>("modelingModeButton")->click();flush();
            const auto model=document::PartDocument::load(std::filesystem::u8path(directory.filePath("model.prtz").toStdString()));
            check(model.document_units.at("Length")==length.toStdString()&&model.document_units.at("Angle")=="rad","New document ignored configured units in favor of template units");
            check(model.history.empty()&&model.body_history.bodies().size()==1&&!model.body_history.active_body_id().empty(),"New Part template context changed");
            if(language=="cs") {
                check(model.bending_tool_default&&model.bending_tool_default->name=="UI die V8"&&
                    document::sheet_metal_defaults(model).k_factor==.44,"New Part ignored project bending defaults");
                window.findChild<QAction*>("globalSettingsAction")->trigger();flush();
                auto* settings=window.findChild<QDialog*>("globalSettingsDialog");
                auto* enabled=settings->findChild<QCheckBox*>("globalUseBendingTables");
                auto* group=settings->findChild<QComboBox*>("globalBendingMaterialGroup");
                check(enabled&&enabled->isChecked()&&group&&group->currentData()=="ui-steel","Bending defaults did not reopen in Global Settings");
                enabled->setChecked(false);settings->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            }
            check(!model.user_parameters.contains("general_tolerance")&&!model.user_parameters.contains("tolerancing"),"Drawing tolerances leaked into new Part parameters");
            window.findChild<QToolButton*>("documentKindButton")->click();flush();
            check_drawing(length=="in"?drawing::SheetFormat::AnsiA:drawing::SheetFormat::A4,"model");
            create("part","sheet",1);
            check(window.findChild<QToolButton*>("sheetMetalModeButton")->isChecked(),"Sheet Metal selection was ignored");
            const auto sheet=document::PartDocument::load(std::filesystem::u8path(directory.filePath("sheet.prtz").toStdString()));
            check(sheet.document_units.at("Length")==length.toStdString()&&sheet.document_units.at("Angle")=="rad","New document ignored configured units in favor of template units");
            check(sheet.history.empty()&&sheet.body_history.bodies().size()==1,"Sheet Metal choice changed the Part model");
            check(!sheet.bending_tool_default,"Disabled bending tables assigned a default tool");
            create("part","reference",2);
            check(window.findChild<QToolButton*>("modelingModeButton")->isChecked(),"Skeleton must use Modeling");
            check(QFileInfo::exists(directory.filePath("reference_skeleton.prtz")),"Skeleton filename suffix is missing");
            const auto skeleton=document::PartDocument::load(std::filesystem::u8path(directory.filePath("reference_skeleton.prtz").toStdString()));
            check(skeleton.document_units.at("Length")==length.toStdString()&&skeleton.document_units.at("Angle")=="rad","New document ignored configured units in favor of template units");
            check(skeleton.history.empty()&&skeleton.sketches.empty()&&skeleton.constructions.empty()&&
                  skeleton.body_history.bodies().size()==1&&!skeleton.body_history.active_body_id().empty()&&
                  skeleton.document_id!=model.document_id,"Skeleton must start with a fresh active empty Body");
            check(skeleton.appearance.body.color=="#4D000000"&&skeleton.body_color=="#4D000000"&&
                  skeleton.appearance.bodies.empty(),"Skeleton template appearance was not inherited");
            check(window.findChild<QAction*>("materialAction")->isEnabled(),"Skeleton Part commands are disabled");
            check(window.findChild<QAction*>("sketchAction")->isEnabled()&&window.findChild<QAction*>("featurePrototypeAction")->isEnabled(),
                  "Skeleton active Body must enable normal modeling commands");
            for(const auto& option:{std::pair{"surface",3},std::pair{"mech",4}}) {
                create("part",QString::fromLatin1(option.first),option.second);
                auto* mode=window.findChild<QAction*>(option.second==3?"applicationModeAction3":"applicationModeAction9");
                check(mode&&mode->isChecked(),"New Part did not select its requested workspace");
                auto* command=window.findChild<QAction*>(option.second==3?"surfaceThickenAction":"mechGrooveAction");
                check(command&&command->isEnabled(),"New Part workspace commands are unavailable");
                const auto created=document::PartDocument::load(std::filesystem::u8path(directory.filePath(QString::fromLatin1(option.first)+".prtz").toStdString()));
                check(created.history.empty()&&created.body_history.bodies().size()==1&&!created.body_history.active_body_id().empty(),
                    "New Surface/Mechanics Part did not retain the ordinary active Body");
                check(created.document_units.at("Length")==length.toStdString(),"New Surface/Mechanics Part lost the selected units");
            }
            for(const auto& option:{std::pair{"surface",3},std::pair{"mech",9}}) {
                check(window.open_document_path(directory.filePath(QString::fromLatin1(option.first)+".prtz")),"New workspace Part could not reopen");flush();
                check(window.findChild<QAction*>(QStringLiteral("applicationModeAction%1").arg(option.second))->isChecked(),
                    "Switching Part tabs lost the chosen workspace");
            }
            create("assembly","assembly");
            auto* material=window.findChild<QAction*>("materialAction");
            auto* material_button=window.findChild<QToolButton*>("treematerialAction");
            check(material&&!material->isEnabled()&&material_button&&material_button->isVisible()&&
                !material_button->isEnabled(),"Assembly material action is not visibly disabled");
            const auto empty_assembly=assembly::AssemblyDocument::load(std::filesystem::u8path(directory.filePath("assembly.asmz").toStdString()));
            check(empty_assembly.document_units.at("Length")==length.toStdString()&&empty_assembly.document_units.at("Angle")=="rad","New document ignored configured units in favor of template units");
            check(!empty_assembly.serialized().contains("physical_parameters"),"New Assembly template retained material");
            check(!empty_assembly.user_parameters.contains("general_tolerance")&&!empty_assembly.user_parameters.contains("tolerancing"),"Drawing tolerances leaked into new Assembly parameters");
            auto* insert_menu=window.findChild<QMenu*>("insertComponentMenu");
            check(insert_menu,"Assembly insertion menu missing");
            insert_menu->aboutToShow();
            QAction* insert_skeleton=nullptr;
            for(auto* action:insert_menu->actions())if(action->objectName()=="insertSkeletonAction")insert_skeleton=action;
            check(insert_skeleton&&insert_skeleton->isEnabled(),"Insert Skeleton is unavailable in an empty Assembly");
            auto* insert_component=window.findChild<QAction*>("insertComponentAction");
            check(insert_component&&insert_component->isEnabled()&&!insert_component->icon().isNull(),"Insert Component is unavailable for a Skeleton");
            insert_component->trigger();flush();
            auto* picker=dynamic_cast<app::ComponentFileDialog*>(window.findChild<QDialog*>("componentFileDialog"));
            check(picker&&picker->isVisible(),"Insert Component did not open the internal file browser");
            picker->browser()->navigate(directory.path());
            picker->findChild<QTabWidget*>("fileManagerViews")->setCurrentIndex(1);flush();
            auto* files=picker->findChild<QTreeWidget*>("fileManagerFiles");
            QTreeWidgetItem* skeleton_file=nullptr;
            for(int i=0;i<files->topLevelItemCount();++i)
                if(files->topLevelItem(i)->data(0,Qt::UserRole).toString()==directory.filePath("reference_skeleton.prtz"))
                    skeleton_file=files->topLevelItem(i);
            check(skeleton_file&&!skeleton_file->isHidden(),"Created Skeleton is absent from the component browser");
            files->scrollToItem(skeleton_file);flush();
            const auto click=files->visualItemRect(skeleton_file).center();
            QMouseEvent press(QEvent::MouseButtonPress,click,files->viewport()->mapToGlobal(click),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            QMouseEvent release(QEvent::MouseButtonRelease,click,files->viewport()->mapToGlobal(click),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(files->viewport(),&press);QApplication::sendEvent(files->viewport(),&release);flush();
            check(picker->selected_file()==directory.filePath("reference_skeleton.prtz"),"Skeleton file selection failed");
            picker->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            app::ComponentPropertiesDialog* properties=nullptr;
            for(auto* candidate:window.findChildren<QDialog*>())if(auto* component=dynamic_cast<app::ComponentPropertiesDialog*>(candidate))properties=component;
            check(properties,"Skeleton insertion did not reuse component Properties");
            check(properties->findChild<QLabel*>("componentFileName")->text()=="reference_skeleton.prtz"&&
                !properties->findChild<QLineEdit*>("componentName"),"Component properties must show the immutable source filename");
            properties->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            auto* tree=window.findChild<QTreeWidget*>();
            auto* assembly_group=tree?zima::app::model_tree_root(tree):nullptr;
            check(assembly_group&&assembly_group->text(0)==tree_labels.value(QString::fromUtf8("Sestava"))&&
                assembly_group->toolTip(0)=="assembly.asmz","Assembly group label or filename tooltip is incorrect");
            check(assembly_group->childCount()>=3&&
                assembly_group->child(0)->data(0,Qt::UserRole+3)=="document-origin"&&
                assembly_group->child(1)->data(0,Qt::UserRole+3)=="document-sections"&&
                assembly_group->child(2)->text(0).startsWith("reference_skeleton.prtz"),
                "Skeleton must follow the Origin and Sections in the Assembly file");
            insert_menu->aboutToShow();
            for(auto* action:insert_menu->actions())if(action->objectName()=="insertSkeletonAction")
                check(!action->isEnabled(),"A second Skeleton insertion remained enabled");
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            const auto saved_assembly=assembly::AssemblyDocument::load(std::filesystem::u8path(directory.filePath("assembly.asmz").toStdString()));
            check(saved_assembly.components.size()==1&&assembly::is_skeleton(saved_assembly.components.front()),"Skeleton was lost on native reopen");

            window.findChild<QToolButton*>("documentKindButton")->click();flush();
            check_drawing(length=="in"?drawing::SheetFormat::AnsiA:drawing::SheetFormat::A4,"assembly");
            create("drawing","chosen-format",0,true);
            check_drawing(drawing::SheetFormat::A3,"chosen-format");
            #include "start_file_ui_verification.inc"
            check(window.close(),"New Document tests left unsaved changes");
        }
        {
            QTemporaryDir directory(QDir::current().filePath(
                QStringLiteral("build/new-document-naming-test-XXXXXX")));
            check(directory.isValid(),"Cannot create New Document naming test directory");
            QSettings config(directory.filePath("config.ini"),QSettings::IniFormat);
            for(const auto* key:{"Uppercase","RemoveDiacritics","ReplaceSpaces"})config.setValue(QString("DocumentNames/")+key,true);
            stage_factory(config);
            config.sync();
            app::AssemblyWorkspaceWindow window(directory.path());window.show();flush();
            for(const QString type:{"part","assembly"}) {
                window.findChild<QAction*>("newDocumentAction")->trigger();flush();
                auto* dialog=window.findChild<QDialog*>("newDocumentDialog");check(dialog,"Naming test dialog missing");
                dialog->findChild<QLineEdit*>("newDocumentFileName")->setText(QString::fromUtf8("Příruba čelní"));
                for(auto* radio:dialog->findChildren<QRadioButton*>())if(radio->property("documentType").toString()==type)radio->setChecked(true);
                if(type=="part")dialog->findChild<QComboBox*>("newDocumentPartMode")->setCurrentIndex(2);
                dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                check(!window.findChild<QDialog*>("newDocumentDialog"),"Naming policy rejected valid input");
                window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
                const auto path=directory.filePath(type=="part"?"PRIRUBA_CELNI_SKELETON.prtz":"PRIRUBA_CELNI.asmz");
                check(QFileInfo::exists(path),"GUI did not normalize the document filename");
                if(type=="part")check(window.findChild<QAction*>("featurePrototypeAction")->isEnabled(),"Renamed Skeleton template has no active modeling context");
            }
            check(window.close(),"Naming test left unsaved changes");
        }
        std::cout<<"New Document: factory templates, naming policy and localized options passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
