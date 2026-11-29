static int verify_sketch_symmetry_inference_ui(QApplication& application,
        const std::filesystem::path& directory) {
    using namespace zima;
    using K=sketcher::ConstraintKind;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    try {
        unsigned cases{};
        for(int support:{0,1,2})for(bool reverse:{false,true})for(bool construction:{false,true}) {
            auto part=document::PartDocument::create_default();
            auto feature=document::PartDocument::create_sketch_container();
            auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=feature.id;feature.feature.sketch_id=sketch.id;
            const std::array tangent=support==0?std::array{1.,0.}:support==1?std::array{0.,1.}:std::array{.6,.8};
            const std::array normal{-tangent[1],tangent[0]};
            std::string axis=support==0?"sketch_axis:x":"sketch_axis:y";
            if(support==2) {
                axis=sketch.add_segment(-40.*tangent[0],-40.*tangent[1],40.*tangent[0],40.*tangent[1],1e-6,true);
                for(auto& p:sketch.points)p.fixed=true;
            }
            part.history={feature};part.sketches={sketch};document::BodyHistoryGraph graph;
            const auto body=graph.create_body("Symmetry inference");graph.insert({document::PartHistoryKind::Feature,feature.id});part.set_body_history(graph);part.resolve_constructions();
            const auto path=directory/("symmetry-"+std::to_string(cases++)+".prtz");part.save(path);
            app::AssemblyWorkspaceWindow window(QString::fromStdString(document::path_to_utf8(directory)));
            window.setAttribute(Qt::WA_DontShowOnScreen);window.resize(1200,900);window.show();
            check(window.open_document_path(QString::fromStdString(document::path_to_utf8(path))),"Symmetry fixture cannot open");flush();
            check(activate_test_body(application,window,body),"Symmetry Body unavailable");flush();
            auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
            for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==sketch.id&&(*i)->data(0,Qt::UserRole+3)=="part-sketch"){row=*i;break;}
            check(row,"Symmetry Sketch row missing");window.show_tree_item_properties(row);flush();
            window.findChild<QPushButton*>("sketchOpenButton")->click();flush();
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());check(view,"Symmetry View missing");
            // Opening a Sketch animates its camera. A fixed short delay can
            // leave the projection moving between preview and confirmation.
            QElapsedTimer settling;settling.start();
            const auto animating=[&]{return std::ranges::any_of(view->findChildren<QAbstractAnimation*>(),
                [](const auto* animation){return animation->state()==QAbstractAnimation::Running;});};
            while(animating()&&settling.elapsed()<3000) {
                QEventLoop settle;QTimer::singleShot(20,&settle,&QEventLoop::quit);settle.exec();flush();
            }
            check(!animating(),"Symmetry camera animation did not finish");
            view->fit_points({sketch.world_point(-35,-35),sketch.world_point(35,35)});flush();
            const auto local=[&](QPointF pixel){const auto ray=view->ray_at(pixel);check(ray.has_value(),"Symmetry ray missing");const auto p=sketch.intersect_ray(ray->first,ray->second);check(p.has_value(),"Symmetry camera not normal to Sketch");return *p;};
            const auto screen=[&](double x,double y){const auto a=local({0,0}),b=local({100,0}),c=local({0,100});const double ux=(b[0]-a[0])/100,uy=(b[1]-a[1])/100,vx=(c[0]-a[0])/100,vy=(c[1]-a[1])/100,det=ux*vy-uy*vx;return QPointF(((x-a[0])*vy-(y-a[1])*vx)/det,(ux*(y-a[1])-uy*(x-a[0]))/det);};
            const auto mouse=[&](QPointF p,QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons=Qt::NoButton){QMouseEvent e(type,p,QPointF(view->mapToGlobal(p.toPoint())),button,buttons==Qt::NoButton&&type==QEvent::MouseButtonPress?Qt::MouseButtons(button):buttons,Qt::NoModifier);QApplication::sendEvent(view,&e);flush();};
            const auto click=[&](QPointF p){mouse(p,QEvent::MouseMove,Qt::NoButton);mouse(p,QEvent::MouseButtonPress,Qt::LeftButton);mouse(p,QEvent::MouseButtonRelease,Qt::LeftButton);};
            window.findChild<QAction*>(construction?"sketchConstructionAction":"sketchSegmentAction")->trigger();flush();
            const double side=reverse?-1.:1.;
            // Keep the first click outside alignment bands around the authored
            // axis endpoints; this matrix tests reflection, not point alignment.
            const double along=support==2?5.:12.;
            const std::array start{along*tangent[0]-side*20.*normal[0],along*tangent[1]-side*20.*normal[1]};
            const std::array end{along*tangent[0]+side*20.*normal[0],along*tangent[1]+side*20.*normal[1]};
            click(screen(start[0],start[1]));const auto pixel=screen(end[0],end[1]);mouse(pixel,QEvent::MouseMove,Qt::NoButton);
            if(construction && !std::ranges::any_of(view->transient_labels(),[](const auto& label){return label.second.starts_with("S");})) {
                std::cerr<<"Symmetry case support="<<support<<" reverse="<<reverse<<" labels=";
                for(const auto& label:view->transient_labels())std::cerr<<label.second<<';';
                throw std::runtime_error("Construction symmetry did not precede M in preview");
            }
            click(pixel);window.findChild<QAction*>("viewSelectionAction")->trigger();flush();
            const auto* active=window.active_sketch_for_test();check(active&&active->segments.size()==(support==2?2U:1U),"Symmetry creation changed segment count");
            const auto edge=active->segments.back();
            const auto relation=std::ranges::find_if(active->constraints,[&](const auto& c){return c.kind==K::Symmetric&&c.first_point_id==edge.first_point_id&&c.second_point_id==edge.second_point_id&&c.geometry_id==axis;});
            if(construction) {
                if(relation==active->constraints.end())std::cerr<<"Symmetry case support="<<support<<" reverse="<<reverse<<'\n';
                check(relation!=active->constraints.end(),"Construction line did not persist S");
                check(std::ranges::none_of(active->constraints,[](const auto& c){return c.kind==K::Midpoint||c.kind==K::MidpointOnLine;}),"Construction line retained redundant M");
                const auto equation=[&]{const auto* s=window.active_sketch_for_test();const auto* a=s->find_point(edge.first_point_id);const auto* b=s->find_point(edge.second_point_id);check(std::abs((a->x+b->x)*normal[0]+(a->y+b->y)*normal[1])<1e-7&&std::abs((a->x-b->x)*tangent[0]+(a->y-b->y)*tangent[1])<1e-7,"Symmetric endpoint equations differ");};
                equation();
                for(double step:{3.,-2.,4.}) {
                    const auto* s=window.active_sketch_for_test();const auto p=*s->find_point(edge.second_point_id);const auto before=s->serialized();
                    const auto from=screen(p.x,p.y),to=screen(p.x+step*normal[0],p.y+step*normal[1]);
                    mouse(from,QEvent::MouseMove,Qt::NoButton);mouse(from,QEvent::MouseButtonPress,Qt::LeftButton);mouse(to,QEvent::MouseMove,Qt::NoButton,Qt::LeftButton);mouse(to,QEvent::MouseButtonRelease,Qt::LeftButton);
                    check(window.active_sketch_for_test()->serialized()!=before,"Symmetric endpoint did not drag");equation();
                }
            } else if(support<2)check(relation==active->constraints.end()&&std::ranges::any_of(active->constraints,[](const auto& c){return c.kind==K::MidpointOnLine;}),"Ordinary segment lost its existing M inference");
            const auto expected=window.active_sketch_for_test()->serialized();
            window.findChild<QAction*>("finishSketchAction")->trigger();flush();
            for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible())if(auto* buttons=dialog->findChild<QDialogButtonBox*>();buttons&&buttons->button(QDialogButtonBox::Ok)){buttons->button(QDialogButtonBox::Ok)->click();flush();break;}
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            const auto saved=document::PartDocument::load(path);check(saved.sketches.front().serialized()==expected,"Symmetry save/reopen changed definition");
            window.findChild<QAction*>("undoAction")->trigger();flush();window.findChild<QAction*>("redoAction")->trigger();flush();window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            check(document::PartDocument::load(path).sketches.front().serialized()==expected,"Symmetry Undo/Redo changed identity");
        }
        std::cout<<"Construction symmetry GUI: "<<cases<<" axis, endpoint order and ordinary-line cases; creation, preview, repeated drag, save/reopen and Undo/Redo passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<"Construction symmetry GUI: "<<e.what()<<'\n';return 1;}
}
