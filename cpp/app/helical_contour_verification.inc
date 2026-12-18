// Actual command lifecycle and mouse input for noncircular H features.
int verify_helical_contours(QApplication& application,zima::app::AssemblyWorkspaceWindow& window,
        const std::filesystem::path& directory) {
    namespace d=zima::document;namespace s=zima::sketcher;namespace k=zima::kernel;
    using zima::app::HelicalSweepDialog;
    auto* view=dynamic_cast<zima::viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));
    auto* tree=window.findChild<QTreeWidget*>("documentTree");
    if(!verify(view&&tree,"Generalized H viewer/tree unavailable"))return 1;
    const auto mouse=[&](QPointF p,QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons held){
        QMouseEvent event(type,p,QPointF(view->mapToGlobal(p.toPoint())),button,held,Qt::NoModifier);QApplication::sendEvent(view,&event);application.processEvents();
    };
    const auto screen=[&](const s::Sketch& frame,double x,double y){
        const auto local=[&](QPointF p){const auto ray=view->ray_at(p);return frame.intersect_ray(ray->first,ray->second).value();};
        const auto a=local({0,0}),b=local({100,0}),c=local({0,100});
        const double ux=(b[0]-a[0])/100,uy=(b[1]-a[1])/100,vx=(c[0]-a[0])/100,vy=(c[1]-a[1])/100,det=ux*vy-uy*vx;
        return QPointF(((x-a[0])*vy-(y-a[1])*vx)/det,(ux*(y-a[1])-uy*(x-a[0]))/det);
    };
    const auto settle=[&]{QEventLoop loop;QTimer::singleShot(950,&loop,&QEventLoop::quit);loop.exec();};
    const auto row_for=[&](const std::string& id){for(QTreeWidgetItemIterator it(tree);*it;++it)
        if((*it)->data(0,Qt::UserRole).toString().toStdString()==id&&(*it)->data(0,Qt::UserRole+3)=="part-container")return *it;return static_cast<QTreeWidgetItem*>(nullptr);};
    for(bool rectangle:{false,true})for(bool curve:{false,true}) {
        const auto label=std::string(rectangle?"rounded":"ellipse")+(curve?"-curve":"-sweep");
        const auto file=directory/(label+".prtz");auto doc=d::PartDocument::create_default();
        auto background=zima::test::rectangular_feature(doc,{30,30,3});background.placement.x=-80;doc.history.push_back(background);
        k::OcctKernel kernel;doc.save(file,kernel.evaluate_history(doc.kernel_operations()));
        window.show();if(!verify(window.open_document_path(QString::fromStdWString(file.wstring())),"Cannot open generalized H fixture"))return 1;
        application.processEvents();auto* action=window.findChild<QAction*>(curve?"helicalCurveAction":"helicalSweepAction");
        if(!verify(action&&action->isEnabled(),"Generalized H creation command disabled"))return 1;
        const auto calls=k::body_calculation_count.load();QElapsedTimer timer;timer.start();action->trigger();application.processEvents();
        QPointer<HelicalSweepDialog> dialog=dynamic_cast<HelicalSweepDialog*>(window.findChild<QDialog*>("helicalSweepDialog"));
        if(!verify(dialog&&dialog->pending.helical.curve_only==curve,"Wrong generalized H Properties mode"))return 1;
        const auto id=dialog->pending.id;const auto creating=window.execute_console_command("documents").data;
        auto base=s::Sketch::from_serialized(dialog->pending.helical.sketches[0]);std::string initial;
        if(rectangle) {
            const auto sides=base.add_rectangle(-10,-6,10,6);
            for(std::size_t i=0;i<4;++i)static_cast<void>(base.add_corner_fillet(sides[i],sides[(i+1)%4],2));
            initial=base.add_point(10,0);
        }else {
            const auto ellipse=base.add_ellipse(0,0,14,0,0,8);
            if(curve) {
                initial=base.add_point(14,0);
                static_cast<void>(base.add_point_reference_constraint(initial,"sketch_keypoint:ellipse:"+ellipse+":0"));
            } else {
                initial=base.ellipses.front().major_point_id;
                static_cast<void>(base.add_point_on_line_constraint(initial,"sketch_axis:x"));
            }
            base.apply_dimension(base.create_ellipse_radius_dimension(ellipse,true));
        }
        dialog->set_sketch(0,base);dialog->arm_reference(1);application.processEvents();
        base=s::Sketch::from_serialized(dialog->pending.helical.sketches[0]);view->set_view_direction(base.resolved_normal);settle();
        view->fit_points({base.world_point(-18,-12),base.world_point(18,12)});
        const auto at=screen(base,rectangle?10:14,0);
        mouse(at,QEvent::MouseMove,Qt::NoButton,Qt::NoButton);mouse(at,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);mouse(at,QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
        if(!verify(dialog->pending.helical.start_point_id==initial&&dialog->pending.helical.circle_id.empty()&&!dialog->findChild<QWidget*>("helicalCircle"),
            "Generalized H initial point click lost identity or restored circle selector"))return 1;
        auto guide=s::Sketch::from_serialized(dialog->pending.helical.sketches[1]);static_cast<void>(guide.add_segment(0,0,0,16.25));dialog->set_sketch(1,guide);
        if(!curve){auto section=s::Sketch::from_serialized(dialog->pending.helical.sketches[2]);static_cast<void>(section.add_circle(0,0,.4));dialog->set_sketch(2,section);}
        dialog->findChild<QComboBox*>("helicalHandedness")->setCurrentIndex(rectangle?1:0);application.processEvents();
        for(unsigned stage=0;stage<(curve?2u:3u);++stage) {
            dialog->findChild<QPushButton*>(QString("helicalSketch%1").arg(stage))->click();application.processEvents();settle();
            auto* finish=window.findChild<QAction*>("finishSketchAction");
            if(!verify(finish&&finish->isEnabled()&&!dialog->isVisible(),"Generalized H owned Sketch did not enter"))return 1;
            if(stage==0&&!rectangle) {
                const auto frame=s::Sketch::from_serialized(dialog->pending.helical.sketches[0]);
                auto* select=window.findChild<QAction*>("viewSelectionAction");if(select)select->trigger();application.processEvents();
                const auto key=curve?"ellipse:"+frame.ellipses.front().id:"point:"+initial;
                const auto grab=[&](double r){return curve?screen(frame,.8*r,4.8):screen(frame,r,0);};
                double from_x=14;
                for(double target:{15.,13.5,14.5}) {
                    const auto from=grab(from_x),to=grab(target);view->clear_selection();mouse(from,QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
                    for(unsigned i=0;i<32&&(!view->offered_candidate()||view->offered_candidate()->semantic_key!=key);++i) {
                        mouse(from,QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);mouse(from,QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);
                    }
                    if(!verify(view->offered_candidate()&&view->offered_candidate()->semantic_key==key,"Ellipse contour or attached point cannot be selected"))return 1;
                    mouse(from,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);mouse(to,QEvent::MouseMove,Qt::NoButton,Qt::LeftButton);mouse(to,QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);from_x=target;
                }
            }
            finish->trigger();application.processEvents();if(!verify(dialog->isVisible(),"Generalized Sketch did not return to Properties"))return 1;
            if(stage==0&&!rectangle) {
                const auto edited=s::Sketch::from_serialized(dialog->pending.helical.sketches[0]);
                if(!verify(std::abs(edited.ellipses.front().major_radius-14.5)<.03&&dialog->pending.helical.start_point_id==initial,
                    "Three actual ellipse drags failed to update winding while preserving initial identity"))return 1;
            }
        }
        if(!verify(k::body_calculation_count.load()==calls&&window.execute_console_command("documents").data==creating,
            "Generalized H draft calculated material or committed history"))return 1;
        const auto draft_ms=timer.nsecsElapsed()/1e6;
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();application.processEvents();
        if(!verify(!dialog||!dialog->isVisible(),"Generalized H OK failed"))return 1;
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        auto* save=window.findChild<QAction*>("saveDocumentAction");save->trigger();application.processEvents();
        std::vector<k::BodyResult> bodies;auto stored=d::PartDocument::load(file,&bodies);const auto* feature=stored.find_container(id);
        if(!verify(feature&&feature->helical.curve_only==curve&&feature->helical.start_point_id==initial,"Generalized H native file lost definition"))return 1;
        const auto authored=feature->helical;const auto before=window.execute_console_command("documents").data;const auto before_calls=k::body_calculation_count.load();
        for(bool cancel:{true,false}) {
            auto* row=row_for(id);if(!verify(row,"Generalized H missing in Tree"))return 1;
            timer.restart();window.show_tree_item_properties(row);application.processEvents();const auto open_ms=timer.nsecsElapsed()/1e6;
            dialog=dynamic_cast<HelicalSweepDialog*>(window.findChild<QDialog*>("helicalSweepDialog"));
            if(!verify(dialog&&dialog->pending.helical==authored,"Generalized H Properties changed authored definition"))return 1;
            if(cancel)dialog->findChild<QDoubleSpinBox*>("helicalPitch")->setValue(7);
            timer.restart();dialog->buttons()->button(cancel?QDialogButtonBox::Cancel:QDialogButtonBox::Ok)->click();application.processEvents();
            const auto close_ms=timer.nsecsElapsed()/1e6;QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
            if(window.execute_console_command("documents").data!=before||k::body_calculation_count.load()!=before_calls)
                std::cerr<<"Generalized H cancel="<<cancel<<" calls "<<before_calls<<" -> "<<k::body_calculation_count.load()
                    <<" before="<<before.dump()<<" after="<<window.execute_console_command("documents").data.dump()<<std::endl;
            if(!verify(window.execute_console_command("documents").data==before&&k::body_calculation_count.load()==before_calls,
                "Generalized H Cancel/unchanged OK changed revision or calculated material"))return 1;
            std::cout<<label<<" cancel="<<cancel<<" open_ms="<<open_ms<<" close_ms="<<close_ms<<std::endl;
        }
        auto* undo=window.findChild<QAction*>("undoAction");auto* redo=window.findChild<QAction*>("redoAction");
        undo->trigger();application.processEvents();if(!verify(!row_for(id),"Generalized H creation Undo did not remove feature"))return 1;
        redo->trigger();application.processEvents();if(!verify(row_for(id)!=nullptr,"Generalized H creation Redo did not restore feature"))return 1;
        view->set_standard_view(zima::viewer::StandardView::Isometric);settle();std::vector<k::Vec3> points;
        for(const auto& edge:d::PartDocument::helical_preview_edges(*feature))points.insert(points.end(),edge.points.begin(),edge.points.end());view->fit_points(points);
        application.processEvents();window.grab().save(QString::fromStdWString((directory/(label+".png")).wstring()));
        std::cout<<"Generalized H GUI "<<label<<" passed, draft_with_camera_waits_ms="<<draft_ms<<std::endl;
    }
    return 0;
}
