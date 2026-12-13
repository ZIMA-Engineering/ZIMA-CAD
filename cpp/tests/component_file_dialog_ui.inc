#include "component_file_dialog.hpp"

void verify_component_file_dialog(QApplication& application) {
    using namespace zima::app;
    QTemporaryDir directory;check(directory.isValid(),"Cannot create component picker fixture");
    const auto write=[&](const QString& name,const QByteArray& bytes){
        QFile file(directory.filePath(name));check(file.open(QIODevice::WriteOnly),"Cannot write picker fixture");file.write(bytes);
    };
    QDir().mkpath(directory.filePath("0000-index"));
    QDir().mkpath(directory.filePath("Child folder"));
    write("chosen.prtz","synthetic part");write("other.asmz","synthetic assembly");
    write("layout_skeleton.prtz","synthetic skeleton");write("drawing.drwz","synthetic drawing");
    write("0000-index/index.html","<html><body><a id='choose' href='../chosen.prtz'>Choose component</a></body></html>");
    QWidget owner;owner.resize(1500,1000);owner.show();
    const auto flush=[&]{application.processEvents();};
    const auto wait=[&](auto ready,const char* message){QElapsedTimer timer;timer.start();while(!ready()&&timer.elapsed()<10000){flush();QThread::msleep(5);}check(ready(),message);};
    for(const auto* language:{"cs","en","de","fr","ru"}) {
        ApplicationSettings settings;settings.language=language;settings.file_manager.default_view="files";
        QFile catalog(QString("config/localization/%1.qt.json").arg(language));check(catalog.open(QIODevice::ReadOnly),"Picker translation catalog missing");
        const auto entries=QJsonDocument::fromJson(catalog.readAll()).object();
        for(auto it=entries.begin();it!=entries.end();++it)settings.qt_translations.insert(it.key(),it.value().toString());
        apply_application_translations(application,settings);
        for(bool skeleton:{false,true}) {
            ComponentFileDialog picker(settings,directory.path(),skeleton,&owner);
            picker.show();flush();
            check(picker.parentWidget()==&owner&&(picker.windowFlags()&Qt::WindowType_Mask)==Qt::SubWindow,
                "Component picker is not the shared internal window");
            check(picker.windowTitle()==settings.qt_translations.value("Vložit komponentu",QString::fromUtf8("Vložit komponentu")),
                "Component picker title is not localized");
            auto* table=picker.findChild<QTreeWidget*>("fileManagerFiles");
            auto* tabs=picker.findChild<QTabWidget*>("fileManagerViews");
            check(table&&tabs&&tabs->count()==2,"Picker lost Overview/Files tabs");
            check(table->selectionMode()==QAbstractItemView::SingleSelection&&table->editTriggers()==QAbstractItemView::NoEditTriggers,
                "Picker permits ambiguous selection or metadata editing");
            for(const auto* name:{"fileManagerNewDirectory","fileManagerCopy","fileManagerMove","fileManagerDelete"})
                check(!picker.findChild<QPushButton*>(name)->isVisible(),"Picker exposed file mutation actions");
            auto* settings_action=picker.findChild<QAction*>("fileManagerSettings");
            auto* set_working=picker.findChild<QToolButton*>("fileManagerUseCurrentDirectory");
            check(settings_action&&!settings_action->isVisible()&&set_working&&!set_working->isVisible(),
                "Component picker exposed File Manager settings or working directory changes");
            auto* ok=picker.buttons()->button(QDialogButtonBox::Ok);
            check(!ok->isEnabled(),"Picker OK is enabled without a selected file");
            QTreeWidgetItem* selected{};int visible=0;
            for(int i=0;i<table->topLevelItemCount();++i) {
                auto* item=table->topLevelItem(i);if(item->isHidden()||item->data(0,Qt::UserRole+3).toBool())continue;
                ++visible;
                check(!item->data(0,Qt::CheckStateRole).isValid(),"Picker retained multi-file checkboxes");
                if(item->text(0)==(skeleton?"layout_skeleton.prtz":"chosen.prtz"))selected=item;
            }
            check(selected&&visible==(skeleton?1:3),"Picker's native/Skeleton filter is incorrect");
            table->scrollToItem(selected);flush();
            const auto click=table->visualItemRect(selected).center();
            QTest::mouseClick(table->viewport(),Qt::LeftButton,Qt::NoModifier,click);flush();
            check(ok->isEnabled()&&picker.selected_file()==selected->data(0,Qt::UserRole).toString(),"Actual file click did not select the component");
            const auto browser_height=picker.browser()->height();
            picker.resize(1300,850);flush();flush();
            check(owner.rect().contains(picker.geometry())&&table->height()>100,"Picker resize escaped its owner or collapsed its file table");
            const auto browser_bottom=picker.browser()->mapTo(&picker,QPoint(0,picker.browser()->height())).y();
            const auto actions_top=picker.buttons()->mapTo(&picker,QPoint{}).y();
            check(picker.browser()->height()>browser_height&&actions_top-browser_bottom>=0&&actions_top-browser_bottom<=24,
                "Component browser left unused height above OK/Cancel");
            if(!skeleton&&QString::fromLatin1(language)=="cs")
                check(picker.grab().save(QDir::current().filePath("Projects/test/component-browser-compact.png")),"Compact picker capture failed");
            if(!skeleton) {
                picker.browser()->navigate(directory.path());flush();
                check(!ok->isEnabled()&&picker.selected_file().isEmpty(),"Directory refresh retained stale selected file");
                tabs->setCurrentIndex(0);flush();
                auto* web=picker.findChild<QWebEngineView*>();check(web,"Picker lost the HTML overview");
                bool clicked=false;
                wait([&]{return web->url().isLocalFile()&&!web->page()->isLoading();},"Picker HTML did not load");
                web->page()->runJavaScript("document.getElementById('choose').click();true",[&](const QVariant& value){clicked=value.toBool();});
                wait([&]{return clicked&&picker.selected_file().endsWith("chosen.prtz");},"HTML native link did not select a component in the picker");
                check(tabs->currentIndex()==1&&ok->isEnabled(),"HTML selection did not reveal the selected file");
            }
            bool accepted=false;QObject::connect(&picker,&QDialog::accepted,[&]{accepted=true;});
            if(skeleton){picker.buttons()->button(QDialogButtonBox::Cancel)->click();check(!accepted,"Picker Cancel accepted a file");}
            else {ok->click();check(accepted,"Picker OK did not return selected native file");}
            // Both native kinds and the Skeleton-only path use the same
            // confirmation as OK. Directory double-click only navigates.
            for(const auto& name:skeleton?QStringList{"layout_skeleton.prtz"}:QStringList{"chosen.prtz","other.asmz"}) {
                ComponentFileDialog direct(settings,directory.path(),skeleton,&owner);direct.show();flush();
                auto* files=direct.findChild<QTreeWidget*>("fileManagerFiles");int confirmations=0;
                QObject::connect(&direct,&QDialog::accepted,[&]{++confirmations;});
                const auto find=[&](const QString& wanted){for(int i=0;i<files->topLevelItemCount();++i)
                    if(files->topLevelItem(i)->text(0)==wanted)return files->topLevelItem(i);return static_cast<QTreeWidgetItem*>(nullptr);};
                auto* folder=find("Child folder");check(folder,"Picker folder missing");files->scrollToItem(folder);flush();
                auto at=files->visualItemRect(folder).center();
                QTest::mouseClick(files->viewport(),Qt::LeftButton,Qt::NoModifier,at);
                QTest::mouseDClick(files->viewport(),Qt::LeftButton,Qt::NoModifier,at);flush();
                check(confirmations==0&&direct.isVisible()&&direct.browser()->current_directory()==directory.filePath("Child folder"),"Folder double-click accepted a component");
                direct.browser()->navigate(directory.path());flush();auto* file=find(name);check(file,"Double-click file missing");
                files->scrollToItem(file);flush();at=files->visualItemRect(file).center();
                QTest::mouseClick(files->viewport(),Qt::LeftButton,Qt::NoModifier,at);flush();
                check(confirmations==0&&direct.buttons()->button(QDialogButtonBox::Ok)->isEnabled(),"Single component click confirmed insertion");
                QTest::mouseDClick(files->viewport(),Qt::LeftButton,Qt::NoModifier,at);flush();
                check(confirmations==1&&direct.selected_file()==directory.filePath(name)&&!direct.isVisible(),"Component double-click did not confirm exactly once");
            }
        }
    }
    check(!QFileInfo::exists(directory.filePath("0000-index/metadata.ini")),"Picker wrote directory metadata while browsing");
    std::cout<<"Component picker: five languages, actual selection, internal resizing, HTML links, filters, OK and Cancel passed\n";
}
