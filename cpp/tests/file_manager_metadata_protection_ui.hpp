#pragma once

static void verify_metadata_protection(QApplication& application) {
    const auto flush=[&] {
        application.processEvents();
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        application.processEvents();
    };
    const auto contents=[](const QString& path) {
        QFile file(path);check(file.open(QIODevice::ReadOnly),"Cannot read metadata fixture");return file.readAll();
    };
    for(const char* language:{"cs","en","de","fr","ru"})for(int protection:{0,1,2}) {
        QTemporaryDir fixture;check(fixture.isValid(),"Cannot create metadata protection fixture");
        const QString root=fixture.path(),folder=fixture.filePath("library/child"),parent=fixture.filePath("library");
        QDir().mkpath(folder+"/0000-index");QDir().mkpath(parent+"/0000-index");
        const QString metadata_path=folder+"/0000-index/metadata.ini";
        {
            QSettings metadata(metadata_path,QSettings::IniFormat);
            metadata.setValue("Directory/Label/en","Original");
            metadata.setValue("Directory/Parameters","native_length");
            metadata.setValue("Parts/PANEL/native_length","777");
            if(protection==1)metadata.setValue("Directory/PreventRemoval",true);
            metadata.sync();
        }
        if(protection==2) {
            QSettings metadata(parent+"/0000-index/metadata.ini",QSettings::IniFormat);
            metadata.setValue("Directory/PreventRemoval",true);metadata.sync();
        }
        {QSettings ini(root+"/config.ini",QSettings::IniFormat);ini.setValue("Application/Language",language);ini.sync();}
        const auto localized=zima::app::ApplicationSettings::load(root);
        zima::app::apply_application_translations(application,localized);
        zima::app::ApplicationSettings settings;settings.language=language;settings.file_manager.default_view="files";
        settings.file_manager.sources={{"library","Library",parent,parent,true,protection==0,false}};
        touch(folder+"/PANEL.prtz");
        const auto before=contents(metadata_path);
        // A protected source must stay protected even when its child becomes Home.
        zima::app::FileManagerTab manager(settings,folder,folder);manager.resize(1100,700);manager.show();flush();
        int native_edits=0;
        manager.native_parameters_requested=[](const QString&) {
            zima::app::FileManagerNativeParameters value;value.order={"native_length"};
            value.values.insert("native_length","125");return value;
        };
        manager.native_parameter_edit_requested=[&](const QString&,const QString&,const QString&){++native_edits;return QString{};};
        manager.refresh_contents();flush();
        check(!zima::app::file_manager_can_write(settings,folder,folder)&&
            !zima::app::file_manager_can_write(settings,folder,folder,true),"Working Home bypassed metadata protection");
        auto* files=manager.findChild<QTreeWidget*>("fileManagerFiles");
        check(files&&files->topLevelItemCount()==1&&files->columnCount()==6,"Metadata fixture file/column missing");
        auto* item=files->topLevelItem(0);const auto cell=files->indexFromItem(item,5);
        QStyleOptionViewItem option;
        check(!(item->flags()&Qt::ItemIsEditable)&&!files->itemDelegate()->createEditor(files,option,cell),
            "Protected native parameter offers an editor");
        QLineEdit forced;forced.setText("999");files->itemDelegate()->setModelData(&forced,files->model(),cell);
        check(native_edits==0&&contents(metadata_path)==before,"Protected native mirror or forced delegate wrote metadata");
        const auto open=[&](bool project_enabled=false) {
            // Home is represented by the working folder in the tree. Its old
            // source-list row is hidden and has no clickable rectangle.
            auto* trees=manager.findChild<QStackedWidget*>("fileManagerSourceTrees");
            auto* tree=trees?qobject_cast<QTreeView*>(trees->currentWidget()):nullptr;
            check(tree&&tree->currentIndex().isValid(),"Working folder tree selection missing");
            QTimer::singleShot(0,[&manager,project_enabled] {
                auto* menu=manager.findChild<QMenu*>("fileManagerTreeMenu");check(menu,"Metadata tree menu missing");
                auto* project=menu->findChild<QAction*>("fileManagerDirectoryProject");
                auto* create=menu->findChild<QAction*>("fileManagerNewSubdirectory");
                auto* remove=menu->findChild<QAction*>("fileManagerDeleteDirectory");
                check(project&&project->isEnabled()==project_enabled,"Project overview bypassed protection");
                check(create&&create->isEnabled()==project_enabled,"New folder bypassed protection");
                check(remove&&!remove->isEnabled(),"Working root offered deletion");
                menu->setActiveAction(menu->findChild<QAction*>("fileManagerDirectoryProperties"));
                QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);
            });
            tree->customContextMenuRequested(tree->visualRect(tree->currentIndex()).center());flush();
            auto* dialog=manager.findChild<QDialog*>("fileManagerDirectoryEditor");check(dialog,"Metadata inspector missing");return dialog;
        };
        auto* dialog=open();
        auto* notice=dialog->findChild<QLabel*>("fileManagerMetadataProtectionNotice");
        const auto translated=localized.qt_translations.value("The folder is protected. Unlock it before editing metadata.");
        check(notice&&!translated.isEmpty()&&notice->text()==translated,"Protected metadata notice was not localized");
        for(const char* name:{"fileManagerDirectoryLabel_en","fileManagerDirectoryLogo","fileManagerDirectoryLogoBrowse",
                "fileManagerDirectoryLogoMode","fileManagerDirectoryParameters","fileManagerDirectoryPreview",
                "fileManagerDirectoryPreviewBrowse","fileManagerDirectoryParameterUp","fileManagerDirectoryParameterDown"}) {
            const auto* field=dialog->findChild<QWidget*>(name);
            check(field&&!field->isEnabled(),"Protected metadata control remains editable");
        }
        const auto label_text=localized.qt_translations.value("Hlavní obrázek");
        check(!label_text.isEmpty()&&std::ranges::any_of(dialog->findChildren<QLabel*>(),
            [&](const auto* label){return label->text()==label_text;}),"Main image label missing");
        auto* lock=dialog->findChild<QCheckBox*>("fileManagerDirectoryPreventRemoval");
        check(lock&&lock->isEnabled()==(protection==1),"Own lock and inherited/source lock are not distinguished");
        dialog->findChild<QLineEdit*>("fileManagerDirectoryLabel_en")->setText("Forbidden");
        dialog->findChild<QLineEdit*>("fileManagerDirectoryLogo")->setText("forbidden.svg");
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(contents(metadata_path)==before&&!QFileInfo::exists(folder+"/0000-index/logo.svg"),
            "Accepting a readonly inspector wrote metadata or copied a logo");
        if(protection!=1)continue;
        dialog=open();lock=dialog->findChild<QCheckBox*>("fileManagerDirectoryPreventRemoval");lock->setChecked(false);
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
        check(contents(metadata_path)==before,"Cancelling unlock changed metadata");
        manager.native_parameters_requested={};manager.refresh_contents();
        dialog=open();dialog->findChild<QCheckBox*>("fileManagerDirectoryPreventRemoval")->setChecked(false);
        dialog->findChild<QLineEdit*>("fileManagerDirectoryLabel_en")->setText("Still forbidden");
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        {
            QSettings metadata(metadata_path,QSettings::IniFormat);
            check(!metadata.value("Directory/PreventRemoval").toBool()&&metadata.value("Directory/Label/en")=="Original"&&
                metadata.value("Parts/PANEL/native_length")=="777","Unlocking changed pending protected metadata");
        }
        dialog=open(true);auto* label=dialog->findChild<QLineEdit*>("fileManagerDirectoryLabel_en");
        check(label->isEnabled(),"Reopening after unlock did not restore metadata editing");label->setText("Allowed");
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        {QSettings metadata(metadata_path,QSettings::IniFormat);check(metadata.value("Directory/Label/en")=="Allowed","Unlocked metadata edit did not save");}
        dialog=open(true);dialog->findChild<QLineEdit*>("fileManagerDirectoryLabel_en")->setText("Racing edit");
        {QSettings metadata(metadata_path,QSettings::IniFormat);metadata.setValue("Directory/PreventRemoval",true);metadata.sync();}
        const auto relocked=contents(metadata_path);
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(contents(metadata_path)==relocked,"An open editor wrote or unlocked a folder protected after opening");
    }
    std::cout<<"Metadata protection: source/own/inherited locks, nested Home, native mirrors/delegates, labels/logos/parameters/project, unlock/Cancel and concurrent protection in five languages passed\n";
}
