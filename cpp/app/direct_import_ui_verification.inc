// Exercise the real File/Import chooser, options window and queued import.
template<class Run,class Flush>
int verify_direct_import_routing(QApplication& application,AssemblyWorkspaceWindow& window,
        const std::filesystem::path& directory,Run run,Flush flush) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto wait_for_import=[&]{
        QElapsedTimer elapsed;elapsed.start();
        while(window.findChild<QTimer*>("documentImportTask")&&elapsed.elapsed()<120000){
            flush();QThread::msleep(3);
        }
        flush();
        check(!window.findChild<QTimer*>("documentImportTask"),"Timed out waiting for background import");
    };
    window.showMaximized();flush();
    kernel::OcctKernel engine;
    kernel::StepProduct part;part.definition_id="ui-import-part";part.name="UI import Part";
    part.body=test::profile_body(engine,{10,20,30});
    auto other=part;other.translation={50,0,0};
    kernel::StepProduct group;group.definition_id="ui-import-group";group.name="UI import Group";group.children={part,other};
    auto repeated=group;repeated.translation={0,70,0};repeated.rotation_degrees={0,0,90};
    kernel::StepProduct root;root.definition_id="ui-import-root";root.name="UI import Root";root.children={group,repeated};
    const auto stem="direct-import-ui-"+QUuid::createUuid().toString(QUuid::Id128).toStdString();
    const auto step=std::filesystem::absolute(directory/(stem+".step"));
    const auto iges=std::filesystem::absolute(directory/(stem+".iges"));
    engine.export_step(root,document::path_to_utf8(step));engine.export_iges(part,document::path_to_utf8(iges));
    auto* action=window.findChild<QAction*>("importDocumentAction");check(action,"Import menu missing");
    auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));check(view,"Import View missing");
    const auto command=[&](const char* name,commands::Json args=commands::Json::object()) {
        return run(QString::fromStdString(commands::Json{{"command",name},{"arguments",std::move(args)}}.dump())).data;
    };
    std::filesystem::path input;QString error;bool chosen=false,timed_out=false;
    QTimer chooser;chooser.setInterval(50);
    QObject::connect(&chooser,&QTimer::timeout,[&] {
        if(auto* file=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
            if(!chosen) {
                file->setDirectory(QString::fromStdString(document::path_to_utf8(input.parent_path())));
                file->selectFile(QString::fromStdString(document::path_to_utf8(input.filename())));
                chosen=true;return;
            }
            if(auto* field=file->findChild<QLineEdit*>("fileNameEdit"))field->setText(QString::fromStdString(document::path_to_utf8(input)));
            QMetaObject::invokeMethod(file,"accept",Qt::DirectConnection);
        } else if(auto* message=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            error=message->text();message->accept();
        }
    });
    QTimer timeout;timeout.setSingleShot(true);
    QObject::connect(&timeout,&QTimer::timeout,[&] {
        timed_out=true;if(auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget()))dialog->reject();
    });
    const auto open_options=[&] {
        chosen=false;timed_out=false;error.clear();chooser.start();timeout.start(10000);
        action->trigger();timeout.stop();flush();
        check(chosen&&!timed_out&&error.isEmpty(),"Import chooser failed");
        ImportOptionsDialog* options=nullptr;
        for(auto* candidate:window.findChildren<QDialog*>())
            if(auto* dialog=dynamic_cast<ImportOptionsDialog*>(candidate);dialog&&dialog->isVisible())options=dialog;
        check(options,"File/Import did not open its options");
        if(input==step||input==iges)check(options->mesh_deflection()==(input==step?1.0:0.1),
            "Wrong STEP or IGES display deflection in File/Import");
        auto* direct=options->template findChild<QCheckBox*>("importDirectComponents");
        check(direct&&direct->isVisible()&&!direct->isChecked(),"Direct insertion is not visible/default off for Assembly");
        return options;
    };
    if(const auto supplied=qEnvironmentVariable("ZIMA_VERIFY_INVALID_STEP_SOURCE");!supplied.isEmpty()) {
        input=std::filesystem::path(supplied.toStdU16String());
        check(std::filesystem::is_regular_file(input),"Invalid STEP fixture is missing");
        const auto expected=qEnvironmentVariableIntValue("ZIMA_VERIFY_INVALID_STEP_PART_COUNT");
        check(expected>1,"Specify the fixture's total Part count, including one invalid Part");
        const auto original_settings=ApplicationSettings::load(QDir::currentPath());
        const auto restore=qScopeGuard([&]{apply_application_translations(application,original_settings);});
        for(const auto* language:{"cs","en","de","fr","ru"}) {
            QTemporaryDir temporary;
            QSettings config(temporary.filePath("config.ini"),QSettings::IniFormat);
            config.setValue("Application/Language",language);
            config.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));config.sync();
            const auto settings=ApplicationSettings::load(temporary.path());
            apply_application_translations(application,settings);
            auto* options=new ImportOptionsDialog(QString::fromStdU16String(input.u16string()),.1,&window,true);
            options->show();flush();
            auto* invalid=options->template findChild<QCheckBox*>("importAllowInvalidStepGeometry");
            check(invalid&&invalid->isVisible()&&!invalid->isChecked()&&!options->allow_invalid_step_geometry(),
                "Invalid STEP option must be visible and default off");
            check(!invalid->text().isEmpty()&&invalid->text()==settings.qt_translations.value("Allow invalid STEP geometry")&&
                !invalid->toolTip().isEmpty()&&invalid->toolTip()==settings.qt_translations.value(
                    "Import readable shapes even when geometry validation fails. Invalid parts remain marked; physical properties are unavailable and some faces may not be displayed."),
                "Invalid STEP option or explanation is not localized");
            invalid->click();check(options->allow_invalid_step_geometry(),"Invalid STEP checkbox did not change its option");
            check(options->grab().save(QString::fromStdWString((directory/(std::string("invalid-step-options-")+language+".png")).wstring())),
                "Cannot capture invalid STEP option");
            options->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
        }
        apply_application_translations(application,original_settings);
        const auto reuse=qEnvironmentVariable("ZIMA_VERIFY_INVALID_STEP_REOPEN");
        for(bool allow:{false,true}) {
            if(!reuse.isEmpty()&&!allow)continue;
            const auto name=stem+(allow?"-invalid-allowed":"-invalid-rejected");
            const auto assembly_file=reuse.isEmpty()?directory/(name+".asmz"):std::filesystem::path(reuse.toStdU16String());
            if(reuse.isEmpty()) {
            run(QString::fromStdString("new assembly "+name));flush();
            auto* options=open_options();
            auto* invalid=options->template findChild<QCheckBox*>("importAllowInvalidStepGeometry");
            check(invalid&&!invalid->isChecked(),"Real import did not default invalid geometry off");
            invalid->click();options->buttons()->button(QDialogButtonBox::Cancel)->click();flush();chooser.stop();
            check(command("component.list").at("total")==0,"Cancel imported invalid STEP geometry");
            options=open_options();invalid=options->template findChild<QCheckBox*>("importAllowInvalidStepGeometry");
            check(invalid&&!invalid->isChecked(),"Cancelled invalid option leaked to the next import");
            options->template findChild<QCheckBox*>("importDirectComponents")->click();
            if(allow)invalid->click();
            options->buttons()->button(QDialogButtonBox::Ok)->click();flush();wait_for_import();chooser.stop();
            const auto rows=command("component.list").at("items");
            check(rows.size()==static_cast<std::size_t>(expected-(allow?0:1)),"GUI invalid STEP option lost or admitted a Part");
            check(allow?error.isEmpty():!error.isEmpty(),"Skipped invalid STEP warning does not follow the import policy");
            check(!view->mesh().triangles.empty(),"STEP import did not display readable geometry");
            command("undo");check(command("component.list").at("total")==0,"Invalid STEP import was not one Undo step");
            command("redo");check(command("component.list").at("items")==rows,"Invalid STEP Redo changed occurrence data");
            command("save");command("close");flush();
            }
            check(window.open_document_path(QString::fromStdU16String(assembly_file.u16string())),"Invalid STEP Assembly did not reopen");flush();
            const auto reopened=assembly::AssemblyDocument::load(assembly_file);
            const auto snapshots=reopened.occurrence_snapshot();
            std::size_t invalid_count{};
            std::filesystem::path invalid_part_file;std::string invalid_owner,invalid_path,diagnostic;
            for(const auto& occurrence:reopened.components) {
                auto source_file=occurrence.source_path;
                if(source_file.is_relative())source_file=assembly_file.parent_path()/source_file;
                std::vector<kernel::BodyResult> boundaries;
                const auto source_document=document::PartDocument::load(source_file,&boundaries);
                check(!boundaries.empty(),"Reopened imported Part lost its calculated boundary");
                const auto& result=boundaries.back();
                check(result.invalid_imported_geometry==occurrence.calculated_source.get().invalid_imported_geometry,
                    "Assembly source lost the Part's invalid geometry flag");
                const auto snapshot=std::ranges::find(snapshots,occurrence.occurrence_id,&assembly::OccurrenceSnapshot::occurrence_id);
                check(snapshot!=snapshots.end()&&snapshot->invalid_imported_geometry==result.invalid_imported_geometry,
                    "Assembly hierarchy lost the source validity diagnostic");
                if(!result.invalid_imported_geometry)continue;
                ++invalid_count;invalid_part_file=source_file;
                invalid_path=assembly::InstancePath{}.child(occurrence.occurrence_id).encoded();
                check(!result.physical_properties_current&&!result.mesh.triangles.empty()&&!result.calculation_errors.empty(),
                    "Native reopen lost invalid STEP diagnostics, display geometry or unavailable physical state");
                invalid_owner=result.calculation_errors.begin()->first;diagnostic=result.calculation_errors.begin()->second;
                const auto* imported=source_document.find_container(invalid_owner);
                check(imported&&imported->imported_step.allow_invalid_geometry,"Native Part lost explicit invalid import permission");
                auto properties=result;bool rejected=false;
                try {engine.ensure_body_properties(properties);} catch(const std::invalid_argument& failure) {
                    rejected=std::string_view(failure.what())=="Physical properties are unavailable for invalid imported geometry.";
                }
                check(rejected&&!properties.physical_properties_current,"Invalid STEP physical analysis was accepted");
                workspace::Workspace trial;trial.add_part(source_document,boundaries,source_file);trial.activate(source_document.document_id);
                const auto before=trial.open_part(source_document.document_id)->session.document().serialized();
                const auto revision=trial.open_part(source_document.document_id)->session.revision();
                auto draft=source_document;auto added=test::rectangular_feature(draft,{2,3,4});
                const auto sketch=draft.sketches.back();
                for(const auto mode:{document::CombineMode::Add,document::CombineMode::Subtract}) {
                    added.combine_mode=mode;rejected=false;
                    // The Properties session owns first-failure privacy.
                    // Bare native commands can retain unresolved definitions.
                    workspace::ModelingConfirmation confirmation;
                    workspace::ModelingConfirmationAttempt attempt(confirmation,trial,source_document.document_id);
                    std::string rejection;
                    try {workspace::commit_profile(trial,engine,source_document.document_id,added,
                        workspace::ProfileEditMode::Create,sketch,workspace::ProfileFailurePolicy::KeepDefinition);}
                    catch(const std::exception& failure) {rejection=failure.what();rejected=rejection=="Modeling requires valid imported geometry.";}
                    if(!rejected)throw std::runtime_error("Invalid STEP material rejection mode="+
                        std::to_string(static_cast<int>(mode))+" actual="+rejection);
                    check(rejected&&attempt.failed()&&!confirmation.failure().empty()&&
                        trial.open_part(source_document.document_id)->session.revision()==revision&&
                        trial.open_part(source_document.document_id)->session.document().serialized()==before,
                        "Material operation on invalid STEP was accepted or changed native history");
                }
            }
            check(invalid_count==(allow?1u:0u),"Reopen did not preserve the invalid Part count");
            std::cout<<"Invalid STEP GUI allow="<<allow<<(reuse.isEmpty()?": Cancel/OK/Undo/Redo, ":": reused native fixture, ")
                <<"reopened validity, diagnostics and material rejection passed"<<std::endl;
            if(allow) {
                auto* tree=window.findChild<QTreeWidget*>("documentTree");check(tree,"Imported Assembly Tree missing");
                QTreeWidgetItem* occurrence_row{};
                for(QTreeWidgetItemIterator it(tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole+3)=="part-occurrence"&&(*it)->data(0,Qt::UserRole+1).toString().toStdString()==invalid_path)occurrence_row=*it;
                check(occurrence_row&&occurrence_row->toolTip(0).contains(QObject::tr(diagnostic.c_str())),
                    "Reopened invalid STEP occurrence has no visible Assembly diagnostic");
                check(window.open_document_path(QString::fromStdU16String(invalid_part_file.u16string())),"Invalid STEP source Part did not open");flush();
                QTreeWidgetItem* feature_row{};
                for(QTreeWidgetItemIterator it(tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole+3)=="part-container"&&(*it)->data(0,Qt::UserRole).toString().toStdString()==invalid_owner)feature_row=*it;
                check(feature_row&&feature_row->toolTip(0)==QObject::tr(diagnostic.c_str()),"Invalid STEP source feature is not marked after reopening");
                command("close");flush();
                for(const auto* language:{"cs","en","de","fr","ru"}) {
                    QTemporaryDir temporary;
                    QSettings config(temporary.filePath("config.ini"),QSettings::IniFormat);
                    config.setValue("Application/Language",language);
                    config.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));config.sync();
                    const auto settings=ApplicationSettings::load(temporary.path());
                    apply_application_translations(application,settings);
                    AssemblyWorkspaceWindow localized_window(QString::fromStdWString(directory.wstring()),temporary.path());
                    localized_window.showMaximized();
                    check(localized_window.open_document_path(QString::fromStdU16String(assembly_file.u16string())),
                        "Localized invalid Assembly cannot reopen");flush();
                    auto* localized_tree=localized_window.findChild<QTreeWidget*>("documentTree");
                    check(localized_tree,"Localized invalid Assembly Tree missing");
                    QTreeWidgetItem* localized_row{};
                    for(QTreeWidgetItemIterator it(localized_tree);*it;++it)
                        if((*it)->data(0,Qt::UserRole+3)=="part-occurrence"&&
                            (*it)->data(0,Qt::UserRole+1).toString().toStdString()==invalid_path)localized_row=*it;
                    check(localized_row&&localized_row->text(0).endsWith(settings.qt_translations.value(" [invalid geometry]"))&&
                        localized_row->toolTip(0).contains(settings.qt_translations.value(QString::fromStdString(diagnostic))),
                        "Invalid Assembly diagnostic is not localized");
                    localized_tree->expandAll();flush();
                    check(localized_tree->grab().save(QString::fromStdWString((directory/(std::string("invalid-step-tree-")+language+".png")).wstring())),
                        "Cannot capture invalid Assembly Tree");
                    check(localized_window.execute_console_command("close").ok,"Localized invalid Assembly did not close cleanly");flush();
                }
                apply_application_translations(application,original_settings);
            }
            command("close");flush();
        }
        return 0;
    }
    using Phase=kernel::StepImportProgress::Phase;
    for(auto phase:{Phase::Geometry,Phase::Parts,Phase::Bodies,Phase::Writing}){
        const auto text=workspace_detail::step_import_status({phase,42,170});
        check(text.contains("42/170")&&!text.contains('%'),"Incorrect STEP phase counters");
    }
    const auto externalFixture=qEnvironmentVariable("ZIMA_VERIFY_EXTERNAL_STEP_DIRECTORY");
    if(externalFixture.isEmpty())for(bool use_iges:{false,true}) {
        input=use_iges?iges:step;
        std::optional<kernel::ViewerMesh> wrapped;
        for(bool direct:{false,true}) {
            const auto name=stem+(use_iges?"-iges":"-step")+(direct?"-direct":"-wrapped");
            run(QString::fromStdString("new assembly "+name));flush();
            auto* options=open_options();
            options->template findChild<QCheckBox*>("importDirectComponents")->click();
            options->buttons()->button(QDialogButtonBox::Cancel)->click();flush();chooser.stop();
            check(command("component.list").at("total")==0,"Cancelled import inserted components");
            if(!use_iges && !direct) {
                options=open_options();
                bool requested=false;
                QTimer interrupt;
                QObject::connect(&interrupt,&QTimer::timeout,[&] {
                    auto* cancel=window.findChild<QPushButton*>("stepImportCancel");
                    if(!cancel || !cancel->isEnabled())return;
                    interrupt.stop();
                    const auto point=cancel->rect().center();
                    for(auto event:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                        QMouseEvent click(event,point,cancel->mapToGlobal(point),Qt::LeftButton,
                            event==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                        QApplication::sendEvent(cancel,&click);
                    }
                    auto* bar=window.findChild<QProgressBar*>("tabImportProgressBar");
                    requested=!cancel->isEnabled()&&cancel->text()==QObject::tr("Cancelling STEP import…")
                        &&bar&&bar->format().contains(QString::fromStdString(stem))
                        &&bar->toolTip().contains(QString::fromStdString(stem))
                        &&bar->toolTip()!=QObject::tr("Importuji %1…").arg(QFileInfo(QString::fromStdU16String(step.u16string())).fileName());
                });
                interrupt.start(1);
                options->buttons()->button(QDialogButtonBox::Ok)->click();flush();wait_for_import();chooser.stop();interrupt.stop();
                check(requested&&error.isEmpty()&&!window.findChild<QPushButton*>("stepImportCancel")
                        &&command("component.list").at("total")==0,"STEP Cancel did not discard the running import");
            }
            options=open_options();
            if(direct)options->template findChild<QCheckBox*>("importDirectComponents")->click();
            options->buttons()->button(QDialogButtonBox::Ok)->click();flush();wait_for_import();chooser.stop();
            check(error.isEmpty(),"Accepted import reported an error");
            const auto rows=command("component.list").at("items");
            check(rows.size()==(direct&&!use_iges?2u:1u),"GUI import option did not reach the native insertion path");
            if(!use_iges)for(const auto& row:rows)
                check(row.at("kind")=="assembly"&&row.at("child_count")==2,"GUI import flattened the inner hierarchy");
            check(!view->mesh().triangles.empty(),"GUI import did not present material");
            if(!direct)wrapped=view->mesh();
            else {
                const auto& actual=view->mesh();check(wrapped&&actual.triangles.size()==wrapped->triangles.size(),"Direct GUI import lost material");
                for(std::size_t n=0;n<actual.triangles.size();++n) {
                    const auto& a=actual.vertices[actual.triangles[n]];const auto& b=wrapped->vertices[wrapped->triangles[n]];
                    check(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<1e-8,"Direct GUI import changed occurrence transforms");
                }
            }
            command("undo");check(command("component.list").at("total")==0,"GUI import was not one Undo step");
            command("redo");check(command("component.list").at("items")==rows,"GUI import Redo changed occurrence data");
            if(!use_iges) {
                // Both levels above a wrapped STEP Part are already resident.
                // Only an explicit Open should give a background source a tab.
                auto* tree=window.findChild<QTreeWidget*>("documentTree");
                auto* bar=window.findChild<QTabBar*>("documentTabs");
                check(tree&&bar&&bar->count()==1,"Import opened intermediate document tabs");
                const auto top=bar->tabData(bar->currentIndex());
                QTreeWidgetItem* row=nullptr;
                for(QTreeWidgetItemIterator it(tree);*it;++it) {
                    if((*it)->data(0,Qt::UserRole+3)=="part-occurrence"){row=*it;break;}
                }
                check(row,"Missing nested STEP occurrence");
                const auto picked=assembly::InstancePath::decode(row->data(0,Qt::UserRole+1).toString().toStdString());
                check(picked.occurrence_ids.size()==(direct?2u:3u),"STEP test did not reach nested Part");
                for(auto* p=row->parent();p;p=p->parent())p->setExpanded(true);
                tree->setCurrentItem(row);tree->scrollToItem(row);flush();
                bool invoked=false;
                QTimer::singleShot(0,&window,[&]{
                    auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());
                    if(!menu)return;
                    for(auto* action:menu->actions())if(action->objectName()=="openComponentSourceAction") {
                        invoked=true;menu->setActiveAction(action);
                        QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                        QApplication::sendEvent(menu,&enter);return;
                    }
                    menu->close();
                });
                tree->customContextMenuRequested(tree->visualItemRect(row).center());flush();
                check(invoked&&bar->count()==2&&bar->tabData(bar->currentIndex())!=top&&
                    command("sketch.list").contains("items"),"Tree Open promoted a STEP ancestor instead of only the Part");
                bar->setCurrentIndex(0);flush();
                check(bar->tabData(bar->currentIndex())==top&&bar->count()==2,"Lost root tab on return from STEP Part");
                command("regenerate");flush();
                check(bar->count()==2&&command("component.list").at("items")==rows,"Regenerate changed STEP instance paths or tabs");
                bar->tabCloseRequested(1);flush();
                check(bar->count()==1&&bar->tabData(0)==top,"Closed STEP Part left ancestor tabs");
            }
            command("save");command("close");flush();
            check(window.open_document_path(QString::fromStdString(document::path_to_utf8(directory/(name+".asmz")))) ,"Imported Assembly cannot reopen");
            flush();check(command("component.list").at("items")==rows,"Native reopen changed imported occurrence data");
            command("close");flush();
            std::cout<<"Import routing "<<(use_iges?"IGES":"STEP")<<" direct="<<direct<<" Cancel/OK/Undo/Redo/reopen passed\n";
        }
    }
    QStringList formats{"step","iges"};
    if(!externalFixture.isEmpty()) {
        if(QFileInfo::exists(QDir(externalFixture).filePath("plate.blend")))formats={"blend"};
        else formats={"sc","mitcad"};
        for(auto suffix:formats) {
            const auto dest=QString::fromStdString(document::path_to_utf8(directory/(stem+"."+suffix.toStdString())));
            check(QFile::copy(QDir(externalFixture).filePath("plate."+suffix),dest),"Missing native design fixture");
        }
    }
    // Opening from Files must never transfer into the previously active document.
    auto* filesAction=window.findChild<QAction*>("newFileManagerTabAction");
    auto* tabs=window.findChild<QTabBar*>("documentTabs");
    check(filesAction&&tabs,"File Manager action missing");
    filesAction->trigger();flush();
    auto* stack=window.findChild<QStackedWidget*>("fileManagerStack");
    auto* page=dynamic_cast<FileManagerTab*>(stack->currentWidget());
    check(page,"File Manager page missing");
    page->navigate(QString::fromStdString(document::path_to_utf8(directory)));flush();
    auto* items=page->findChild<QTreeWidget*>("fileManagerFiles");
    const auto filesId=tabs->tabData(tabs->currentIndex());
    for(const auto& suffix:formats)for(bool assembly:{false,true}) {
        const bool useIges=suffix=="iges";
        for(int i=0;i<tabs->count();++i)if(tabs->tabData(i)==filesId){tabs->setCurrentIndex(i);break;}
        flush();
        const auto count=tabs->count();
        const auto name=QString::fromStdString(stem)+"-file-"+suffix+(assembly?"-assembly":"-part");
        const auto rows=items->findItems(QString::fromStdString(stem)+"."+suffix,Qt::MatchExactly,0);
        check(rows.size()==1&&!rows.front()->isHidden(),"Exchange input missing from Files");
        const auto choose=[&](int cancel) {
            items->itemDoubleClicked(rows.front(),0);flush();
            auto* target=window.findChild<QDialog*>("fileManagerImportTarget");
            check(target&&target->isVisible()&&target->windowType()==Qt::SubWindow,"Import target prompt missing");
            target->findChild<QRadioButton*>(assembly?"importAsAssembly":"importAsPart")->click();
            target->findChild<QLineEdit*>("importTargetName")->setText(name);
            target->findChild<QDialogButtonBox*>()->button(cancel==1?QDialogButtonBox::Cancel:QDialogButtonBox::Ok)->click();
            flush();
            check(tabs->count()==count,"Target selection created a blank tab");
            if(cancel==1)return;
            ImportOptionsDialog* options=nullptr;
            for(auto* candidate:window.findChildren<QDialog*>())
                if(auto* d=dynamic_cast<ImportOptionsDialog*>(candidate);d&&d->isVisible())options=d;
            check(options&&bool(options->template findChild<QCheckBox*>("importDirectComponents"))==assembly,
                "Files bypassed the ordinary import settings");
            if(!externalFixture.isEmpty()){
                auto* format=options->template findChild<QLabel*>("importFormat");
                check(format&&format->text()==(suffix=="blend"?"Blender → STEP":suffix=="sc"?"SolidCraft → STEP":"MitCad → STEP")&&
                    options->template findChild<QCheckBox*>("importAllowInvalidStepGeometry"),"Wrong bridge options");
            }
            check(options->mesh_deflection()==(useIges?0.1:1.0),"Wrong STEP or IGES display deflection in Files");
            options->buttons()->button(cancel?QDialogButtonBox::Cancel:QDialogButtonBox::Ok)->click();flush();
        };
        choose(1);choose(2);
        check(tabs->count()==count&&tabs->tabData(tabs->currentIndex())==filesId,"Cancelling exchange open changed tabs");
        error.clear();chooser.start();choose(0);
        const auto targetTab=tabs->tabData(tabs->currentIndex());
        check(targetTab!=filesId&&window.findChild<QTimer*>("documentImportTask"),"No independently loading tab");
        auto* bar=window.findChild<QProgressBar*>("tabImportProgressBar");
        check(tabs->currentIndex()==tabs->count()-1&&bar&&bar->isVisible()&&
              bar->parentWidget()->property("operationBubble").toBool()&&
              bar->minimum()==0&&bar->maximum()==0&&bar->format().contains(QString::fromStdString(stem)),
              "Import did not append its tab with a named busy indicator");
        if(const auto out=qEnvironmentVariable("ZIMA_VERIFY_BUBBLE_CAPTURE");!out.isEmpty())
            check(bar->parentWidget()->grab().save(out+"/"+suffix+".png"),"Cannot capture import bubble");
        for(int i=0;i<tabs->count();++i)if(tabs->tabData(i)==filesId){tabs->setCurrentIndex(i);break;}
        flush();
        check(stack->isVisible()&&tabs->tabData(tabs->currentIndex())==filesId,"Loading blocked tab switching");
        wait_for_import();chooser.stop();
        check(!window.findChild<QProgressBar*>("tabImportProgressBar"),"Import progress survived completion");
        check(tabs->tabData(tabs->currentIndex())==filesId,"Import stole the current tab");
        for(int i=0;i<tabs->count();++i)if(tabs->tabData(i)==targetTab){tabs->setCurrentIndex(i);break;}
        flush();
        if(!error.isEmpty()||tabs->count()<=count||view->mesh().triangles.empty())
            std::cerr<<"Files "<<name.toStdString()<<" error="<<error.toStdString()<<" tabs="<<tabs->count()
                     <<" previous="<<count<<" mesh="<<view->mesh().triangles.size()<<" active="
                     <<tabs->tabText(tabs->currentIndex()).toStdString()<<"\n";
        check(error.isEmpty()&&tabs->count()>count&&!view->mesh().triangles.empty(),"No model after Files import");
        if(assembly)check(command("component.list").at("total")==1,"Assembly did not receive imported component");
        command("save");flush();
        const auto saved=directory/(name.toStdString()+(assembly?".asmz":".prtz"));
        check(std::filesystem::is_regular_file(saved),"Wrong new exchange target path or type");
        command("close");flush();
        check(window.open_document_path(QString::fromStdString(document::path_to_utf8(saved))),"Cannot reopen Files import");
        flush();check(!view->mesh().triangles.empty(),"Reopened Files import is empty");
        command("close");flush();
        std::cout<<"Files import "<<name.toStdString()<<" target/options Cancel, OK, save and reopen passed\n";
    }
    return 0;
}
