static int verify_sheet_transform_ui(QApplication& application,AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    try {
        const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        const auto path=directory/"sheet-transform-ui.prtz";
        auto fixture=document::PartDocument::load("build/sheet-transform-contract/chain.prtz");fixture.save(path);
        const auto bend=std::ranges::find(fixture.history,document::FeatureKind::Bend,&document::HistoryContainer::feature_kind);
        check(bend!=fixture.history.end(),"Conversion GUI fixture has no Bend");const auto id=bend->id;
        window.showMaximized();check(window.open_document_path(QString::fromStdString(path.string())),"Conversion GUI fixture failed to open");flush();
        const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
            auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",args}}.dump()));
            if(!result.ok)throw std::runtime_error(result.message);flush();return result.data;
        };
        run("body.activate",{{"body",fixture.body_owner_for_object(id)->scope.id}});run("regenerate");
        const auto invoke=[&](bool cancel) {
            auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==id&&(*it)->data(0,Qt::UserRole+3)=="part-container"){row=*it;break;}
            check(row,"Conversion GUI row missing");tree->setCurrentItem(row);tree->scrollToItem(row);flush();bool invoked=false;
            QTimer::singleShot(0,&window,[&] {
                auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
                auto* action=menu->findChild<QAction*>("transformSheetFeatureAction");
                if(!action||!action->isEnabled()){menu->close();return;}
                if(cancel){invoked=true;menu->close();return;}
                auto* submenu=qobject_cast<QMenu*>(action->parent());if(!submenu){menu->close();return;}
                menu->setActiveAction(submenu->menuAction());
                QKeyEvent right(QEvent::KeyPress,Qt::Key_Right,Qt::NoModifier);QApplication::sendEvent(menu,&right);
                submenu->setActiveAction(action);invoked=true;
                QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(submenu,&enter);
            });
            tree->customContextMenuRequested(tree->visualItemRect(row).center());flush();
            check(invoked,"Transform to submenu did not expose the conversion");
        };
        const auto revision=run("documents");invoke(true);
        check(run("documents")==revision&&!window.findChild<QDialog*>("bendPropertiesDialog"),"Closing the context menu performed an action");
        for(bool revolution:{true,false}) {
            invoke(false);run("save");auto saved=document::PartDocument::load(path);
            const auto expected=revolution?document::FeatureKind::Revolution:document::FeatureKind::Bend;
            check(saved.find_container(id)->feature_kind==expected,"Context conversion did not commit the selected type");
            check(saved.history.size()==fixture.history.size(),"Context conversion replaced downstream history");
            for(const auto& f:saved.history)check(f.placement.reference_valid,"Context conversion lost a dependent placement");
            run("undo");run("save");check(document::PartDocument::load(path).find_container(id)->feature_kind!=expected,"Context conversion Undo failed");
            run("redo");run("save");check(document::PartDocument::load(path).find_container(id)->feature_kind==expected,"Context conversion Redo failed");
            window.grab().save(QString::fromStdString((directory/(revolution?"sheet-transform-revolution.png":"sheet-transform-bend.png")).string()));
        }
        std::cout<<"Sheet transform GUI: context submenu, dismissal, both directions, chain references, native save/reopen and Undo/Redo passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
