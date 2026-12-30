#include "file_manager_material_verification.inc"
#include "component_browser_ui_verification.inc"

int verify_file_manager_workspace(QApplication& application) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto check_window_menu=[&](zima::app::AssemblyWorkspaceWindow& host){
        auto* tabs=host.findChild<QTabBar*>("documentTabs");
        auto* menu=host.findChild<QMenu*>("windowMenu");
        check(tabs&&menu,"Window menu or tabs are missing");
        host.raise();host.activateWindow();flush();
        auto* bar=host.menuBar();const QPoint point=bar->actionGeometry(menu->menuAction()).center();
        QMouseEvent press(QEvent::MouseButtonPress,point,bar->mapToGlobal(point),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(bar,&press);
        QMouseEvent release(QEvent::MouseButtonRelease,point,bar->mapToGlobal(point),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(bar,&release);flush();
        check(menu->isVisible(),"Clicking Window did not open its menu");
        auto actions=menu->actions();
        actions.removeIf([](QAction* item){return item->isSeparator()||item->objectName()=="showInOtherWindowAction";});
        if(tabs->count()==0){check(actions.size()==1&&!actions.front()->isEnabled(),"Empty Window menu is not disabled");menu->hide();return;}
        check(actions.size()==tabs->count(),"Window menu does not list every native and utility tab");
        for(int index=0;index<tabs->count();++index){
            check(actions[index]->isCheckable()&&actions[index]->isChecked()==(index==tabs->currentIndex()),"Window menu active checkmark is incorrect");
            auto* marker=tabs->tabButton(index,QTabBar::RightSide)->findChild<QLabel*>("documentTabDirtyMarker");
            const auto title=tabs->tabText(index).isEmpty()?tabs->tabToolTip(index):tabs->tabText(index);
            check(marker&&!title.isEmpty()&&actions[index]->text()==title+(marker->text().isEmpty()?QString{}:QStringLiteral(" *")),
                "Window menu title or unsaved marker differs from its tab");
        }
        std::vector<QVariant> ids;for(int index=0;index<tabs->count();++index)ids.push_back(tabs->tabData(index));
        menu->hide();bar->setActiveAction(nullptr);
        for(int index=0;index<actions.size();++index){actions[index]->trigger();flush();check(tabs->tabData(tabs->currentIndex())==ids[index],"Window menu selected the wrong tab");}
    };
    const auto close_with_f10=[&](zima::app::AssemblyWorkspaceWindow& host){
        auto* close=host.findChild<QAction*>("closeDocumentAction");
        check(close&&close->shortcuts().contains(QKeySequence(Qt::Key_F10))&&
            close->shortcuts().contains(QKeySequence(Qt::Key_F9))&&close->shortcuts().contains(QKeySequence::Close),
            "Close does not retain F10, F9 and the standard shortcut");
        check(close->isEnabled(),"Close is disabled for the active native or utility tab");
        host.raise();host.activateWindow();host.setFocus();flush();
        QKeyEvent press(QEvent::KeyPress,Qt::Key_F10,Qt::NoModifier);QApplication::sendEvent(&host,&press);
        QKeyEvent release(QEvent::KeyRelease,Qt::Key_F10,Qt::NoModifier);QApplication::sendEvent(&host,&release);flush();
    };
    const auto choose_document=[&](zima::app::AssemblyWorkspaceWindow& host,const QString& selected){
        bool dialog_seen=false,dialog_contract=false;QTimer chooser;chooser.setInterval(20);
        QObject::connect(&chooser,&QTimer::timeout,&host,[&]{
            auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());if(!dialog)return;
            dialog_seen=true;const QString filters=dialog->nameFilters().join(';');
            dialog_contract=dialog->testOption(QFileDialog::DontUseNativeDialog)&&dialog->fileMode()==QFileDialog::ExistingFile;
            for(const auto* extension:{"*.prtz","*.asmz","*.drwz","*.frmz","*.tblz","*.symz"})dialog_contract=dialog_contract&&filters.contains(extension);
            chooser.stop();if(selected.isEmpty())dialog->reject();else{dialog->selectFile(selected);if(auto* name=dialog->findChild<QLineEdit*>("fileNameEdit"))name->setText(selected);QMetaObject::invokeMethod(dialog,"accept",Qt::DirectConnection);}
        });
        chooser.start();host.findChild<QAction*>("openDocumentAction")->trigger();chooser.stop();flush();
        check(dialog_seen&&dialog_contract,"File Open did not use the existing localized native-document chooser");
    };
    try {
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PDM_RENDER")){
            const QDir folder(qEnvironmentVariable("ZIMA_VERIFY_PDM_RENDER"));
            const auto paths=folder.entryInfoList({"*.prtz","*.asmz"},QDir::Files|QDir::NoSymLinks);
            check(!paths.isEmpty(),"Missing PDM rendering fixtures");
            for(const auto& item:paths){
                const auto path=item.absoluteFilePath();
                zima::app::AssemblyWorkspaceWindow window(folder.absolutePath());
                window.resize(1152,890);window.show();flush();
                check(window.open_document_path(path),"PDM fixture did not open");
                flush();
                auto* view=dynamic_cast<zima::viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));
                check(view,"Missing PDM model view");
                for(const auto kind:{zima::viewer::ReferenceVisibility::Origins,zima::viewer::ReferenceVisibility::Planes,
                    zima::viewer::ReferenceVisibility::Sketches,zima::viewer::ReferenceVisibility::Dimensions})
                    view->set_reference_visibility(kind,false);
                view->clear_selection();
                view->set_display_mode(zima::viewer::DisplayMode::ShadedWithEdges);
                view->fit_all();
                for(auto* animation:view->findChildren<QVariantAnimation*>())animation->setCurrentTime(animation->duration());
                flush();
                auto preview=zima::app::compact_thumbnail_image(view->grabFramebuffer()).scaled(320,240,Qt::KeepAspectRatio,Qt::SmoothTransformation);
                check(!preview.isNull()&&zima::app::mark_pdm_thumbnail(preview,path),"Invalid PDM thumbnail or workspace");
                const auto output=zima::app::document_thumbnail_path(path);
                check(QDir().mkpath(QFileInfo(output).absolutePath())&&!QFileInfo::exists(output)&&preview.save(output,"PNG"),
                      "Could not capture fresh PDM fixture thumbnail");
            }
            std::cout<<"PDM fixture captures "<<paths.size()<<'\n';return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PDM_LAB")){
            QTemporaryDir fixture;
            check(fixture.isValid(),"Missing PDM test workspace");
            zima::app::ApplicationSettings settings;
            settings.language="cs";
            zima::app::FileManagerTab manager(settings,fixture.path());
            manager.resize(1600,900);
            manager.show();
            auto* tabs=manager.findChild<QTabWidget*>("fileManagerViews");
            auto* panel=manager.findChild<QWebEngineView*>("pdmLab");
            check(tabs&&panel&&tabs->indexOf(panel)==2&&!panel->property("pdmStarted").toBool(),"Missing or eager PDM tab");
            tabs->setCurrentWidget(panel);
            QElapsedTimer timer;timer.start();
            while(timer.elapsed()<20000&&!panel->property("pdmReady").toBool()) {
                application.processEvents(QEventLoop::AllEvents,50);QThread::msleep(10);
            }
            check(panel->property("pdmReady").toBool(),"PDM page failed to load a project");
            timer.restart();while(timer.elapsed()<700){flush();QThread::msleep(10);}
            const auto screenshot=qEnvironmentVariable("ZIMA_VERIFY_PDM_LAB");
            const auto closed=manager.grab().toImage();
            check(closed.save(screenshot),"Missing PDM screenshot");
            // A native select popup can leave a white window outside the list on Windows.
            // Exercise the real WebEngine input path and check that all choices are in-page.
            const auto script=[&](const QString& code){
                QVariant result;
                QEventLoop loop;
                panel->page()->runJavaScript(code,[&](const QVariant& value){result=value;loop.quit();});
                loop.exec();
                return result;
            };
            const auto center=script(QStringLiteral(
                "(()=>{const r=document.getElementById('profile').getBoundingClientRect();"
                "return [r.x+r.width/2,r.y+r.height/2]})()")).toList();
            auto* input=panel->focusProxy();
            check(input&&center.size()==2,"PDM profile control missing");
            const QPoint position(center[0].toInt(),center[1].toInt());
            for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
                QMouseEvent click(type,position,input->mapToGlobal(position),Qt::LeftButton,
                                  type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(input,&click);
            }
            const auto wait_for=[&](const QString& condition){
                timer.restart();
                do{flush();if(script(condition).toBool())return true;QThread::msleep(10);}while(timer.elapsed()<3000);
                return false;
            };
            check(wait_for(QStringLiteral(
                "(()=>{const p=document.getElementById('profile');"
                "if(!p.matches(':open') || p.options.length!==4)return false;"
                "return [...p.options].every(o=>{const r=o.getBoundingClientRect();"
                "return r.height>0 && r.width>0 && r.left>=0 && r.right<=innerWidth && "
                "r.top>=0 && r.bottom<=innerHeight && document.elementFromPoint(r.x+8,r.y+8)===o})})()")),
                "PDM profile choices not visible inside the page");
            // WebEngine can acknowledge the click before the compositor publishes a frame.
            const auto bounds=script(QStringLiteral(
                "(()=>{const r=document.getElementById('profile').options[0].getBoundingClientRect();"
                "return [r.x,r.y,r.width,r.height]})()")).toList();
            check(bounds.size()==4,"Missing first PDM profile row");
            const auto origin=panel->mapTo(&manager,QPoint{});
            const auto scale=closed.devicePixelRatio();
            const QRect first_row(qRound((origin.x()+bounds[0].toDouble())*scale),
                                  qRound((origin.y()+bounds[1].toDouble())*scale),
                                  qRound(bounds[2].toDouble()*scale),qRound(bounds[3].toDouble()*scale));
            const auto before=closed.copy(first_row);
            QImage opened;
            timer.restart();
            do{
                QThread::msleep(30);flush();
                opened=manager.grab().toImage();
                if(opened.copy(first_row)!=before)break;
            }while(timer.elapsed()<3000);
            check(opened.copy(first_row)!=before,"PDM profile menu did not paint");
            const QFileInfo target(screenshot);
            check(opened.save(target.dir().filePath(target.completeBaseName()+"-profile.png")),
                  "Missing open PDM profile screenshot");
            for(auto type:{QEvent::KeyPress,QEvent::KeyRelease}){
                QKeyEvent escape(type,Qt::Key_Escape,Qt::NoModifier);
                QApplication::sendEvent(input,&escape);
            }
            check(wait_for(QStringLiteral("!document.querySelector('select:open') && document.getElementById('profile').value==='eva'")),
                  "Escape did not dismiss the PDM profile list without changing identity");
            panel->page()->runJavaScript(QStringLiteral("document.querySelector('footer a.path').click()"));
            timer.restart();
            while(timer.elapsed()<5000&&tabs->currentWidget()==panel){flush();QThread::msleep(10);}
            const auto work=QFileInfo(QDir(zima::app::pdm_preview_home()).filePath("work/eva")).canonicalFilePath();
            check(!work.isEmpty()&&QFileInfo(manager.current_directory()).canonicalFilePath().startsWith(work+'/'),
                  "PDM did not open the project working copy");
            check(tabs->currentIndex()==1&&!panel->isVisible(),"Files did not recover after PDM");
            std::cout<<"PDM project and Files tab passed\n";return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_COMPONENT_BROWSER_ONLY")){verify_component_browser_workspace(application);return 0;}
        const QString performance_source=qEnvironmentVariable("ZIMA_FILE_MANAGER_PERFORMANCE_SOURCE");
        if(!performance_source.isEmpty()){
            QTemporaryDir fixture(QDir::current().filePath(
                QStringLiteral("file-manager-performance-XXXXXX")));
            check(fixture.isValid(),"Cannot create performance fixture");
            const QString copied=fixture.filePath(QFileInfo(performance_source).fileName());check(QFile::copy(performance_source,copied),"Cannot isolate performance document");
            QSettings config(fixture.filePath("config.ini"),QSettings::IniFormat);config.setValue("Paths/WorkingDirectory",fixture.path());config.sync();
            // Columns are explicitly configured per directory. The old
            // benchmark assumed the mirrored list was inferred on first open.
            const auto baseline=zima::document::read_native_user_parameters(std::filesystem::path(copied.toStdU16String()));
            QStringList columns;
            for(const auto& key:baseline.order)columns.push_back(QString::fromStdString(key));
            check(QDir().mkpath(fixture.filePath("0000-index")),"Cannot create metadata fixture");
            {
                QSettings schema(fixture.filePath("0000-index/metadata.ini"),QSettings::IniFormat);
                schema.setValue("Directory/Version",3);
                schema.setValue("Directory/Parameters",columns.join(','));
                schema.sync();
            }
            zima::app::AssemblyWorkspaceWindow host(fixture.path(),fixture.path());host.resize(1366,768);host.show();flush();
            QElapsedTimer timer;timer.start();host.findChild<QAction*>("newFileManagerTabAction")->trigger();flush();const auto first_ms=timer.elapsed();
            auto* stack=host.findChild<QStackedWidget*>("fileManagerStack");auto* manager=dynamic_cast<zima::app::FileManagerTab*>(stack->currentWidget());check(manager,"Performance File Manager missing");
            timer.restart();const auto parameters=manager->native_parameters_requested(copied);const auto read_ms=timer.elapsed();check(parameters.error.isEmpty()&&!parameters.order.isEmpty(),"Performance metadata read failed");
            QSettings mirror(fixture.filePath("0000-index/metadata.ini"),QSettings::IniFormat);const auto stem=QFileInfo(copied).completeBaseName();
            check(mirror.value("Directory/Version").toInt()==3&&mirror.value("Directory/Parameters").toString().split(',')==parameters.order&&parameters.order==columns&&mirror.value("Files/"+stem+"/Provider").toString()=="zima-cad","Saved native parameters are not discoverable by independent metadata readers");
            for(auto it=parameters.values.cbegin();it!=parameters.values.cend();++it)check(mirror.value("Parts/"+stem+QLatin1Char('/')+it.key()).toString()==it.value(),"Saved shared native parameter was not mirrored");
            for(auto it=parameters.localized_values.cbegin();it!=parameters.localized_values.cend();++it)for(auto language=it->cbegin();language!=it->cend();++language)check(mirror.value("Parts/"+stem+QLatin1Char('/')+it.key()+(language.key().isEmpty()?QString{}:QLatin1Char('/')+language.key())).toString()==language.value(),"Saved localized native parameter was not mirrored");
            if(qEnvironmentVariableIsSet("ZIMA_FILE_MANAGER_COMPARE_FULL_METADATA")){
                const auto full=zima::document::PartDocument::load(std::filesystem::u8path(copied.toStdString()));
                check(parameters.order.size()==full.user_parameter_order.size(),"Large metadata order changed");
                for(int index=0;index<parameters.order.size();++index)check(parameters.order[index].toStdString()==full.user_parameter_order[index],"Large metadata order changed");
                for(const auto& [key,value]:full.user_parameters)check(parameters.values.value(QString::fromStdString(key)).toStdString()==value,"Large shared parameter changed");
                for(const auto& [key,values]:full.user_parameter_values)for(const auto& [language,value]:values)check(parameters.localized_values.value(QString::fromStdString(key)).value(QString::fromStdString(language)).toStdString()==value,"Large localized parameter changed");
            }
            timer.restart();manager->navigate(fixture.path(),false);flush();const auto warm_ms=timer.elapsed();
            std::cout<<"FILE_MANAGER_PERFORMANCE bytes="<<QFileInfo(copied).size()<<" first_ms="<<first_ms<<" native_read_ms="<<read_ms<<" warm_ms="<<warm_ms<<" parameters="<<parameters.order.size()<<'\n';
            host.close();return 0;
        }
        // Exercise the real metadata provider, protected library policy,
        // stable Family selection and the same Save As action as the toolbar.
        const auto example=QDir::current().filePath(QStringLiteral(
            "config/lib/02-ENGINEERING-TABLES/12-PIPES-VALVES/01-HEATING/04-GASKETS/GSK-EN1514-1-IBC-PN16-generated.prtz"));
        if(QFileInfo::exists(example)) {
            QTemporaryDir fixture(QDir::current().filePath("catalogue-ui-XXXXXX"));
            check(fixture.isValid(),"Cannot create catalogue fixture");
            const auto library=fixture.filePath("library");
            const auto project=fixture.filePath("project");
            check(QDir().mkpath(library)&&QDir().mkpath(project),"Cannot create private catalogue folders");
            const auto source=QDir(library).filePath("gasket-generated.prtz");
            check(QFile::copy(example,source),"Cannot isolate catalogue model");
            const auto bytes=[](const QString& name){
                QFile file(name);
                if(!file.open(QIODevice::ReadOnly))throw std::runtime_error("Cannot read isolated file");
                return file.readAll();
            };
            const auto initial=bytes(source);
            check(QDir().mkpath(QDir(project).filePath("file-manager"))&&
                  QFile::copy(QDir::current().filePath("config/file-manager/family-parameters.jsonl"),
                      QDir(project).filePath("file-manager/family-parameters.jsonl")),"Cannot isolate the parameter index");
            const auto bolt=QDir(library).filePath("bolt-generated.prtz");
            check(QFile::copy(QDir::current().filePath(QStringLiteral(
                "config/lib/02-ENGINEERING-TABLES/05-FASTENERS/04-SCREWS/01-HEX-HEAD/01-GRADE-AB/HHB-ISO4014-generated.prtz")),bolt),
                "Cannot isolate the ISO 4014 Family");
            check(QDir().mkpath(QDir(library).filePath("0000-index")),"Cannot create a test schema");
            QSettings columns(QDir(library).filePath("0000-index/metadata.ini"),QSettings::IniFormat);
            columns.setValue("Directory/Version",3);
            columns.setValue("Directory/Parameters","name,standard,stock,material,quantity,mass");
            columns.sync();
            QSettings options(QDir(project).filePath("config.ini"),QSettings::IniFormat);
            options.setValue("Paths/WorkingDirectory",project);
            options.setValue("FileManager/Sources",QString::fromUtf8(QJsonDocument(QJsonArray{
                QJsonObject{{"id","private"},{"name","Private"},{"path",library},{"readOnly",true},{"partLibrary",true}}
            }).toJson(QJsonDocument::Compact)));
            options.sync();
            zima::app::AssemblyWorkspaceWindow host(project,project);
            host.setAttribute(Qt::WA_DontShowOnScreen);
            host.resize(1366,800);host.show();flush();
            QElapsedTimer timer;timer.start();
            auto* manager=host.open_file_manager(library);flush();
            const auto first=timer.elapsed();
            check(manager,"Library did not open");
            auto* tree=manager->findChild<QTreeWidget*>("fileManagerFiles");
            const auto rows=[&]() -> QTreeWidgetItem* {
                for(int i=0;i<tree->topLevelItemCount();++i)
                    if(auto* item=tree->topLevelItem(i);item->data(0,Qt::UserRole).toString()==source)return item;
                return nullptr;
            };
            check(tree&&rows()&&rows()->childCount()==19,"Real catalogue rows missing");
            const auto boltRow=[&]() -> QTreeWidgetItem* {
                for(int i=0;i<tree->topLevelItemCount();++i)
                    if(auto* item=tree->topLevelItem(i);item->data(0,Qt::UserRole).toString()==bolt)return item;
                return nullptr;
            };
            auto* generic=boltRow();
            check(generic&&generic->childCount()==22,"ISO 4014 sizes missing");
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_VARIANT_INSERT")) {
                const auto before=bytes(bolt);
                check(host.execute_console_command("new assembly variant-target").ok,"No Assembly target");
                flush();
                const auto select_bolt=[&](int size) {
                    auto* page=host.open_file_manager(library);flush();
                    page->findChild<QTabWidget*>("fileManagerViews")->setCurrentIndex(1);flush();
                    auto* files=page->findChild<QTreeWidget*>("fileManagerFiles");
                    QTreeWidgetItem* entry=nullptr;
                    for(int i=0;i<files->topLevelItemCount();++i) {
                        auto* item=files->topLevelItem(i);
                        if(item->data(0,Qt::UserRole).toString()!=bolt)continue;
                        item->setExpanded(true);
                        for(int k=0;k<item->childCount();++k)if(item->child(k)->text(0)=="M22x110")entry=item->child(k);
                    }
                    check(entry,"M22 Family row missing");
                    files->setCurrentItem(entry);files->scrollToItem(entry);flush();
                    auto* length=page->findChild<QComboBox*>("fileManagerInput_L");
                    check(length&&length->currentData().toString()=="110","M22 default not loaded");
                    length->setCurrentIndex(length->findData(QString::number(size)));
                    check(length->currentData().toInt()==size,"M22 selection unavailable");
                    auto* results=page->findChild<QLabel*>("fileManagerCatalogueResults");
                    check(results&&results->text().contains(size==130?"d73 = 56":"d73 = 50")&&
                        entry->text(6)=="ISO 4014"&&entry->text(7)=="M22x"+QString::number(size)&&
                        entry->text(10).isEmpty()==(size==130)&&before==bytes(bolt),
                        "M22 live thread, stock, mass or library changed unexpectedly");
                    const auto point=files->visualItemRect(entry).center();
                    QTimer::singleShot(0,&host,[&host]{
                        auto* menu=host.findChild<QMenu*>("fileManagerComponentMenu");
                        if(!menu)return;
                        auto* action=menu->findChild<QAction*>("fileManagerInsertAssemblyTarget");
                        menu->close();
                        if(action)action->trigger();
                    });
                    QContextMenuEvent context(QContextMenuEvent::Mouse,point,files->viewport()->mapToGlobal(point));
                    QApplication::sendEvent(files->viewport(),&context);flush();
                    auto* dialog=host.findChild<QDialog*>("componentOriginDialog");
                    check(dialog&&dialog->isVisible(),"Child row did not offer Insert into Assembly");
                    return dialog;
                };
                select_bolt(110)->reject();flush();
                for(int size:{110,130}) {
                    auto* option=select_bolt(size);
                    auto* link=option->findChild<QRadioButton*>("componentOriginLink");
                    auto* copy=option->findChild<QRadioButton*>("componentOriginCopy");
                    check(link&&copy&&(size==110?link->isChecked():copy->isChecked()&&!link->isEnabled()),
                            "Variant insertion lost link or selected length");
                    if(size==130)option->findChild<QLineEdit*>("componentOriginName")->setText("project-bolt");
                    bool repeated=false;
                    QTimer watcher;
                    QObject::connect(&watcher,&QTimer::timeout,&host,[&]{
                        if(auto* picker=host.findChild<QDialog*>("componentFamilyDialog");picker&&picker->isVisible()){
                            repeated=true;picker->reject();
                        }
                        if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                            std::cerr<<box->text().toStdString()<<std::endl;box->reject();
                        }
                    });
                    watcher.start(50);
                    option->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                    zima::app::ComponentPropertiesDialog* placement=nullptr;
                    for(auto* candidate:host.findChildren<QWidget*>())
                        if(auto* d=dynamic_cast<zima::app::ComponentPropertiesDialog*>(candidate);d&&d->isVisible())placement=d;
                    check(placement&&!repeated,"Variant insertion reprompted or lost placement");
                    placement->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                    check(host.execute_console_command("save").ok,"Cannot save linked or copied occurrence");
                    flush();
                }
                const auto read=[](const QString& name){return zima::document::PartDocument::load(std::filesystem::path(name.toStdU16String()));};
                const auto base=read(bolt);
                const auto family=zima::document::parse_family_table(base.family_table);
                const auto row=std::ranges::find(family.instances,"M22x110",&zima::document::FamilyInstance::name);
                const auto standalone=read(QDir(project).filePath("project-bolt.prtz"));
                const auto result=zima::assembly::AssemblyDocument::load(
                    std::filesystem::path(QDir(project).filePath("variant-target.asmz").toStdU16String()),{},false);
                check(result.components.size()==2&&row!=family.instances.end()&&
                    result.components[0].source_document_id==base.document_id+":family:"+row->id&&
                    result.components[1].source_document_id==standalone.document_id&&
                    std::stod(standalone.user_parameters.at("L"))==130&&
                    standalone.user_parameters.at("stock")=="M22x130"&&
                    standalone.user_parameters.at("standard")=="ISO 4014"&&
                    !standalone.user_parameters.at("mass").empty()&&
                    zima::document::parse_family_table(standalone.family_table).instances.empty()&&
                    before==bytes(bolt),"M22 link, configured project copy or library protection failed");
                std::cout<<"Variant menu: Cancel, linked M22x110, standalone configured M22x130 and Save passed\n";
                return 0;
            }
            auto* m16=generic->child(5);
            QTreeWidgetItem* m8=nullptr;
            for(int k=0;k<generic->childCount();++k)if(generic->child(k)->text(7)=="M8x40")m8=generic->child(k);
            check(m16->text(0)=="M16x080"&&!m16->text(5).isEmpty()&&m16->text(6)=="ISO 4014"&&
                m16->text(7)=="M16x80"&&m16->text(8)=="8.8"&&m16->text(9)=="-"&&
                m16->text(10)=="0.164682"&&m8&&m8->text(10)=="0.021711",
                "ISO 4014 member parameters disagree with the native BOM");
            tree->setCurrentItem(m16);
            auto* lengths=manager->findChild<QComboBox*>("fileManagerInput_L");
            check(lengths&&lengths->count()==11&&lengths->currentData().toString()=="80"&&
                lengths->findData(QString("75"))<0&&lengths->findData(QString("130"))>=0,"M16 length options missing");
            lengths->setCurrentIndex(lengths->findData(QString("130")));
            check(m16->text(7)=="M16x130"&&m16->text(10).isEmpty()&&m8->text(7)=="M8x40",
                "Configured values did not stay on the selected row");
            tree->setCurrentItem(m8);
            check(m16->text(7)=="M16x80"&&m16->text(10)=="0.164682","Stale draft after switching rows");
            lengths=manager->findChild<QComboBox*>("fileManagerInput_L");
            check(lengths&&lengths->currentData().toString()=="40"&&lengths->count()==8,"Stale Family length");
            tree->setCurrentItem(generic);
            bool originalChooser=false;
            QTimer picker;
            QObject::connect(&picker,&QTimer::timeout,&host,[&]{
                auto* chooser=host.findChild<QDialog*>("componentFamilyDialog");
                if(!chooser||!chooser->isVisible())return;
                picker.stop();
                auto* grid=chooser->findChild<QTableWidget*>("componentFamilyTable");
                originalChooser=grid&&grid->rowCount()==23;
                chooser->reject();
            });
            picker.start(20);
            manager->findChild<QPushButton*>("fileManagerOpenChoice")->click();
            picker.stop();flush();
            check(originalChooser&&bytes(source)==initial,"Opening the original skipped the normal Family chooser");
            timer.restart();manager->navigate(library,false);flush();
            const auto warm=timer.elapsed();
            auto* selected=rows()->child(2);
            const auto rowName=selected->text(0);
            tree->setCurrentItem(selected);
            auto* input=manager->findChild<QLineEdit*>("fileManagerInput_INSTALLED");
            auto* copy=manager->findChild<QPushButton*>("fileManagerCopyChoice");
            check(input&&copy&&copy->isEnabled(),"Library input or copy command missing");
            input->setText("3,5");
            timer.restart();copy->click();flush();
            const auto elapsed=timer.elapsed();
            const auto files=QDir(project).entryList({"*.prtz"},QDir::Files);
            check(files.size()==1,"Configured project model was not published");
            const auto load=[](const QString& path){return zima::document::PartDocument::load(std::filesystem::path(path.toStdU16String()));};
            const auto configured=load(QDir(project).filePath(files.front()));
            check(std::stod(configured.user_parameters.at("INSTALLED"))==3.5&&
                  zima::document::parse_family_table(configured.family_table).instances.empty(),"Catalogue project copy is incorrect");
            auto* original=rows();
            check(original&&original->childCount()==19,"Copy hid the Family");
            auto* member=original->child(2);
            check(member->text(0)==rowName,"Member order changed");
            tree->setCurrentItem(member);
            manager->findChild<QPushButton*>("fileManagerOpenChoice")->click();flush();
            auto* tabs=host.findChild<QTabBar*>("documentTabs");
            auto* saveAs=host.findChild<QAction*>("saveDocumentAsAction");
            check(tabs&&tabs->tabData(tabs->currentIndex()).toString().contains(":family:")&&saveAs&&saveAs->isEnabled()&&
                !host.findChild<QAction*>("saveDocumentAction")->isEnabled(),"Wrong tab or read-only commands for a library member");
            const auto destination=QDir(project).filePath("snapshot.prtz");
            QTimer choose;choose.setInterval(30);
            QObject::connect(&choose,&QTimer::timeout,&host,[&]{
                auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
                if(!dialog)return;
                choose.stop();
                dialog->setDirectory(project);
                dialog->selectFile(destination);
                if(auto* name=dialog->findChild<QLineEdit*>("fileNameEdit"))name->setText(destination);
                QMetaObject::invokeMethod(dialog,"accept",Qt::DirectConnection);
            });
            choose.start();saveAs->trigger();choose.stop();flush();
            const auto standalone=load(destination);
            check(standalone.family.parent_id.empty()&&zima::document::parse_family_table(standalone.family_table).instances.empty()&&
                std::stod(standalone.user_parameters.at("INSTALLED"))==2&&bytes(source)==initial,"Save As changed the library or kept siblings");
            std::cout<<"Catalogue workspace: 19 rows, first_ms="<<first<<" warm_ms="<<warm<<" copy_ms="<<elapsed<<"\n";
            host.close();flush();
        }
        QTemporaryDir directory(QDir::current().filePath(
            QStringLiteral("file-manager-workspace-XXXXXX")));
        check(directory.isValid(),"Cannot create File Manager workspace fixture");
        QSettings settings(directory.filePath("config.ini"),QSettings::IniFormat);settings.setValue("Paths/WorkingDirectory",directory.path());settings.setValue("Application/Language","cs");settings.sync();
        QDir().mkpath(directory.filePath("0000-index"));{QSettings metadata(directory.filePath("0000-index/metadata.ini"),QSettings::IniFormat);metadata.setValue("Directory/Parameters","name");metadata.sync();}
        zima::app::AssemblyWorkspaceWindow window(directory.path(),directory.path());
        window.resize(1366,768);window.show();flush();check_window_menu(window);
        check(window.execute_console_command("new part file-manager-context").ok,"Cannot create File Manager CAD context");
        const auto initial_save=window.execute_console_command("save");
        if(!initial_save.ok)throw std::runtime_error("Cannot save File Manager CAD context: "+
            initial_save.code+": "+initial_save.message);
        flush();check_window_menu(window);
        const QString part_path=directory.filePath("file-manager-context.prtz");check(QFileInfo::exists(part_path),"File Manager native fixture was not saved");
        const QString thumbnail=directory.filePath("0000-index/thumbnails/file-manager-context.prtz.png");QImage saved_thumbnail(thumbnail);check(!saved_thumbnail.isNull()&&saved_thumbnail.width()<=320&&saved_thumbnail.height()<=240,"Save did not create a bounded PNG preview");
        auto* tabs=window.findChild<QTabBar*>("documentTabs");check(tabs,"Document tabs missing");
        const auto document=tabs->tabData(tabs->currentIndex());const int original=tabs->count();
        auto* action=window.findChild<QAction*>("newFileManagerTabAction");check(action,"File Manager action missing");
        action->trigger();flush();
        check(tabs->count()==original+1&&tabs->tabData(tabs->currentIndex()).toString().startsWith("files:"),"File Manager is not an ordinary active tab");
        check_window_menu(window);
        auto* files=window.findChild<QStackedWidget*>("fileManagerStack");auto* browser=window.findChild<QStackedWidget*>("browserStack");auto* cad=window.findChild<QSplitter*>("documentSplitter");
        check(files&&files->isVisible()&&browser&&!browser->isVisible()&&cad&&!cad->isVisible(),"File Manager did not exclusively replace the document area");
        auto* refresh=window.findChild<QAction*>("refreshFileManagerAction");auto* regenerate=window.findChild<QAction*>("regenerateDocumentAction");auto* view_toolbar=window.findChild<QToolBar*>("viewToolbar");
        check(refresh&&refresh->isVisible()&&refresh->isEnabled()&&refresh->shortcut()==QKeySequence(Qt::Key_F5)&&regenerate&&!regenerate->isVisible(),"File Manager did not replace Regenerate with its F5 Refresh action");
        QAction* first_visible{};for(auto* candidate:view_toolbar->actions())if(candidate->isVisible()){first_visible=candidate;break;}check(first_visible==refresh,"File Manager Refresh is not the first View action in the Regenerate slot");
        auto* table=window.findChild<QTreeWidget*>("fileManagerFiles");check(table,"File Manager file table missing");
        auto* live_manager=dynamic_cast<zima::app::FileManagerTab*>(files->currentWidget());check(live_manager,"Active File Manager is missing");
        auto* retained_view=live_manager->findChild<QTabWidget*>("fileManagerViews");check(retained_view&&retained_view->currentIndex()==1,"New File Manager did not start in Files");
        {
            QTemporaryDir batch_folder(directory.filePath("batch-XXXXXX"));
            check(batch_folder.isValid(),"Cannot isolate the batch rename test");
            for(const auto* name:{"ITEM-01.prtz","ITEM-02.prtz"})
                zima::document::PartDocument::create_default().save(
                    std::filesystem::path(batch_folder.filePath(name).toStdWString()));
            live_manager->navigate(batch_folder.path());flush();
            auto* batch=live_manager->findChild<QPushButton*>("fileManagerBatchRename");
            check(batch&&batch->isVisible()&&!batch->isEnabled()&&table->topLevelItemCount()==2,
                "Batch rename must be visible and wait for checked native files");
            for(int i=0;i<2;++i)table->topLevelItem(i)->setCheckState(0,Qt::Checked);
            flush();
            check(batch->isEnabled(),"Two checked Parts did not enable batch rename");
            batch->click();flush();
            auto* dialog=window.findChild<QDialog*>("batchRenameDialog");
            auto* preview=dialog?dialog->findChild<QTableWidget*>("batchRenamePreview"):nullptr;
            check(dialog&&dialog->isVisible()&&preview&&preview->rowCount()==2,
                "Batch rename did not open the shared two-file preview");
            for(int row=0;row<2;++row)
                check(preview->item(row,0)&&preview->item(row,0)->text()==table->topLevelItem(row)->text(0),
                    "Batch preview order differs from the checked files");
            dialog->reject();flush();
            check(!window.findChild<QDialog*>("batchRenameDialog")&&
                QFileInfo::exists(batch_folder.filePath("ITEM-01.prtz"))&&
                QFileInfo::exists(batch_folder.filePath("ITEM-02.prtz")),"Cancel changed a batch source");
            live_manager->navigate(directory.path());flush();
            check(!batch->isEnabled(),"Directory navigation retained the old batch");
            std::cout<<"File Manager batch rename preview and Cancel passed\n";
        }
        auto parameter_request=nlohmann::json{{"command","document.parameters.get"},{"arguments",{{"document",document.toString().toStdString()}}}};auto rows=window.execute_console_command(QString::fromStdString(parameter_request.dump())).data.at("parameters");for(auto& row:rows)if(row.at("key")=="name")row["values"][""]="Unsaved name from the open Part";
        auto parameter_change=nlohmann::json{{"command","document.parameters.set"},{"arguments",{{"document",document.toString().toStdString()},{"parameters",rows}}}};check(window.execute_console_command(QString::fromStdString(parameter_change.dump())).ok,"Cannot prepare an unsaved native parameter change");live_manager->navigate(directory.path(),false);flush();check_window_menu(window);
        check(zima::document::PartDocument::load(std::filesystem::u8path(part_path.toStdString())).user_parameters.at("name")!="Unsaved name from the open Part","Parameter inspection unexpectedly saved the open document");
        QSettings saved_mirror(directory.filePath("0000-index/metadata.ini"),QSettings::IniFormat);check(saved_mirror.value("Parts/file-manager-context/name").toString()!="Unsaved name from the open Part","Inspection persisted an unsaved native parameter into the file cache");
        QTreeWidgetItem* part_item{};for(int row=0;row<table->topLevelItemCount();++row)if(table->topLevelItem(row)->text(0).compare("file-manager-context.prtz",Qt::CaseInsensitive)==0)part_item=table->topLevelItem(row);
        check(part_item,"Saved native Part is missing from File Manager");int name_column=-1;for(int column=5;column<table->columnCount();++column)if(table->headerItem()->data(column,Qt::UserRole).toString()=="name")name_column=column;
        check(name_column>=5,"Native Part parameters were not read");check(part_item->text(name_column)=="Unsaved name from the open Part","File Manager cache hid the authoritative unsaved parameter value");const auto cell=table->indexFromItem(part_item,name_column);QStyleOptionViewItem option;auto* editor=table->itemDelegate()->createEditor(table,option,cell);auto* line=qobject_cast<QLineEdit*>(editor);check(line,"Native Part parameter is not editable");line->setText("Edited from File Manager");table->itemDelegate()->setModelData(editor,table->model(),cell);delete editor;flush();
        check(zima::document::PartDocument::load(std::filesystem::u8path(part_path.toStdString())).user_parameters.at("name")=="Edited from File Manager","File Manager edit was not saved to the authoritative native Part");
        QSettings metadata(directory.filePath("0000-index/metadata.ini"),QSettings::IniFormat);check(metadata.value("Directory/Version").toInt()==3&&metadata.value("Files/file-manager-context/Provider").toString()=="zima-cad","Native edit did not create the metadata v3 provider mirror");
        const auto first_files=tabs->currentIndex();
        QTemporaryDir brand(directory.filePath("Tab emblem-XXXXXX"));
        check(brand.isValid()&&QDir().mkpath(brand.filePath("0000-index")),"Cannot create tab branding fixture");
        QSettings meta(brand.filePath("0000-index/metadata.ini"),QSettings::IniFormat);
        meta.setValue("Directory/Label/cs","Můj katalog");meta.setValue("Directory/LogoMode","logo-text");meta.sync();
        QImage icon(36,36,QImage::Format_RGB32);icon.fill(QColor("#db463c"));
        QImage logo(120,20,QImage::Format_RGB32);logo.fill(QColor("#7fae23"));
        check(icon.save(brand.filePath("0000-index/logo-text.png"))&&logo.save(brand.filePath("0000-index/logo.png")),
              "Missing tab test artwork");
        live_manager->navigate(brand.path());flush();
        check(tabs->tabText(first_files).contains("Můj katalog")&&
              tabs->tabIcon(first_files).pixmap(18,18).toImage().pixelColor(5,5)==QColor("#db463c"),
              "Files tab did not adopt the logo-text icon and name");
        meta.setValue("Directory/LogoMode","logo");meta.sync();live_manager->refresh_contents();flush();
        const auto check_logo=[&](int index){
            auto* image=qobject_cast<QLabel*>(tabs->tabButton(index,QTabBar::LeftSide));
            check(image&&image->width()>image->height()*3&&tabs->tabText(index).isEmpty()&&
                  tabs->tabToolTip(index).contains("Můj katalog")&&tabs->accessibleTabName(index)==tabs->tabToolTip(index),
                  "Wide logo was compressed or lost its readable tab name");
        };
        check_logo(first_files);check_window_menu(window);
        action->trigger();flush();check(tabs->count()==original+2,"Multiple File Manager tabs were not retained");
        auto* next_manager=dynamic_cast<zima::app::FileManagerTab*>(files->currentWidget());
        check(next_manager&&next_manager!=live_manager&&next_manager->current_directory()==brand.path()&&
              next_manager->working_directory()==directory.path(),"A new Files tab lost the folder or changed Home");
        check_logo(first_files);check_logo(tabs->currentIndex());
        meta.setValue("Directory/LogoMode","none");meta.sync();next_manager->refresh_contents();flush();
        check(!tabs->tabButton(tabs->currentIndex(),QTabBar::LeftSide)&&!tabs->tabIcon(tabs->currentIndex()).isNull()&&
              tabs->tabText(tabs->currentIndex()).contains("Můj katalog"),"Disabling the logo left a stale image");
        check_logo(first_files);
        next_manager->navigate(directory.path());live_manager->navigate(directory.path());flush();
        auto* web_action=window.findChild<QAction*>("newBrowserTabAction");check(web_action,"Browser action missing");web_action->trigger();flush();
        check(tabs->tabData(tabs->currentIndex()).toString().startsWith("web:")&&browser->isVisible()&&!files->isVisible(),"Browser switch retained the File Manager surface");check_window_menu(window);
        int file_index=-1,document_index=-1;for(int index=0;index<tabs->count();++index){const auto id=tabs->tabData(index);if(file_index<0&&id.toString().startsWith("files:"))file_index=index;if(id==document)document_index=index;}
        check(file_index>=0&&document_index>=0,"File Manager or CAD tab disappeared");tabs->setCurrentIndex(file_index);flush();check(files->isVisible()&&!browser->isVisible()&&!cad->isVisible(),"Returning to File Manager retained another surface");
        tabs->setCurrentIndex(document_index);flush();check(cad->isVisible()&&!files->isVisible()&&!browser->isVisible(),"Returning to CAD retained a utility surface");check(regenerate->isVisible()&&regenerate->isEnabled()&&!refresh->isVisible(),"Returning to CAD did not restore Regenerate in the shared View slot");
        const int before_open=tabs->count();choose_document(window,{});check(tabs->count()==before_open&&tabs->tabData(tabs->currentIndex())==document,"Cancelling File Open changed the CAD tabs or active context");
        tabs->setCurrentIndex(file_index);flush();const auto file_tab=tabs->tabData(tabs->currentIndex());choose_document(window,{});check(tabs->count()==before_open&&tabs->tabData(tabs->currentIndex())==file_tab&&files->isVisible(),"Cancelling File Open duplicated or replaced the existing File Manager");
        choose_document(window,part_path);check(tabs->count()==before_open&&tabs->tabData(tabs->currentIndex())==document&&cad->isVisible(),"File Open did not reuse the existing native document without adding a File Manager tab");
        tabs->setCurrentIndex(file_index);flush();
        auto* manager=dynamic_cast<zima::app::FileManagerTab*>(files->currentWidget());check(manager&&manager->preview_file_requested,"File Manager does not expose native preview routing");
        check(manager==live_manager&&retained_view->currentIndex()==1,"Opening a native document reset Files to Overview");
        QTreeWidgetItem* current_part{};
        for(int row=0;row<table->topLevelItemCount();++row){
            auto* item=table->topLevelItem(row);
            if(QFileInfo(item->data(0,Qt::UserRole).toString())==QFileInfo(part_path))current_part=item;
        }
        check(current_part,"The native Part disappeared before context Open");
        table->scrollToItem(current_part);flush();
        bool opened_from_menu=false;
        QTimer::singleShot(0,manager,[&]{
            auto* menu=manager->findChild<QMenu*>("fileManagerComponentMenu");
            if(!menu)return;
            auto* open=menu->findChild<QAction*>("fileManagerOpenFile");
            opened_from_menu=open&&open->isEnabled()&&!open->icon().isNull()&&menu->actions().first()==open;
            menu->close();
            if(opened_from_menu)open->trigger();
        });
        table->customContextMenuRequested(table->visualItemRect(current_part).center());flush();
        check(opened_from_menu&&tabs->count()==before_open&&tabs->tabData(tabs->currentIndex())==document,
              "Context Open did not activate the existing Part exactly once");
        tabs->setCurrentIndex(file_index);flush();check(retained_view->currentIndex()==1,"Returning from a File Manager file launch reset its view");
        const QString new_working=directory.filePath("pracovní-проект");QDir().mkpath(new_working);check(static_cast<bool>(manager->working_directory_requested),"File Manager does not expose working-directory routing");manager->working_directory_requested(new_working);flush();
        check(QDir::cleanPath(QString::fromStdString(window.execute_console_command("context").data.at("working_directory").get<std::string>()))==QDir::cleanPath(new_working),"Context action did not change the application working directory");
        for(auto* widget:window.findChildren<QWidget*>())if(auto* page=dynamic_cast<zima::app::FileManagerTab*>(widget)){check(page->working_directory()==new_working,"Working directory did not update all File Manager tabs");check(page->findChild<QToolButton*>("fileManagerHome")->toolTip().contains(QDir::toNativeSeparators(new_working)),"Home tooltip lost its working directory");}
        manager->navigate(directory.path());flush();
        auto* set_working=manager->findChild<QToolButton*>("fileManagerUseCurrentDirectory");
        check(set_working&&set_working->isEnabled(),"Current-folder working-directory action is unavailable");
        set_working->click();flush();
        check(manager->working_directory()==directory.path()&&manager->current_directory()==directory.path(),
            "Current-folder action did not set the working directory without navigation");
        const QString factory_formats=qEnvironmentVariable("ZIMA_FILE_MANAGER_VERIFY_FORMATS",QDir::current().filePath("config/formats"));const QString demo=directory.filePath("localized-formats");QDir().mkpath(demo);
        for(const auto* filename:{"ZE-TITLE-BLOCK.tblz","ZE-DRAWING-FRAME.frmz"})check(QFile::copy(QDir(factory_formats).filePath(filename),QDir(demo).filePath(filename)),"Cannot isolate localized native library examples");
        QDir().mkpath(QDir(demo).filePath("0000-index"));{QSettings metadata(QDir(demo).filePath("0000-index/metadata.ini"),QSettings::IniFormat);metadata.setValue("Directory/Parameters","name");metadata.sync();}
        const QString demo_title=QDir(demo).filePath("ZE-TITLE-BLOCK.tblz");auto parameters=manager->native_parameters_requested(demo_title);check(parameters.order.contains("name")&&parameters.localized_values.value("name").size()==8,"Native library parameters did not expose all seven languages and the shared value");
        for(const auto& language:{"cs","en","de","fr","ru","pl","it"}){zima::app::ApplicationSettings localized;localized.language=language;localized.file_manager.default_view="files";manager->reload_settings(localized);manager->navigate(demo);auto* demo_table=manager->findChild<QTreeWidget*>("fileManagerFiles");int name_column=-1;for(int column=5;column<demo_table->columnCount();++column)if(demo_table->headerItem()->data(column,Qt::UserRole).toString()=="name")name_column=column;check(name_column>=5&&demo_table->headerItem()->text(name_column)==parameters.labels.value("name").value(language),"Library Name header did not follow the active language");for(int row=0;row<demo_table->topLevelItemCount();++row){auto* item=demo_table->topLevelItem(row);const auto native=manager->native_parameters_requested(item->data(0,Qt::UserRole).toString());check(item->text(name_column)==native.localized_values.value("name").value(language),"Library Name value did not follow the active language");}}
        zima::app::ApplicationSettings czech_demo;czech_demo.language="cs";czech_demo.file_manager.default_view="files";manager->reload_settings(czech_demo);manager->navigate(demo);auto* demo_table=manager->findChild<QTreeWidget*>("fileManagerFiles");QTreeWidgetItem* title_item{};for(int row=0;row<demo_table->topLevelItemCount();++row)if(demo_table->topLevelItem(row)->text(0)=="ZE-TITLE-BLOCK.tblz")title_item=demo_table->topLevelItem(row);check(title_item,"Localized title block row is missing");const auto name_cell=demo_table->indexFromItem(title_item,5);auto* name_editor=demo_table->itemDelegate()->createEditor(demo_table,option,name_cell);auto* name_line=qobject_cast<QLineEdit*>(name_editor);check(name_line,"Localized library parameter did not create an editor");name_line->setText("Kontrolní název razítka");demo_table->itemDelegate()->setModelData(name_editor,demo_table->model(),name_cell);delete name_editor;flush();
        const auto edited_library=zima::document::PartDocument::load(std::filesystem::u8path(demo_title.toStdString()));check(edited_library.user_parameter_values.at("name").at("cs")=="Kontrolní název razítka"&&edited_library.user_parameter_values.at("name").at("en")==parameters.localized_values.value("name").value("en").toStdString()&&edited_library.user_parameter_values.at("name").at("")==parameters.values.value("name").toStdString(),"Localized edit overwrote another language or the shared native value");
        QSettings demo_metadata(QDir(demo).filePath("0000-index/metadata.ini"),QSettings::IniFormat);check(demo_metadata.value("Parts/ZE-TITLE-BLOCK/name/cs").toString()=="Kontrolní název razítka"&&demo_metadata.value("Parts/ZE-TITLE-BLOCK/name/en").toString()==parameters.localized_values.value("name").value("en"),"Localized metadata mirror lost a language value");manager->navigate(directory.path());
        verify_file_manager_materials(application,*manager,directory.path());
        {
            QPdfWriter pdf(directory.filePath("inspection.PDF"));
            QPainter painter(&pdf);
            check(painter.isActive(),"Cannot create PDF fixture");
            painter.drawLine(20,20,400,200);
            check(painter.end(),"Cannot finish PDF fixture");
        }
        const QString dxf=directory.filePath("inspection.dxf");{QFile fixture(dxf);check(fixture.open(QIODevice::WriteOnly),"Cannot write DXF preview fixture");fixture.write("0\nSECTION\n2\nENTITIES\n0\nLINE\n8\n0\n10\n0\n20\n0\n11\n10\n21\n5\n0\nENDSEC\n0\nEOF\n");}
        manager->navigate(directory.path());flush();auto* preview_table=manager->findChild<QTreeWidget*>("fileManagerFiles");QTreeWidgetItem* dxf_item{};
        for(int row=0;row<preview_table->topLevelItemCount();++row)if(preview_table->topLevelItem(row)->data(0,Qt::UserRole).toString()==dxf)dxf_item=preview_table->topLevelItem(row);
        check(dxf_item&&dxf_item->icon(zima::app::file_preview_column).isNull(),"DXF empty preview fixture is missing");preview_table->scrollToItem(dxf_item);flush();
        const auto preview_point=preview_table->visualRect(preview_table->indexFromItem(dxf_item,zima::app::file_preview_column)).center();
        const int before_preview=tabs->count();QMouseEvent preview_click(QEvent::MouseButtonDblClick,preview_point,preview_table->viewport()->mapToGlobal(preview_point),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(preview_table->viewport(),&preview_click);flush();auto* preview=window.findChild<QStackedWidget*>("modelPreviewStack");check(tabs->count()==before_preview+1&&tabs->tabData(tabs->currentIndex()).toString().startsWith("preview:")&&preview&&preview->isVisible()&&!files->isVisible()&&!cad->isVisible()&&!browser->isVisible(),"DXF preview did not open as one exclusive main tab");
        check(!window.findChild<QAction*>("saveDocumentAction")->isEnabled()&&!window.findChild<QAction*>("saveDocumentAsAction")->isEnabled(),"Read-only preview enabled native save commands");
        manager->preview_file_requested(dxf);flush();check(tabs->count()==before_preview+1,"Repeated preview duplicated its main tab");check_window_menu(window);close_with_f10(window);check(tabs->count()==before_preview&&!preview->isVisible(),"Closing preview retained its surface or tab");
        auto* pdf_filter=manager->findChild<QToolButton*>("fileManagerType_pdf");
        const auto pdf_rows=preview_table->findItems("inspection.PDF",Qt::MatchExactly,0);
        check(pdf_filter&&pdf_filter->isChecked()&&pdf_rows.size()==1,"PDF filter or fixture missing from Files");
        pdf_filter->click();
        check(pdf_rows.first()->isHidden(),"PDF filter did not hide the drawing");
        pdf_filter->click();
        check(!pdf_rows.first()->isHidden(),"PDF filter did not restore the drawing");
        preview_table->itemDoubleClicked(pdf_rows.first(),0);flush();
        auto* pdf_page=window.findChild<QWidget*>("pdfPreviewTab");
        check(tabs->count()==before_preview+1&&pdf_page&&pdf_page->isVisible(),"PDF filename did not open the built-in viewer");
        close_with_f10(window);
        auto* dxf_filter=manager->findChild<QToolButton*>("fileManagerType_dxf");
        check(dxf_filter&&dxf_filter->isChecked(),"DXF filter missing from Files");
        dxf_filter->click();dxf_filter->click();flush();
        const auto drawings=preview_table->findItems("inspection.dxf",Qt::MatchExactly,0);
        check(drawings.size()==1&&!drawings.first()->isHidden(),"Re-enabled DXF file is missing");
        preview_table->itemDoubleClicked(drawings.first(),0);flush();
        check(tabs->count()==before_preview+1&&tabs->tabData(tabs->currentIndex()).toString().startsWith("preview:dxf:")&&
            window.findChild<QAction*>("saveDocumentAsAction")->isEnabled(),"DXF filename did not open the editor after filtering");
        close_with_f10(window);
        for(int index=tabs->count()-1;index>=0;--index){const QString id=tabs->tabData(index).toString();if(id.startsWith("files:")||id.startsWith("web:")){tabs->setCurrentIndex(index);flush();close_with_f10(window);}}
        check(tabs->count()==original&&tabs->tabData(tabs->currentIndex())==document&&cad->isVisible(),"Closing utility tabs did not restore CAD context");
        {
            zima::app::AssemblyWorkspaceWindow shutdown(directory.path(),directory.path());shutdown.show();flush();
            shutdown.findChild<QAction*>("newFileManagerTabAction")->trigger();flush();
            auto* shutdown_tabs=shutdown.findChild<QTabBar*>("documentTabs");const int shutdown_count=shutdown_tabs->count();const auto shutdown_active=shutdown_tabs->tabData(shutdown_tabs->currentIndex());choose_document(shutdown,{});check(shutdown_tabs->count()==shutdown_count&&shutdown_tabs->tabData(shutdown_tabs->currentIndex())==shutdown_active,"File Open duplicated the File Manager when no CAD document was open");
            check_window_menu(shutdown);shutdown.findChild<QAction*>("newBrowserTabAction")->trigger();flush();check_window_menu(shutdown);
            const QString close_fixture=directory.filePath("close-first.prtz");check(QFile::copy(part_path,close_fixture),"Cannot isolate first-tab close fixture");
            choose_document(shutdown,close_fixture);
            check(shutdown_tabs->count()==3&&shutdown_tabs->currentIndex()==2&&
                shutdown_tabs->tabData(0).toString().startsWith("files:")&&
                shutdown_tabs->tabData(1).toString().startsWith("web:")&&
                !shutdown_tabs->tabData(2).toString().startsWith("files:")&&
                !shutdown_tabs->tabData(2).toString().startsWith("web:"),"Native document was not appended after utility tabs");
            auto* close_button=shutdown_tabs->tabButton(2,QTabBar::RightSide)->findChild<QPushButton*>("documentTabCloseButton");
            check(close_button,"Native close button is missing");close_button->click();flush();
            check(shutdown_tabs->count()==2&&shutdown_tabs->currentIndex()>=0,"Closing the first native tab left no active remaining tab");
            auto* remaining_files=shutdown.findChild<QStackedWidget*>("fileManagerStack");
            auto* remaining_browser=shutdown.findChild<QStackedWidget*>("browserStack");
            auto* remaining_cad=shutdown.findChild<QSplitter*>("documentSplitter");
            for(int cycle=0;cycle<3;++cycle)for(int index=0;index<shutdown_tabs->count();++index) {
                shutdown_tabs->setCurrentIndex(index);flush();
                const bool file_tab=shutdown_tabs->tabData(index).toString().startsWith("files:");
                check(remaining_files->isVisible()==file_tab&&remaining_browser->isVisible()!=file_tab&&!remaining_cad->isVisible(),
                    "Remaining utility tabs lost exclusive page display after closing the first native tab");
            }
            while(shutdown_tabs->count()>0){check_window_menu(shutdown);const int count=shutdown_tabs->count();close_with_f10(shutdown);check(shutdown_tabs->count()==count-1,"F10 did not close a utility-only tab");}
            check_window_menu(shutdown);
        }
        {
            const QString native_directory=directory.filePath("keyboard-native");QDir().mkpath(native_directory);
            zima::app::AssemblyWorkspaceWindow keyboard(native_directory,directory.path());keyboard.show();flush();
            auto* native_tabs=keyboard.findChild<QTabBar*>("documentTabs");
            for(const auto* type:{"part","assembly","drawing"}){
                check(keyboard.execute_console_command(QString("new %1 F10-%1").arg(type)).ok,"Cannot create F10 native fixture");
                check(keyboard.execute_console_command("save").ok,"Cannot save F10 native fixture");flush();check_window_menu(keyboard);
                const int count=native_tabs->count();close_with_f10(keyboard);check(native_tabs->count()==count-1,"F10 did not close the saved native tab");
            }
            check(keyboard.execute_console_command("new part F10-PROMPT").ok&&keyboard.execute_console_command("save").ok,"Cannot create saved prompt fixture");flush();
            const auto native_id=native_tabs->tabData(native_tabs->currentIndex()).toString().toStdString();
            const auto change_name=[&](const char* value){
                auto get=nlohmann::json{{"command","document.parameters.get"},{"arguments",{{"document",native_id}}}};
                auto parameters=keyboard.execute_console_command(QString::fromStdString(get.dump())).data.at("parameters");
                for(auto& parameter:parameters)if(parameter.at("key")=="name")parameter["values"][""]=value;
                auto set=nlohmann::json{{"command","document.parameters.set"},{"arguments",{{"document",native_id},{"parameters",parameters}}}};
                check(keyboard.execute_console_command(QString::fromStdString(set.dump())).ok,"Cannot prepare unsaved F10 changes");flush();
            };
            const auto answer_prompt=[&](QMessageBox::StandardButton answer){
                bool seen=false;QTimer timer;timer.setInterval(20);
                QObject::connect(&timer,&QTimer::timeout,&keyboard,[&]{if(auto* prompt=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){seen=true;timer.stop();prompt->button(answer)->click();}});
                timer.start();close_with_f10(keyboard);timer.stop();check(seen,"F10 skipped the unsaved-change prompt");
            };
            change_name("F10 pending save");check_window_menu(keyboard);answer_prompt(QMessageBox::Cancel);
            check(native_tabs->count()==1&&native_tabs->tabData(native_tabs->currentIndex()).toString().toStdString()==native_id,"Cancel lost the native tab");
            answer_prompt(QMessageBox::Save);check(native_tabs->count()==0,"Save did not close the native tab");
            const auto path=std::filesystem::u8path(QDir(native_directory).filePath("F10-PROMPT.prtz").toStdString());
            check(zima::document::PartDocument::load(path).user_parameters.at("name")=="F10 pending save","F10 Save lost pending changes");
            check(keyboard.execute_console_command("open F10-PROMPT.prtz").ok,"Cannot reopen F10 prompt fixture");flush();
            change_name("F10 discard");answer_prompt(QMessageBox::Discard);check(native_tabs->count()==0,"Discard did not close the native tab");
            check(zima::document::PartDocument::load(path).user_parameters.at("name")=="F10 pending save","F10 Discard saved pending changes");
            check_window_menu(keyboard);
        }
        std::cout<<"File Manager native editing, tabs, File Open and exclusive CAD/browser switching passed\n";return 0;
    } catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
