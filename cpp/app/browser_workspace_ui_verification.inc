int verify_browser_workspace(QApplication& application) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto check_browser_header=[&](QWidget& window){
        auto* guidance=window.findChild<QWidget*>("vladimirGuidanceOverlay");
        auto* header=window.findChild<QWidget*>("workspaceFeedbackHeader");
        check(guidance&&guidance->isHidden()&&header&&header->isHidden(),
              "Browser displays CAD guidance or reserves an empty feedback row");
    };
    class WindowObserver final : public QObject {
    public:
        int hides{},surfaces{},ids{};
        bool eventFilter(QObject*,QEvent* event) override {
            if(event->type()==QEvent::Hide)++hides;
            if(event->type()==QEvent::PlatformSurface)++surfaces;
            if(event->type()==QEvent::WinIdChange)++ids;
            return false;
        }
    };
    try {
        QTemporaryDir directory;
        QTcpServer server;check(server.listen(QHostAddress::LocalHost),"Cannot start browser rendering HTTP fixture");
        QObject::connect(&server,&QTcpServer::newConnection,&server,[&] {
            while(auto* socket=server.nextPendingConnection()) {
                QObject::connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);
                QObject::connect(socket,&QTcpSocket::readyRead,socket,[socket] {
                    const auto request=socket->property("request").toByteArray()+socket->readAll();
                    socket->setProperty("request",request);if(!request.contains("\r\n\r\n"))return;
                    if(request.startsWith("GET /supplier-model ")) {
                        const QByteArray data="ISO-10303-21;\r\nEND-ISO-10303-21;\r\n";
                        socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\n"
                            "Content-Disposition: attachment; filename=\"supplier-model.stp\"\r\nContent-Length: "
                            +QByteArray::number(data.size())+"\r\nConnection: close\r\n\r\n"+data);
                        socket->disconnectFromHost();return;
                    }
                    if(request.startsWith("GET /mark.png ")){
                        QImage mark(32,32,QImage::Format_RGB32);mark.fill(QColor("#c27f13"));
                        QBuffer png;png.open(QIODevice::WriteOnly);mark.save(&png,"PNG");
                        socket->write("HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nContent-Length: "+QByteArray::number(png.size())+"\r\nConnection: close\r\n\r\n"+png.data());
                        socket->disconnectFromHost();return;
                    }
                    const QByteArray body="<html><head><title>Rendered browser fixture</title><link rel='icon' href='/mark.png'></head><body style='margin:0;background:#1d9a53'><div style='position:fixed;left:50%;top:0;right:0;bottom:0;background:#a32acf'></div></body></html>";
                    socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nContent-Length: "+QByteArray::number(body.size())+"\r\nConnection: close\r\n\r\n"+body);socket->disconnectFromHost();
                });
            }
        });
        QSettings settings(directory.filePath("config.ini"),QSettings::IniFormat);
        settings.setValue("Paths/WorkingDirectory",directory.path());
        settings.setValue("Application/Vladimir","YES");
        // The group tests below supply their own personal sources in this temporary profile.
        settings.setValue("FileManager/Sources","[]");
        settings.setValue("FileManager/BackupTargets","[]");
        settings.setValue("FileManager/Identities","[]");
        settings.setValue("Browser/AskDownloadPath","false");
        settings.setValue("Browser/HomePage","");settings.sync();
        {
            zima::app::AssemblyWorkspaceWindow worksheet(directory.path(),directory.path());
            worksheet.resize(1366,850);worksheet.show();flush();
            check(!worksheet.findChild<QAction*>("engineeringCalculationsAction"),
                  "Engineering calculations must stay in the engineering tables");
            auto* open=worksheet.findChild<QAction*>("newFileManagerTabAction");
            check(open,"File Manager action missing");
            open->trigger();flush();
            auto* stack=worksheet.findChild<QStackedWidget*>("fileManagerStack");
            auto* manager=stack?dynamic_cast<zima::app::FileManagerTab*>(stack->currentWidget()):nullptr;
            check(manager,"File Manager tab missing");
            const auto config=zima::app::ApplicationSettings::load(directory.path());
            const auto root=QFileInfo(config.base_config_path).dir().absoluteFilePath(
                "lib/02-ENGINEERING-TABLES/51-CALCULATIONS");
            check(QFileInfo(root).isDir(),"Engineering tables missing");
            manager->navigate(root,false);flush();
            auto* tabs=manager->findChild<QTabWidget*>("fileManagerViews");
            check(tabs,"File Manager Overview missing");tabs->setCurrentIndex(0);flush();
            auto* view=manager->findChild<QWebEngineView*>("fileManagerOverviewWeb");
            check(view&&view->isVisible(),"Engineering calculations index missing");
            const auto wait_for=[&](const QString& js) {
                auto state=std::make_shared<QString>();
                QElapsedTimer loading;loading.start();
                while(loading.elapsed()<15000&&*state!="passed") {
                    if(*state!="pending") {
                        *state="pending";
                        view->page()->runJavaScript(js,[state](const QVariant& v){*state=v.toString();});
                    }
                    flush();QThread::msleep(25);
                }
                if(*state!="passed")std::cerr<<"Worksheet state "<<state->toStdString()<<std::endl;
                return *state=="passed";
            };
            check(wait_for(QStringLiteral(R"JS((()=>{
                const link=document.querySelector('a[data-case="gears"]');
                if(!link)return "index";
                link.click(); return "passed";
            })())JS")),"Engineering tables do not link to spur gears");
            check(wait_for(QStringLiteral(R"JS((()=>{
                const el=k=>document.getElementById(k);
                if (!el('answer')?.hasAttribute('data-result')) return document.readyState;
                if (document.querySelector('select') || !el('answer').textContent.includes('60 mm')) return "initial";
                document.querySelector('input[name=unknown][value=m]').click();
                el('va').value='75'; el('va').dispatchEvent(new Event('input'));
                if (!/^m = 2[.,]5 mm$/.test(el('answer').textContent)) return "inverse";
                document.querySelector('input[name=unit-a][value=cm]').click();
                if (!/^7[.,]5$/.test(el('va').value)) return "units";
                if (el('add')||el('remove')) return "multi-case controls";
                return /^m = 2[.,]5 mm$/.test(el('answer').textContent) ? "passed" : "unit conversion";
            })())JS"))&&view->url().isLocalFile()&&manager->current_directory().endsWith("/02-SPUR-GEARS"),
                  "Engineering calculation did not run in File Manager");
            for(const auto* path:{"02-DRIVES/01-ROTARY-DRIVE","03-KEYS-KEYWAYS/01-PARALLEL-KEY",
                    "03-KEYS-KEYWAYS/02-KEY-SHEAR","04-STRENGTH/01-AXIAL-TENSION",
                    "04-STRENGTH/02-SHAFT-TORSION","04-STRENGTH/03-TENSILE-STRENGTH"}) {
                const auto target=QDir(root).filePath(path);
                check(QFileInfo(target).isDir(),"Calculation folder missing");
                manager->navigate(target);flush();
                check(wait_for(QStringLiteral(R"JS((()=>{
                    if(!location.pathname.includes('/%1/'))return "loading";
                    return !document.querySelector('select') && document.querySelector('#answer[data-result]') &&
                        document.querySelector('#diagram > *') ? "passed" : "result";
                })())JS").arg(path)),"Missing engineering result in Overview");
            }
            manager->navigate(QDir(root).filePath("02-DRIVES/02-SPUR-GEARS"));flush();
            check(wait_for(QStringLiteral(R"JS((()=>{
                const result=document.querySelector('#answer[data-result]');
                return result?.textContent.includes('60 mm') && document.getElementById('vm')?.value==='2'
                    ? "passed" : "retained state";
            })())JS")),"Reopened calculation should start with defaults");
            // User-pinned websites use the Files overview, without a catalogue ID.
            const auto vendor=directory.filePath("supplier");
            check(QDir().mkpath(vendor+"/0000-index"),"Cannot create supplier folder");
            QSettings link(vendor+"/0000-index/overview.ini",QSettings::IniFormat);
            link.setValue("Overview/Url",QString("http://127.0.0.1:%1/store").arg(server.serverPort()));link.sync();
            manager->navigate(vendor,false);tabs->setCurrentIndex(0);flush();
            QElapsedTimer store;store.start();
            while(view->url().path()!="/store"&&store.elapsed()<12000){flush();QThread::msleep(25);}
            if(view->url().path()!="/store")std::cerr<<"Supplier URL "<<view->url().toString().toStdString()<<std::endl;
            check(view->url().path()=="/store","Pinned supplier website not loaded");
            check(wait_for(QStringLiteral(R"JS((()=>{
                if(location.pathname!='/store'||document.readyState!=='complete')return 'loading';
                const a=document.createElement('a');a.href='/supplier-model';document.body.appendChild(a);a.click();
                return 'passed';
            })())JS")),"Pinned supplier page did not start a download");
            QFile saved(directory.filePath("supplier-model.stp"));
            QElapsedTimer download;download.start();
            while(!saved.exists()&&download.elapsed()<10000){flush();QThread::msleep(20);}
            check(saved.open(QIODevice::ReadOnly)&&saved.readAll()=="ISO-10303-21;\r\nEND-ISO-10303-21;\r\n",
                  "Files overview did not save the requested supplier model in the working directory");
        }
        {
            zima::app::AssemblyWorkspaceWindow empty(directory.path(),directory.path());empty.resize(1366,768);empty.show();flush();
            const auto native=empty.winId();WindowObserver observer;
            empty.installEventFilter(&observer);empty.windowHandle()->installEventFilter(&observer);
            check(empty.execute_console_command("browser.open").ok,"Cannot open the first browser without a CAD document");flush();
            check_browser_header(empty);
            auto* empty_browser=empty.findChild<QWebEngineView*>("browserView");check(empty_browser,"Empty application's browser view missing");
            empty_browser->setUrl(QUrl(QString("http://127.0.0.1:%1/render").arg(server.serverPort())));
            QElapsedTimer loading;loading.start();
            while(empty_browser->title()!="Rendered browser fixture"&&loading.elapsed()<15000){flush();QThread::msleep(20);}
            check(empty_browser->title()=="Rendered browser fixture","Empty application's HTTP browser did not load");flush();
            check(empty.winId()==native&&observer.hides==0&&observer.surfaces==0&&observer.ids==0,"First browser recreated or hid the empty application's native window");
        }
        zima::app::AssemblyWorkspaceWindow window(directory.path(),directory.path());window.resize(1366,768);window.show();flush();
        check(window.execute_console_command("new part browser-context").ok,"Cannot create CAD context");
        check(window.execute_console_command("save").ok,"Cannot save CAD context");flush();
        auto* tabs=window.findChild<QTabBar*>("documentTabs");
        const int original=tabs->count();const auto document=tabs->tabData(tabs->currentIndex());
        auto* globe=window.findChild<QAction*>("newBrowserTabAction");check(globe,"Browser action missing");
        const auto native=window.winId();WindowObserver observer;
        window.installEventFilter(&observer);window.windowHandle()->installEventFilter(&observer);
        globe->trigger();flush();check(tabs->count()==original+1&&tabs->tabData(tabs->currentIndex()).toString().startsWith("web:"),"Browser is not an ordinary active tab");
        auto* browser=window.findChild<QWebEngineView*>("browserView");check(browser,"Browser view missing");
        browser->setUrl(QUrl(QString("http://127.0.0.1:%1/render").arg(server.serverPort())));
        const auto verify_rendered=[&] {
            check_browser_header(window);
            if(application.platformName()=="offscreen") {std::cout<<"Browser native composition check skipped on offscreen platform\n";return;}
            QElapsedTimer rendering;rendering.start();bool rendered=false;
            while(!rendered&&rendering.elapsed()<15000) {
                flush();QThread::msleep(20);
                const auto screenshot=window.screen()->grabWindow(window.winId());
                const auto image=screenshot.toImage();const auto ratio=screenshot.devicePixelRatio();
                const auto sample=[&](double x) {
                    const auto position=browser->mapTo(&window,QPoint(int(browser->width()*x),browser->height()/2));
                    return image.pixelColor(int(position.x()*ratio),int(position.y()*ratio));
                };
                if(!image.isNull()&&browser->title()=="Rendered browser fixture")rendered=sample(.25)==QColor("#1d9a53")&&sample(.75)==QColor("#a32acf");
            }
            if(!rendered) {
                window.screen()->grabWindow(window.winId()).save("build/browser-render-failure.png");
                browser->grab().save("build/browser-widget-failure.png");
            }
            check(rendered,"Browser page loaded but its colored pixels were not composed in the CAD window");
        };
        verify_rendered();
        const auto has_mark=[&]{
            const auto icon=tabs->tabIcon(original).pixmap(16,16).toImage();
            return !icon.isNull()&&icon.pixelColor(icon.rect().center())==QColor("#c27f13");
        };
        QElapsedTimer icon_wait;icon_wait.start();
        while(!has_mark()&&icon_wait.elapsed()<8000){flush();QThread::msleep(10);}
        check(has_mark(),"Website icon missing from the browser tab");
        const auto original_palette=application.palette();
        auto light=original_palette;light.setColor(QPalette::Window,Qt::white);light.setColor(QPalette::WindowText,Qt::black);
        auto dark=light;dark.setColor(QPalette::Window,QColor("#262b30"));dark.setColor(QPalette::WindowText,Qt::white);
        for(const auto& palette:{light,dark,light}) {
            application.setPalette(palette);flush();verify_rendered();
            tabs->setCurrentIndex(0);flush();check(!browser->isVisible(),"CAD switch retained the browser surface");
            auto* guidance=window.findChild<QWidget*>("vladimirGuidanceOverlay");
            check(guidance&&guidance->isVisible(),"Returning from the browser did not restore CAD guidance");
            tabs->setCurrentIndex(1);flush();verify_rendered();
            check(has_mark(),"Browser tab lost its icon on a theme or document change");
        }
        application.setPalette(original_palette);
        window.resize(1200,720);flush();verify_rendered();window.resize(1366,768);flush();verify_rendered();
        check(window.execute_console_command("browser.open").ok,"Desktop browser.open failed");flush();
        check(tabs->count()==original+2,"Multiple browser tabs not retained");
        check(has_mark(),"Rebuilding the tab strip lost a background website icon");
        browser->setUrl(QUrl("about:blank"));icon_wait.restart();
        while(has_mark()&&icon_wait.elapsed()<8000){flush();QThread::msleep(10);}
        check(!has_mark()&&!tabs->tabIcon(original).isNull(),"Page without a favicon did not restore the globe");
        window.findChild<QAction*>("globalSettingsAction")->trigger();flush();
        auto* dialog=window.findChild<QDialog*>("globalSettingsDialog");check(dialog,"Global settings missing");
        auto* home=dialog->findChild<QLineEdit*>("browserHomePage");check(home&&home->text().isEmpty(),"Blank home not preserved");
        home->setText("https://example.com/");dialog->reject();flush();
        check(zima::app::ApplicationSettings::load(directory.path()).browser.home.isEmpty(),"Cancel committed browser preferences");
        tabs->tabCloseRequested(tabs->currentIndex());flush();check(tabs->count()==original+1,"Closing browser changed CAD tabs");
        tabs->tabCloseRequested(tabs->currentIndex());flush();
        check(tabs->count()==original&&tabs->tabData(tabs->currentIndex())==document,"Last browser close did not restore CAD context");
        check(window.winId()==native&&observer.hides==0&&observer.surfaces==0&&observer.ids==0,"Browser tabs recreated or hid the CAD application's native window");
        const auto original_settings=zima::app::ApplicationSettings::load();
        for(const auto* language:{"cs","en","de","fr","ru","pl","it"}) {
            settings.setValue("Application/Language",language);
            settings.setValue("FileManager/DirectoryPrototypes","prototypes/"+QString(language));
            settings.setValue("FileManager/MetadataPrototypes","metadata/"+QString(language));
            settings.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));settings.sync();
            const auto localized=zima::app::ApplicationSettings::load(directory.path());
            zima::app::apply_application_translations(application,localized);
            auto testSettings=localized;
            testSettings.file_manager.sources.append(zima::app::FileManagerSource{"custom-test","Test",directory.path(),directory.path(),true,false,false});
            testSettings.file_manager.sources.append(zima::app::FileManagerSource{"custom-two","Test 2",directory.path(),directory.path(),false,true,false});
            zima::app::GlobalSettingsDialog options(testSettings,&window);options.show();flush();
            auto* sections=options.findChild<QTabWidget*>("globalSettingsSections");check(sections,"Global settings sections missing");
            check(sections->tabBar()->width()>=sections->tabBar()->sizeHint().width(),"Global settings clipped the translated tab strip");
            auto* backups=options.findChild<QWidget*>("backupPage");
            check(backups && sections->tabText(sections->indexOf(backups))==QObject::tr("Backups"),
                  "Missing localized backup page");
            sections->setCurrentWidget(backups);flush();
            auto* run=backups->findChild<QPushButton*>("backupStart");
            check(run && run->text()==QObject::tr("Back up now…") && !run->isEnabled(),"Invalid backup action");
            auto* targets=backups->findChild<QTableWidget*>("backupTargets");
            check(targets && targets->rowCount()==1 && targets->isColumnHidden(6) &&
                  !backups->findChild<QPushButton*>("backupAdd") && !backups->findChild<QPushButton*>("backupUp") &&
                  !backups->findChild<QPushButton*>("backupDown"),"Expected inline backup controls");
            auto* add=targets->cellWidget(0,2)->findChild<QLabel*>();
            check(add && add->isVisible() && add->toolTip()==QObject::tr("Add backup target") &&
                  targets->item(0,3)->text()==add->toolTip(),"Missing localized backup prompt");
            for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
                const auto p=add->rect().center();
                QMouseEvent click(type,QPointF(p),QPointF(add->mapToGlobal(p)),Qt::LeftButton,
                                  type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(add,&click);
            }
            flush();
            check(targets->rowCount()==2 && options.focusWidget()==backups->findChild<QLineEdit*>("backupName") &&
                  targets->cellWidget(0,2)->findChild<QPushButton*>()->toolTip()==QObject::tr("Remove backup target") &&
                  targets->cellWidget(1,2)->findChild<QLabel*>()->isVisible(),"Cannot add backup target");
            auto* protocol=backups->findChild<QComboBox*>("backupType");
            protocol->setCurrentIndex(protocol->findData("sftp-copy"));flush();
            auto* key=backups->findChild<QLineEdit*>("backupKeyFile");
            check(key&&key->isVisible()&&key->placeholderText()==QObject::tr("SSH agent, then password")&&
                  protocol->currentText()==QObject::tr("SFTP · File copy"),"Manual SFTP copy not localized");
            protocol->setCurrentIndex(protocol->findData("smb"));flush();
            check(!key->isVisible(),"SSH key visible for SMB");
            auto* identities=options.findChild<QTableWidget*>("storageIdentities");
            check(identities&&identities->rowCount()==1,"Expected one empty identity input");
            sections->setCurrentWidget(identities->parentWidget());flush();
            auto* arrow=identities->cellWidget(0,0)->findChild<QLabel*>();
            auto* field=qobject_cast<QLineEdit*>(identities->cellWidget(0,1));
            check(arrow&&arrow->isVisible()&&field&&field->placeholderText()==QObject::tr("Add identity"),
                  "Missing localized identity input");
            identities->cellWidget(0,2)->setFocus();
            for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
                const auto p=arrow->rect().center();
                QMouseEvent click(type,QPointF(p),QPointF(arrow->mapToGlobal(p)),Qt::LeftButton,
                                  type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(arrow,&click);
            }
            flush();check(options.focusWidget()==field,"Identity arrow did not focus the name");
            field->setText("Temporary");
            qobject_cast<QLineEdit*>(identities->cellWidget(0,2))->setText("Company");
            flush();
            auto* remove=identities->cellWidget(0,0)->findChild<QPushButton*>();
            check(identities->rowCount()==2&&remove&&remove->isVisible()&&remove->toolTip()==QObject::tr("Remove identity"),
                  "Identity input did not become a removable row");
            remove->click();flush();
            check(identities->rowCount()==1,"Removing the only identity removed the input row");
            options.show_file_manager();flush();
            auto* sources=options.findChild<QTableWidget*>("fileManagerSources");
            auto* engineering=options.findChild<QToolButton*>("fileManagerEngineeringGroup");
            check(sources&&engineering&&sources->cellWidget(sources->rowCount()-5,0)==engineering&&
                  engineering->text()==sources->item(sources->rowCount()-4,1)->text()&&!engineering->text().isEmpty(),
                  "Engineering tables group does not use the localized source name");
            auto* factory=options.findChild<QToolButton*>("fileManagerFactoryGroup");
            auto* mine=options.findChild<QToolButton*>("fileManagerUserGroup");
            const auto last=sources->rowCount()-1;
            check(factory&&mine&&sources->cellWidget(last-2,0)==mine,"Source group headers missing");
            check(!factory->isChecked()&&!engineering->isChecked()&&mine->isChecked()&&
                  sources->isRowHidden(1)&&sources->isRowHidden(last-3)&&
                  !sources->isRowHidden(last-1)&&!sources->isRowHidden(last),"Expected only My sources expanded");
            if(QString(language)=="cs"){
                const auto checkDirectory=[&](const char* action,const QString& expected){
                    auto* button=options.findChild<QPushButton*>(action);
                    check(button&&button->isEnabled(),action);
                    const int count=sources->rowCount();
                    QString initial;
                    QTimer timer;
                    QObject::connect(&timer,&QTimer::timeout,[&]{
                        if(auto* picker=options.findChild<QFileDialog*>();picker&&picker->isVisible()){
                            initial=picker->directory().absolutePath();
                            picker->reject();
                        }
                    });
                    timer.start(10);button->click();timer.stop();
                    check(!initial.isEmpty()&&QDir(initial)==QDir(expected)&&sources->rowCount()==count,
                          "Wrong source directory or Cancel modified sources");
                };
                checkDirectory("fileManagerAddSource",QDir::homePath());
                auto* logo=options.findChild<QLineEdit*>("fileManagerCompanyLogo");
                check(logo,"Missing company logo field");
                const auto previous_logo=logo->text();
                logo->clear();
                checkDirectory("fileManagerBrowseCompanyLogo",QFileInfo(localized.default_company_logo()).absolutePath());
                check(logo->text().isEmpty(),"Cancel selected a company logo");
                logo->setText(previous_logo);
                sources->setCurrentCell(last,1);
                sources->selectRow(last);flush();
                checkDirectory("fileManagerBrowseSource",directory.path());
                auto* filters=options.findChild<QPlainTextEdit*>("fileManagerGlobalFilters");
                check(sources&&filters,"File manager table or filters missing");
                const auto old=window.size();
                window.resize(1920,1700);flush();
                options.resize(options.width(),1100);flush();
                const auto height=sources->height(),row=sources->rowHeight(last),initial=options.height();
                const auto start=sources->mapTo(&options,QPoint{}).y();
                options.resize(options.width(),1450);flush();
                auto* actions=options.findChild<QDialogButtonBox*>(QString(),Qt::FindDirectChildrenOnly);
                check(actions,"Settings actions missing");
                const int gap=actions->mapTo(&options,QPoint{}).y()-filters->mapTo(&options,QPoint(0,filters->height())).y();
                std::cout<<"Settings "<<initial<<" -> "<<options.height()<<", source table "<<height<<" -> "
                         <<sources->height()<<", gap "<<gap<<" px, top "<<start<<" -> "
                         <<sources->mapTo(&options,QPoint{}).y()<<std::endl;
                const auto capture=qEnvironmentVariable("ZIMA_VERIFY_FILE_CONTROLS_CAPTURE");
                if(!capture.isEmpty())check(options.grab().save(capture),"Settings capture failed");
                check(options.height()>initial&&std::abs(sources->height()-height-(options.height()-initial))<4&&
                      sources->rowHeight(last)==row&&sources->mapTo(&options,QPoint{}).y()==start,
                      "Source table did not absorb extra height");
                check(gap>=0&&gap<60,"File manager filters left a gap above OK");
                factory->click();engineering->click();flush();
                check(!sources->isRowHidden(1)&&!sources->isRowHidden(last-3),"Cannot open built-in sources");
                factory->click();flush();
                check(sources->isRowHidden(1)&&!sources->isRowHidden(last),"Factory folding changed personal sources");
                check(sources->item(last-3,0)->data(Qt::UserRole)=="engineering_tables"&&!sources->isRowHidden(last-3),
                      "Closing ZIMA-CAD also hid engineering tables");
                engineering->click();flush();
                check(sources->isRowHidden(last-3)&&!sources->isRowHidden(last)&&engineering->isVisible()&&
                      engineering->arrowType()==Qt::RightArrow,"Engineering tables did not fold independently");
                engineering->click();flush();
                sources->selectRow(last-3);flush();
                check(!options.findChild<QPushButton*>("fileManagerSourceUp")->isEnabled()&&
                      !options.findChild<QPushButton*>("fileManagerSourceDown")->isEnabled(),
                      "Engineering tables could cross the group boundary");
                factory->click();mine->click();flush();
                check(!sources->isRowHidden(1)&&sources->isRowHidden(last),"Personal sources did not fold independently");
                mine->click();sources->selectRow(last-1);flush();
                auto* up=options.findChild<QPushButton*>("fileManagerSourceUp");
                auto* down=options.findChild<QPushButton*>("fileManagerSourceDown");
                check(up&&down&&!up->isEnabled()&&down->isEnabled(),"Source can cross a group boundary");
                down->click();flush();
                check(sources->item(last,0)->data(Qt::UserRole)=="custom-test"&&sources->currentRow()==last,
                      "Reordering changed source identity");
                sections->setCurrentIndex(0);flush();options.show_file_manager();flush();
                check(!sources->isRowHidden(1)&&!sources->isRowHidden(last-3),"Tab change collapsed an open group");
                options.resize(options.width(),initial);flush();
                check(std::abs(sources->height()-height)<=2,"Source table did not shrink after page change");
                window.resize(old);flush();
            }
            auto* company=options.findChild<QLineEdit*>("fileManagerCompanyLogo");
            auto* open_logo=options.findChild<QPushButton*>("fileManagerOpenCompanyLogo");
            check(company&&company->isVisible()&&company->text()==localized.file_manager.company_logo&&
                  company->placeholderText()==QDir::toNativeSeparators(localized.default_company_logo())&&
                  open_logo&&open_logo->isVisible()&&open_logo->text()==QObject::tr("Open folder"),
                  "Company logo field lost its default path or localized folder action");
            company->setText(directory.filePath("pending.svg"));
            for(const auto key:{"DirectoryPrototypes","MetadataPrototypes"}) {
                auto* field=options.findChild<QLineEdit*>(QStringLiteral("fileManager")+key);
                check(field&&field->isVisible()&&field->text()==localized.configured_paths.value(key),
                    "File Manager prototype path is missing or does not show its independent setting");
                auto* open=options.findChild<QPushButton*>(QStringLiteral("fileManagerOpen")+key);
                check(open&&open->isVisible()&&!open->text().isEmpty(),"Open folder action missing");
                field->setText(QString::fromUtf8("pending/žluťoučký/")+key);
                if(QLatin1String(key)=="DirectoryPrototypes"){
                    int row=0;
                    while(row<sources->rowCount()&&(!sources->item(row,0)||
                          sources->item(row,0)->data(Qt::UserRole)!="directory_prototypes"))++row;
                    check(row<sources->rowCount()&&sources->item(row,2)->text()==QDir::toNativeSeparators(field->text()),
                          "Directory templates source did not follow its pending path");
                }
            }
            std::cout<<"Global settings "<<language<<": window="<<options.width()<<", tabs="<<sections->tabBar()->width()<<", required="<<sections->tabBar()->sizeHint().width()<<'\n';
            check(options.width()<=window.width(),"Global settings exceeded the application width");options.reject();flush();
            const auto cancelled=zima::app::ApplicationSettings::load(directory.path());
            check(cancelled.file_manager.company_logo==localized.file_manager.company_logo,"Cancel saved company logo");
            check(cancelled.file_manager.backup_targets==localized.file_manager.backup_targets,"Cancel saved backup settings");
            for(const auto key:{"DirectoryPrototypes","MetadataPrototypes"})
                check(cancelled.configured_paths.value(key)==localized.configured_paths.value(key),
                    "Cancel saved a pending File Manager prototype path");
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_BACKUP_RUN")){
#include "backup_ui_verification.inc"
        }
        // Persist all three collapsed groups in an isolated profile, including a disabled personal source.
        auto input=zima::app::ApplicationSettings::load(directory.path());
        const auto count=input.file_manager.sources.size();
        input.file_manager.sources.append(zima::app::FileManagerSource{"custom-a","Čepy","Pins",directory.filePath("Pins"),true,false,false});
        input.file_manager.sources.append(zima::app::FileManagerSource{"custom-b","Parts",directory.path(),directory.path(),false,true,false});
        input.file_manager.identities.append(zima::app::StorageIdentity{"unique-a","Name","Company A"});
        zima::app::GlobalSettingsDialog save(input,&window);save.show();save.show_file_manager();flush();
        auto* rows=save.findChild<QTableWidget*>("fileManagerSources");
        check(rows->columnCount()==7&&rows->item(rows->rowCount()-2,4)->checkState()==Qt::Unchecked,
              "Storage must be opt-in");
        qobject_cast<QComboBox*>(rows->cellWidget(rows->rowCount()-2,5))->setCurrentIndex(1);
        rows->item(rows->rowCount()-2,4)->setCheckState(Qt::Checked);
        rows->item(rows->rowCount()-2,6)->setCheckState(Qt::Checked);
        for(int row=0;row<rows->rowCount();++row)
            if(rows->item(row,0)&&rows->item(row,0)->data(Qt::UserRole)=="engineering_tables")
                check(rows->item(row,6)->checkState()==Qt::Checked&&
                    !(rows->item(row,6)->flags()&Qt::ItemIsUserCheckable),"Factory library switch is editable");
        auto* identities=save.findChild<QTableWidget*>("storageIdentities");
        auto* sections=save.findChild<QTabWidget*>("globalSettingsSections");
        sections->setCurrentWidget(identities->parentWidget());flush();
        const auto field=[&](int row,int column){return qobject_cast<QLineEdit*>(identities->cellWidget(row,column));};
        field(0,1)->setText("Renamed");
        field(1,2)->setText("Company B");
        field(1,1)->setText("Second");
        field(2,1)->setText("Third");flush();
        check(identities->rowCount()==4,"Identity editor lost the trailing input");
        identities->cellWidget(1,0)->findChild<QPushButton*>()->click();flush();
        check(identities->rowCount()==3&&field(1,1)->text()=="Third","Removed the wrong identity");
        identities->cellWidget(1,0)->findChild<QPushButton*>()->click();flush();
        field(1,1)->setText("Last");flush();
        save.show_file_manager();flush();
        const auto logo_path=directory.filePath("logo.svg");
        check(QFile::copy(":/zima/branding/lockup-light.svg",logo_path),"Cannot create the selected logo fixture");
        save.findChild<QLineEdit*>("fileManagerCompanyLogo")->setText("logo.svg");
        auto* selected=qobject_cast<QComboBox*>(rows->cellWidget(rows->rowCount()-2,5));
        check(selected->count()==3&&selected->currentData()=="unique-a"&&selected->currentText()=="Renamed · Company A",
              "Changing identities lost the linked source or included the empty row");
        rows->selectRow(rows->rowCount()-1);
        save.findChild<QPushButton*>("fileManagerSourceUp")->click();
        save.findChild<QToolButton*>("fileManagerUserGroup")->click();
        save.buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(save.result()==QDialog::Accepted,"Cannot confirm collapsed source groups");
        const auto preferences=zima::app::ApplicationSettings::load(directory.path()).file_manager;
        check(preferences.company_logo==logo_path,"Selected company logo did not persist across reload");
        check(preferences.identities.size()==2&&preferences.identities.first().company=="Company A"&&
              preferences.identities.first().name=="Renamed"&&preferences.identities.last().name=="Last"&&
              !preferences.identities.last().id.isEmpty()&&preferences.identities.last().id!="unique-a","Identity lost on reload");
        const auto& loaded=preferences.sources;
        check(loaded.size()==count+2,"Saving inserted group labels or discarded sources");
        for(int i=0;i<count;++i){
            const auto& original=input.file_manager.sources.at(i);
            const auto saved=std::ranges::find(loaded,original.id,&zima::app::FileManagerSource::id);
            check(saved!=loaded.end()&&saved->factory&&saved->path==original.path&&
                  saved->enabled==original.enabled&&saved->read_only==original.read_only,
                  "Saving collapsed sources changed factory settings");
        }
        check(loaded[count-1].id=="engineering_tables","Engineering tables changed position");
        const auto& a=loaded.last();const auto& b=loaded[count];
        check(!a.factory&&a.id=="custom-a"&&a.name=="Čepy"&&a.path=="Pins"&&a.enabled&&!a.read_only&&a.part_library&&!b.part_library&&
              a.storage&&a.storage_identity=="unique-a"&&b.storage_identity.isEmpty()&&!b.storage&&!b.factory&&b.id=="custom-b"&&b.path==directory.path()&&!b.enabled&&b.read_only,
              "Saving collapsed groups changed personal sources, order or permissions");
        std::cout<<"Collapsed source groups, paths, flags and order survived OK and reload\n";
        zima::app::apply_application_translations(application,original_settings);
        std::cout<<"Browser native pixels, stable windows, themes, tabs and five-language settings width passed\n";return 0;
    } catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
