Q_NEVER_INLINE static int verify_routing_ports(QApplication& application,AssemblyWorkspaceWindow& window,
        const std::filesystem::path& test_directory) {
    const auto verify=[](bool pass,const char* message){if(!pass)std::cerr<<message<<std::endl;return pass;};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    window.showMaximized();flush();
    try {
        using namespace zima;
        std::filesystem::create_directories(test_directory);
        auto flange=document::PartDocument::create_default();
        auto ring=sketcher::Sketch::create_default();
        static_cast<void>(ring.add_circle(0,0,15));
        static_cast<void>(ring.add_circle(0,0,6));
        auto extrusion=document::PartDocument::create_extrusion_container(ring.id);
        extrusion.extrusion.length_forward=12.;ring.owner_container_id=extrusion.id;
        flange.sketches.push_back(ring);flange.history.push_back(extrusion);
        document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Flange"));
        graph.insert({document::PartHistoryKind::Feature,extrusion.id});flange.set_body_history(graph);
        flange.synchronize_dimension_identifiers();
        kernel::OcctKernel port_engine;
        const auto calculated=port_engine.evaluate_history(flange.kernel_operations());
        const auto file=test_directory/"port.prtz";flange.save(file,calculated);
        auto group=assembly::AssemblyDocument::create_default();
        group.components.push_back(assembly::AssemblyDocument::create_part_occurrence(
            "Port",flange.document_id,file,document::component_source(flange,calculated)));
        const auto assembly_file=test_directory/"port.asmz";group.save(assembly_file);
        for(const auto& input:{file,assembly_file}) {
            if(!verify(window.open_document_path(QString::fromStdString(input.string())),"Port document did not open"))return 1;
            flush();
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());
            view->fit_all();flush();
            window.findChild<QAction*>("relationsAction")->trigger();flush();
            auto* edit=window.findChild<QDialog*>("relationsDialog");
            if(!verify(edit,"Port Relations dialog missing"))return 1;
            auto* button=edit->findChild<QPushButton*>("relationRoutingPort");
            if(!verify(button&&button->menu()&&!button->icon().isNull(),"Port command missing"))return 1;
            QMetaObject::invokeMethod(button->menu(),"aboutToShow",Qt::DirectConnection);
            button->menu()->actions().front()->trigger();flush();
            edit->findChild<QLineEdit*>("routingPortName")->setText("Inlet");
            auto* table=edit->findChild<QTableWidget*>("routingPortReferences");
            for(int row=0;row<2;++row) {
                bool picked=false;
                for(int y=16;y<view->height()&&!picked;y+=16)for(int x=16;x<view->width()&&!picked;x+=16) {
                    const QPointF point(x,y);
                    const auto hits=view->selection_candidates_at(point);
                    if(hits.empty()||hits.front().kind!=viewer::CandidateKind::Face)continue;
                    for(auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                        QMouseEvent mouse(type,point,point,point,type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                            type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                        QApplication::sendEvent(view,&mouse);flush();
                    }
                    picked=table->item(row,2)->text()!=QStringLiteral("…");
                }
                if(!verify(picked,row?"Port cylinder click failed":"Port seat click failed"))return 1;
                auto* eye=table->cellWidget(row,3)->findChild<QToolButton*>();
                if(!verify(eye&&eye->isEnabled(),"Port inspection unavailable"))return 1;
                eye->click();flush();
            }
            edit->findChild<QPushButton*>("routingPortInsert")->click();flush();
            auto* text=edit->findChild<QPlainTextEdit*>("relationsEditor");
            const document::RelationProgram program(text->toPlainText().toStdString());
            if(!verify(program.routing_ports().size()==1&&program.routing_ports()[0].name=="Inlet"&&
                program.routing_ports()[0].references[0].instance_path.empty()==(input==file),
                "Port statement or occurrence path incorrect"))return 1;
            // Reopen the private declaration and exercise the shared replacement controls.
            QMetaObject::invokeMethod(button->menu(),"aboutToShow",Qt::DirectConnection);
            if(!verify(button->menu()->actions().size()==2,"Port edit action missing"))return 1;
            button->menu()->actions().last()->trigger();flush();
            auto* name=edit->findChild<QLineEdit*>("routingPortName");
            if(!verify(name->text()=="Inlet"&&text->isReadOnly(),"Port edit lost private parameters"))return 1;
            const auto width=table->columnWidth(2);
            edit->resize(edit->width()+40,edit->height()+40);flush();
            if(!verify(table->columnWidth(2)>=width&&table->columnWidth(1)==30&&table->columnWidth(3)==30,
                       "Port reference columns stretched incorrectly"))return 1;
            name->setText("Outlet");
            edit->findChild<QPushButton*>("routingPortInsert")->click();flush();
            const document::RelationProgram updated(text->toPlainText().toStdString());
            if(!verify(updated.routing_ports().size()==1&&updated.routing_ports().front().name=="Outlet"&&
                updated.routing_ports().front().references==program.routing_ports().front().references,
                "Port edit lost reference identities"))return 1;
            edit->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            if(!verify(window.execute_console_command("document.relations.get").data.at("relations")=="",
                "Port Cancel committed a draft"))return 1;
        }
        std::cout<<"Part and assembly port picking and Cancel passed"<<std::endl;
        return 0;
    } catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
}
