static int verify_sketch_check_ui(QApplication& application,const std::filesystem::path& directory) {
    using namespace zima::sketcher;
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    try {
        QElapsedTimer timer;
        timer.start();
        int cases = 0;
        for (const bool reverse : {false,true}) for (const bool negative : {false,true})
        for (const bool locked : {false,true}) for (const bool vertical : {false,true}) {
            auto sketch=Sketch::create_default();
            const auto sid=sketch.add_segment(4,3,negative ? -12 : 20,negative ? -5 : 11);
            const auto a=sketch.points[reverse ? 1:0].id;
            const auto b=sketch.points[reverse ? 0:1].id;
            const auto kind=vertical ? DimensionKind::DistanceX : DimensionKind::DistanceY;
            auto driver=sketch.create_point_dimension(a,b,kind);
            driver.locked=locked;
            sketch.apply_dimension(driver);
            const auto other=sketch.add_segment(40,40,59,48);
            const auto other_dimension=sketch.create_segment_dimension(other);
            sketch.apply_dimension(other_dimension);
            const auto before=sketch.serialized();
            SketchCheck manual(sketch);
            check(manual.solution && manual.status.remaining_degrees_of_freedom==6 && !manual.changed(),"Incorrect free sketch rank");
            const auto edit=[=](auto& s) {
                static_cast<void>(s.add_segment_constraint(sid,vertical ? ConstraintKind::Vertical : ConstraintKind::Horizontal));
            };
            SketchCheck trial(sketch,edit);
            check(!trial.solution && trial.conflict==std::set<std::string>{"dimension:"+driver.id},"Unrelated dimension in conflict set");
            check(trial.rows.front().can_reference==!locked,"Locked dimension role changed");
            trial.rows.front().action=locked ? SketchCheck::Action::Remove : SketchCheck::Action::Reference;
            trial.evaluate();
            check(trial.solution && trial.conflict.empty(),"Repair did not keep pending constraint");
            check(sketch.serialized()==before,"Trial mutated source");
            auto fixed=Sketch::from_serialized(trial.solution->serialized());
            for(int i=1;i<=3;++i) {
                const auto old=*fixed.find_point(a);
                check(fixed.move_point(a,old.x+1,old.y+2),"Repaired free point would not move");
                const auto* p=fixed.find_point(a);const auto* q=fixed.find_point(b);
                check(std::hypot(p->x-old.x,p->y-old.y)>0.1 &&
                      std::abs(vertical ? p->x-q->x : p->y-q->y)<1e-6,"Repair lost direction on drag");
                check(fixed.set_dimension_value(other_dimension.id,20+i),"Independent edit failed");
                const auto& u=fixed.points[2];const auto& v=fixed.points[3];
                check(std::abs(std::hypot(u.x-v.x,u.y-v.y)-(20+i))<1e-6,"Independent length changed");
            }
            trial.rows.front().action=SketchCheck::Action::Keep;
            trial.evaluate();
            check(!trial.solution && !trial.conflict.empty(),"Restoring the old dimension must reopen the conflict");
            auto duplicate=sketch.create_point_dimension(a,b,kind);
            SketchCheck replace(sketch,[duplicate](auto& s){s.apply_dimension(duplicate);},duplicate.id);
            check(!replace.solution && replace.conflict.contains("dimension:"+driver.id),"Duplicate driver undetected");
            replace.rows.front().action=SketchCheck::Action::Remove;
            replace.evaluate();
            check(replace.solution && std::ranges::any_of(replace.solution->dimensions,
                [&](const auto& d){return d.id==duplicate.id && d.driving;}),"New dimension identity lost");
            ++cases;
        }
        std::cout<<"Sketch check native cases "<<cases<<" in "<<timer.elapsed()<<" ms\n"<<std::flush;
        QTemporaryDir settings(QString::fromStdString((directory/"sketch-check-XXXXXX").string()));
        check(settings.isValid(),"No check test directory");
        AssemblyWorkspaceWindow window(settings.path());window.resize(1366,900);window.show();flush();
        auto part=document::PartDocument::create_default();
        auto sketch=Sketch::create_default();
        auto feature=document::PartDocument::create_sketch_container();sketch.owner_container_id=feature.id;
        const auto segment=sketch.add_segment(-12,-4,12,4);
        auto driver=sketch.create_point_dimension(sketch.points[0].id,sketch.points[1].id,DimensionKind::DistanceY);
        driver.placement={{16,0}};
        sketch.apply_dimension(driver);
        part.history={feature};part.sketches={sketch};
        document::BodyHistoryGraph graph;const auto body=graph.create_body("Body");graph.insert({document::PartHistoryKind::Feature,feature.id});
        part.set_body_history(graph);part.resolve_constructions();
        const auto path=std::filesystem::path(settings.path().toStdString())/"check.prtz";part.save(path);
        check(window.open_document_path(QString::fromStdString(path.string())),"Check fixture cannot open");flush();
        const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
            auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",args}}.dump()));
            if(!result.ok)throw std::runtime_error(result.message);flush();return result.data;
        };
        run("body.activate",{{"body",body}});
        auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
        for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==sketch.id&&(*it)->data(0,Qt::UserRole+3)=="part-sketch"){row=*it;break;}
        check(row,"Missing sketch");window.show_tree_item_properties(row);flush();
        auto* open=window.findChild<QPushButton*>("sketchOpenButton");check(open,"Missing sketch editor");open->click();flush();
        QEventLoop animation;QTimer::singleShot(950,&animation,&QEventLoop::quit);animation.exec();
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());check(view,"No view");
        view->fit_points({sketch.world_point(-20,-16),sketch.world_point(20,10)});flush();
        auto camera=view->camera_state();camera[4]=40;camera[5]=camera[6]=0;view->set_camera_state(camera);flush();
        const auto local=[&](QPointF p){const auto ray=view->ray_at(p);check(ray.has_value(),"Missing ray");return sketch.intersect_ray(ray->first,ray->second).value();};
        const auto screen=[&](double x,double y) {
            const auto a=local({0,0}),b=local({100,0}),c=local({0,100});
            const double ux=(b[0]-a[0])/100,uy=(b[1]-a[1])/100,vx=(c[0]-a[0])/100,vy=(c[1]-a[1])/100,det=ux*vy-uy*vx;
            return QPointF(((x-a[0])*vy-(y-a[1])*vx)/det,(ux*(y-a[1])-uy*(x-a[0]))/det);
        };
        const auto click=[&](QWidget* target,QPointF p) {
            for(const auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,p,QPointF(target->mapToGlobal(p.toPoint())),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                    type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(target,&event);flush();
            }
        };
        const auto before=window.active_sketch_for_test()->serialized();
        const auto status=run("documents");
        auto* command=window.findChild<QAction*>("sketchCheckAction");check(command&&command->isEnabled(),"No sketch check action");
        command->trigger();flush();
        auto* dialog=window.findChild<QDialog*>("sketchCheckDialog");check(dialog&&dialog->isVisible(),"Manual check missing");
        auto* table=dialog->findChild<QTableWidget*>("sketchCheckTable");
        check(table && table->rowCount()==1,"Wrong manual rows");
        const auto check_layout=[&] {
            check(table && table->rowCount()>0 && table->rowHeight(0)>0,"Missing first check row");
            const auto initial=dialog->size();
            const int row_height=table->rowHeight(0);
            const int visible=table->viewport()->height();
            check(visible>=6*row_height,"Fewer than six check rows fit");
            const auto top=table->mapTo(dialog,QPoint{}).y();
            dialog->resize(initial+QSize(0,2*row_height));flush();
            check(table->viewport()->height()>=visible+2*row_height-1 && table->rowHeight(0)==row_height &&
                  table->mapTo(dialog,QPoint{}).y()==top,"Check list did not absorb extra height");
            dialog->resize(initial);flush();
            check(table->viewport()->height()==visible,"Check list did not restore its height");
        };
        check_layout();
        auto* controls=dialog->findChild<QDialogButtonBox*>();
        viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;candidate.owner_id=sketch.id;candidate.semantic_key="dimension:"+driver.id;
        const auto at=std::ranges::find(view->mesh().dimensions,candidate.semantic_key,[](const auto& d){return d.reference.semantic_key;});
        check(at!=view->mesh().dimensions.end(),"Missing displayed dimension");candidate.geometry_index=std::size_t(at-view->mesh().dimensions.begin());
        const auto pixel=view->candidate_dimension_label_position(candidate);check(pixel.has_value(),"Missing dimension position");
        click(view,*pixel);
        check(table->currentRow()==0 && static_cast<ui::ReferenceCellItem*>(table->item(0,2))->is_inspected(),"View to check selection failed");
        table->cellWidget(0,4)->findChild<QToolButton*>()->click();flush();
        click(table->viewport(),table->visualItemRect(table->item(0,2)).center());
        check(view->confirmed_candidate() && view->confirmed_candidate()->semantic_key==candidate.semantic_key,"Check to view selection failed");
        controls->button(QDialogButtonBox::Ok)->click();flush();
        check(window.active_sketch_for_test()->serialized()==before && run("documents")==status,"Unchanged check modified sketch");
        // The first drag after closing inspection must work without rearming Select.
        const auto drag_after_check=[&](int end) {
            const auto prior=*window.active_sketch_for_test();
            const auto& p=prior.points.at(end);
            const auto from=screen(p.x,p.y),to=screen(p.x+(end?2.:-2.),p.y);
            const auto send=[&](QEvent::Type type,QPointF pos,Qt::MouseButton button,Qt::MouseButtons held){
                QMouseEvent event(type,pos,QPointF(view->mapToGlobal(pos.toPoint())),button,held,Qt::NoModifier);
                QApplication::sendEvent(view,&event);flush();
            };
            send(QEvent::MouseMove,from,Qt::NoButton,Qt::NoButton);
            check(std::ranges::any_of(view->selection_candidates_at(from),[&](const auto& candidate){
                return candidate.kind==viewer::CandidateKind::SketchPoint&&candidate.semantic_key=="point:"+p.id;
            }),"Point picking not restored after Sketch check");
            send(QEvent::MouseButtonPress,from,Qt::LeftButton,Qt::LeftButton);
            send(QEvent::MouseMove,to,Qt::NoButton,Qt::LeftButton);
            send(QEvent::MouseButtonRelease,to,Qt::LeftButton,Qt::NoButton);
            const auto& moved=*window.active_sketch_for_test();
            const auto dy=moved.points[1].y-moved.points[0].y;
            const auto& dimension=moved.dimensions.front();
            std::cout.precision(12);
            std::cout<<"After check, end "<<end<<" x "<<p.x<<" -> "<<moved.points.at(end).x
                     <<" dy "<<dy<<" driver "<<dimension.value<<"\n";
            check(moved.points.at(end).id==p.id&&std::abs(moved.points.at(end).x-p.x)>1.,"Point drag after check");
            check(dimension.id==driver.id&&dimension.driving,"Lost driver after check");
            check(std::abs(dy-8.)<.001&&std::abs(std::abs(dy)-std::abs(dimension.value))<1.e-6,"Driving distance after check");
        };
        for(bool cancel:{false,true}){
            if(cancel){
                command->trigger();flush();
                auto* again=window.findChild<QDialog*>("sketchCheckDialog");
                check(again&&again->isVisible(),"Manual check cannot reopen");
                again->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();
            }
            drag_after_check(cancel?1:0);
            drag_after_check(cancel?0:1);
            const auto moved=window.active_sketch_for_test()->serialized();
            const auto history=[&](const char* key){window.findChild<QAction*>(key)->trigger();flush();};
            history("undoAction");history("redoAction");
            check(window.active_sketch_for_test()->serialized()==moved,"Drag Redo after inspection");
            history("undoAction");history("undoAction");
            check(window.active_sketch_for_test()->serialized()==before,"Drag Undo after inspection");
        }
        // Place a duplicate driving Y dimension through the regular mouse tool.
        click(view,screen(6,2));
        auto* dimension_action=window.findChild<QAction*>("sketchDimensionYAction");
        check(dimension_action && dimension_action->isEnabled(),"No Y dimension command");
        dimension_action->trigger();flush();
        click(view,screen(-16,1));
        dialog=window.findChild<QDialog*>("sketchCheckDialog");
        check(dialog && dialog->isVisible(),"Duplicate dimension did not open check");
        table=dialog->findChild<QTableWidget*>("sketchCheckTable");
        controls=dialog->findChild<QDialogButtonBox*>();
        check_layout();
        check(!controls->button(QDialogButtonBox::Ok)->isEnabled(),"Duplicate dimension accepted");
        table->cellWidget(0,1)->findChild<QPushButton*>()->click();flush();
        controls->button(QDialogButtonBox::Ok)->click();flush();
        check(window.active_sketch_for_test()->dimensions.size()==1 && window.active_sketch_for_test()->dimensions.front().id!=driver.id &&
              window.active_sketch_for_test()->dimensions.front().driving,"Duplicate replacement lost pending dimension");
        window.findChild<QAction*>("undoAction")->trigger();flush();
        check(window.active_sketch_for_test()->serialized()==before,"Duplicate repair failed to undo");
        for (bool accept:{false,true}) {
            window.findChild<QAction*>("viewSelectionAction")->trigger();flush();
            click(view,screen(6,2));
            check(view->confirmed_candidate() && view->confirmed_candidate()->semantic_key=="segment:"+segment,"No selected segment");
            window.findChild<QAction*>("sketchHorizontalAction")->trigger();flush();
            dialog=window.findChild<QDialog*>("sketchCheckDialog");check(dialog&&dialog->isVisible(),"Conflict dialog missing");
            controls=dialog->findChild<QDialogButtonBox*>();table=dialog->findChild<QTableWidget*>("sketchCheckTable");
            check(!controls->button(QDialogButtonBox::Ok)->isEnabled() && table->rowCount()==1,"Conflict is not blocking OK");
            check_layout();
            auto* remove=table->cellWidget(0,1)->findChild<QPushButton*>();check(remove,"Remove control missing");
            remove->click();flush();
            check(controls->button(QDialogButtonBox::Ok)->isEnabled(),"Remove did not release conflict");
            table->cellWidget(0,5)->findChild<QToolButton*>()->click();flush();
            check(!controls->button(QDialogButtonBox::Ok)->isEnabled(),"Restore did not recheck conflict");
            table->cellWidget(0,3)->findChild<QCheckBox*>()->click();flush();
            check(controls->button(QDialogButtonBox::Ok)->isEnabled(),"Reference conversion did not release conflict");
            controls->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
            if (!accept)check(window.active_sketch_for_test()->serialized()==before && run("documents")==status,"Cancel did not restore original");
        }
        const auto* changed=window.active_sketch_for_test();
        check(changed && changed->dimensions.size()==1 && !changed->dimensions.front().driving &&
            changed->constraints.size()==1 && std::abs(changed->points[0].y-changed->points[1].y)<1e-7,"Horizontal repair incorrect");
        const auto repaired=changed->serialized();
        const auto action=[&](const char* name) {
            auto* item=window.findChild<QAction*>(name);
            if(!item || !item->isEnabled()) throw std::runtime_error(std::string("Disabled command ")+name);
            item->trigger();flush();
        };
        action("undoAction");
        check(window.active_sketch_for_test() && window.active_sketch_for_test()->serialized()==before,"Repair Undo did not restore the driver");
        action("redoAction");
        check(window.active_sketch_for_test() && window.active_sketch_for_test()->serialized()==repaired,"Repair Redo changed the result");
        action("sketchCheckAction");
        dialog=window.findChild<QDialog*>("sketchCheckDialog");
        check(dialog && dialog->isVisible(),"Missing second manual check");
        table=dialog->findChild<QTableWidget*>("sketchCheckTable");
        check(table && table->rowCount()==2,"Missing reference or constraint row");
        click(table->viewport(),table->visualItemRect(table->item(1,2)).center());
        check(view->confirmed_candidate() && view->confirmed_candidate()->semantic_key=="constraint:"+window.active_sketch_for_test()->constraints.front().id,
            "Constraint selection not synchronized");
        table->cellWidget(1,1)->findChild<QPushButton*>()->click();flush();
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(window.active_sketch_for_test()->constraints.empty(),"Manual removal did not commit");
        action("undoAction");
        check(window.active_sketch_for_test()->serialized()==repaired,"Removing a constraint did not undo");
        action("finishSketchAction");
        SketchPropertiesDialog* properties{};
        for (auto* candidate:window.findChildren<QDialog*>())
            if (candidate->isVisible()) if (auto* p=dynamic_cast<SketchPropertiesDialog*>(candidate)) properties=p;
        check(properties,"Missing sketch owner dialog");
        properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        action("saveDocumentAction");
        const auto loaded=zima::test::load_part_with_properties(path);
        const auto& saved=loaded.sketches.at(0);
        check(saved.dimensions.size()==1 && saved.constraints.size()==1 && saved.dimensions.front().id==driver.id &&
            !saved.dimensions.front().driving && saved.constraints.front().kind==ConstraintKind::Horizontal &&
            saved.constraints.front().geometry_id==segment && std::abs(saved.points[0].y-saved.points[1].y)<1e-7,"Saved repair changed");
        std::cout<<"Sketch check UI selection, conflict, cancel, conversion, Undo/Redo, removal and reopen passed\n";
        return 0;
    } catch (const std::exception& e) {std::cerr<<"Sketch check: "<<e.what()<<"\n";return 1;}
}
