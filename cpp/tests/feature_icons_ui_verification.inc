// Actual property controls and popup captures, independent of geometry solving.
static void verify_feature_icons(QApplication& application,QWidget& parent) {
    using namespace zima;
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();};
    const auto root=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"config/localization";
    const auto capture=qEnvironmentVariable("ZIMA_VERIFY_ICON_CAPTURE");
    if(!capture.isEmpty())check(QDir().mkpath(capture),"Cannot create icon evidence directory");
    for(const auto* language:{"cs","en","de","fr","ru"}) {
        QFile file(QString::fromStdString((root/(std::string(language)+".qt.json")).generic_string()));
        check(file.open(QIODevice::ReadOnly),"Cannot read feature icon language catalog");
        app::ApplicationSettings settings;settings.language=language;
        const auto messages=QJsonDocument::fromJson(file.readAll()).object();
        for(auto it=messages.begin();it!=messages.end();++it)settings.qt_translations[it.key()]=it.value().toString();
        app::apply_application_translations(application,settings);flush();
        for(const auto* theme:{"light","dark"}) {
            settings.theme=theme;app::apply_application_appearance(application,settings);flush();
            std::vector<std::pair<QString,QImage>> popups;
            const auto combo=[&](app::PrimitivePropertiesDialog& dialog,const char* name) {
                auto* field=dialog.findChild<QComboBox*>(name);check(field,"Missing icon-bearing property field");
                for(int row=0;row<field->count();++row) {
                    const auto icon=field->itemIcon(row).pixmap(32,32,QIcon::Normal).toImage();
                    check(!icon.isNull(),"Property choice has no rendered icon");
                    int ink{};for(int y=0;y<icon.height();++y)for(int x=0;x<icon.width();++x)
                        if(icon.pixelColor(x,y).alpha()>96)++ink;
                    check(ink>8,"Property choice icon is empty");
                    check(!field->itemText(row).isEmpty(),"Property choice has no localized label");
                }
                for(auto* ancestor=field->parentWidget();ancestor;ancestor=ancestor->parentWidget())
                    if(auto* area=qobject_cast<QScrollArea*>(ancestor))area->ensureWidgetVisible(field);
                flush();check(field->isVisible(),"Icon-bearing field is hidden in its supported mode");
                field->showPopup();flush();
                check(field->view()->isVisible(),"Property popup did not open");
                popups.emplace_back(name,field->view()->window()->grab().toImage());
                field->hidePopup();flush();
            };
            {
                auto feature=document::PartDocument::create_feature_container("icon-profile");
                app::PrimitivePropertiesDialog dialog(feature,false,true,[](auto){},&parent);
                dialog.show();flush();const auto before=dialog.pending_value().feature;
                combo(dialog,"featureResult");combo(dialog,"featureSideMode0");combo(dialog,"featureSideMode1");
                combo(dialog,"featureSideEnd0");
                check(dialog.pending_value().feature==before,"Inspecting choice popups changed feature values");
                auto* swap=dialog.findChild<QPushButton*>("featureSwapSides");
                check(swap&&swap->text()==QObject::tr("Prohodit strany")&&!swap->icon().isNull(),"Swap sides lost its icon or translation");
                dialog.findChild<QComboBox*>("featureSideMode0")->setCurrentIndex(2);flush();combo(dialog,"featureSideEnd0");
                if(!capture.isEmpty())dialog.grab().save(capture+"/feature-"+language+"-"+theme+".png");
            }
            for(const bool threaded:{false,true}) {
                auto feature=threaded?document::PartDocument::create_thread_container():document::PartDocument::create_hole_container();
                feature.hole.thread_enabled=true;
                app::PrimitivePropertiesDialog dialog(feature,false,true,[](auto){},&parent);dialog.show();flush();
                if(threaded){combo(dialog,"threadEnd");combo(dialog,"openingDirection");}
                else {combo(dialog,"holeBoreEnd");combo(dialog,"holeThreadEnd");}
                if(!capture.isEmpty())dialog.grab().save(capture+(threaded?"/thread-":"/hole-")+language+"-"+theme+".png");
            }
            if(!capture.isEmpty()) {
                int width=0,height=0;
                for(const auto& [label,popup]:popups){width=std::max(width,popup.width());height+=popup.height()+30;}
                QImage sheet(width,height,QImage::Format_RGB32);sheet.fill(application.palette().color(QPalette::Window));
                QPainter painter(&sheet);painter.setPen(application.palette().color(QPalette::WindowText));int y=0;
                for(const auto& [label,popup]:popups){painter.drawText(4,y+22,label);painter.drawImage(0,y+30,popup);y+=popup.height()+30;}
                painter.end();check(sheet.save(capture+"/choices-"+language+"-"+theme+".png"),"Cannot save actual property popups");
            }
            std::cout<<"Feature/Opening icons and actual popups "<<language<<' '<<theme<<" passed\n";
        }
    }
}
