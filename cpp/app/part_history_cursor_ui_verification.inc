static void verify_part_history_cursor(QApplication& application,AssemblyWorkspaceWindow& initial_window,
        const std::filesystem::path& directory) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    auto part=document::PartDocument::create_default();
    document::BodyHistoryGraph graph;const auto body=graph.create_body("Cursor references");
    auto base=test::rectangular_feature(part,{10,10,10});
    auto source=test::rectangular_feature(part,{2,2,2});source.placement.x=20;
    part.history={base,source};
    for(const auto& item:part.history)graph.insert({document::PartHistoryKind::Feature,item.id});
    part.set_body_history(graph);kernel::OcctKernel fixture_kernel;
    auto calculated=workspace::calculate_part_with_resolved_references(fixture_kernel,part);
    const auto face=std::ranges::find_if(calculated.back().mesh.original_references.triangle_references,
        [&](const auto& reference){return reference.owner_id==source.id;});
    check(face!=calculated.back().mesh.original_references.triangle_references.end(),"GUI cursor source face missing");
    auto target=test::rectangular_feature(part,{1,1,1});
    target.placement.references={{{},face->owner_id,face->semantic_key}};
    part.history.push_back(target);part.insert_history_entry(document::PartHistoryKind::Feature,target.id);
    calculated=workspace::calculate_part_with_resolved_references(fixture_kernel,part,&calculated);
    check(calculated.back().calculation_errors.empty(),"GUI cursor reference fixture failed");
    const auto path=directory/"part-cursor_SKELETON.prtz";part.save(path,calculated);
    const auto exercise=[&](AssemblyWorkspaceWindow& window,std::size_t cursor,bool body_adapter) {
        window.resize(1366,900);window.show();
        check(window.open_document_path(QString::fromStdWString(path.wstring())),"Cursor Part cannot open");flush();
        auto* tree=dynamic_cast<HistoryTreeWidget*>(window.findChild<QTreeWidget*>("documentTree"));
        auto* activity=ui::OperationActivity::find(&window);check(tree&&activity,"Cursor controls missing");
        const auto palette=application.palette();
        const auto restore_palette=qScopeGuard([&]{application.setPalette(palette);});
        QTreeWidgetItem* root{};
        for(QTreeWidgetItemIterator it(tree);*it;++it)
            if((*it)->data(0,Qt::UserRole+3)=="part-result-body"){root=*it;break;}
        check(root,"Skeleton root missing");
        for(bool dark:{true,false}) {
            auto themed=palette;themed.setColor(QPalette::Window,dark?QColor(30,30,30):QColor(240,240,240));
            themed.setColor(QPalette::WindowText,dark?Qt::white:Qt::black);application.setPalette(themed);
            const auto open=root->icon(0).pixmap(24,24,QIcon::Normal,QIcon::On).toImage();
            check(open==root->icon(0).pixmap(24,24,QIcon::Normal,QIcon::Off).toImage(),"Expanded Skeleton used a checked-button icon");
            int pixels{};
            for(int y=0;y<open.height();++y)for(int x=0;x<open.width();++x) {
                const auto color=open.pixelColor(x,y);if(color.alpha()<200)continue;
                ++pixels;check(dark?color.lightness()>240:color.lightness()<15,"Skeleton outline has wrong theme contrast");
            }
            check(pixels>20,"Skeleton outline missing");
        }
        application.setPalette(palette);
        // Hold one real calculation worker at the scheduling boundary. This
        // deterministic test delay is confined to the verifier, not the product.
        const auto started=activity->started,finished=activity->finished;
        std::unique_ptr<workspace::CalculationExecutionScope> runner;
        bool held=false,visible=false,seconds=false;int paints{};
        activity->started=[&]{
            if(started)started();
            runner=std::make_unique<workspace::CalculationExecutionScope>([&](auto task) {
                const bool pause=!held;held=true;
                ui::run_background_task([task=std::move(task),pause] {
                    if(pause)std::this_thread::sleep_for(std::chrono::milliseconds(1250));
                    task();
                });
            });
        };
        activity->finished=[&]{runner.reset();if(finished)finished();};
        const auto restore=qScopeGuard([&]{runner.reset();activity->started=started;activity->finished=finished;});
        QTimer observer;observer.setInterval(40);
        QObject::connect(&observer,&QTimer::timeout,&window,[&] {
            if(activity->active()&&activity->overlay()->isVisible()) {
                visible=true;++paints;
                seconds|=activity->overlay()->property("elapsedSeconds").toLongLong()>=1;
            }
        });observer.start();
        if(body_adapter)tree->body_cursor_moved(QString::fromStdString(body),cursor);
        else tree->history_cursor_moved(cursor);
        observer.stop();flush();
        check(held&&visible&&seconds&&paints>3,"Cursor calculation did not keep azure seconds responsive");
        check(!activity->active()&&!activity->overlay()->isVisible(),"Cursor activity did not stop");
        for(QTreeWidgetItemIterator it(tree);*it;++it) {
            const auto id=(*it)->data(0,Qt::UserRole).toString().toStdString();
            if(id==source.id||id==target.id)check(!(*it)->data(0,missing_reference_role).toBool(),"Deferred or valid resumed reference is red");
        }
        const auto query=window.execute_console_command("history.list");check(query.ok&&query.data.at("cursor")==cursor,"Cursor adapter lost boundary");
        check(window.execute_console_command("save").ok,"Cursor save failed");flush();
        std::vector<kernel::BodyResult> cache;const auto reopened=document::PartDocument::load(path,&cache);
        check(cache.size()==cursor&&reopened.history.size()==3,"GUI cursor save changed definition count or calculation boundary");
        std::cout<<"Part cursor GUI direction="<<(cursor==1?"backward":"forward")<<" responsive_ticks="<<paints<<" seconds="<<seconds<<" boundaries="<<cache.size()<<std::endl;
    };
    exercise(initial_window,1,true);
    AssemblyWorkspaceWindow forward(QString::fromStdWString(directory.wstring()));
    exercise(forward,3,false);
    check(forward.execute_console_command("undo").ok,"Cursor Undo failed");flush();
    auto* tree=forward.findChild<QTreeWidget*>("documentTree");
    for(QTreeWidgetItemIterator it(tree);*it;++it)
        if((*it)->data(0,Qt::UserRole).toString().toStdString()==target.id)
            check(!(*it)->data(0,missing_reference_role).toBool(),"Cursor Undo restored false red state");
    check(forward.execute_console_command("redo").ok,"Cursor Redo failed");flush();
    std::cout<<"Part cursor GUI: deferred reference diagnostics, both cursor adapters, azure seconds in both directions, save/reopen and Undo/Redo passed\n";
}
