// Factory-profile publication gate. Every edit uses an isolated native copy.
int verify_stock_section_ui(QApplication& application,const std::filesystem::path& directory) {
    using namespace zima;
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    try {
        const auto source=qEnvironmentVariable("ZIMA_VERIFY_STOCK_SECTION_FILE");
        check(!source.isEmpty(),"Stock verification needs its private source path");
        for(const QString theme:{"light","dark"})for(bool locked:{false,true}) {
            QSettings preferences(QString::fromStdString((directory/"config.ini").string()),QSettings::IniFormat);
            preferences.setValue("Application/Theme",theme);preferences.sync();
            std::vector<kernel::BodyResult> bodies;
            auto part=document::PartDocument::load(std::filesystem::path(source.toStdWString()),&bodies);
            check(part.sketches.size()==1,"Stock section must own one native Sketch");
            // Relations are verified separately against every catalogue row.
            // Remove them only from this disposable GUI copy so manual edits
            // can be committed without the next regeneration restoring stock.
            part.relations.clear();
            for(auto& dimension:part.sketches.front().dimensions)dimension.locked=locked;
            const auto original=part.sketches.front();
            // The equal-angle seed has only two independent coordinates.
            // Its two legs share a and its two walls share t.
            const bool equal_angle=original.id=="01a247d6689572bda71c88e9c4612d8a";
            const auto leg=equal_angle?original.find_point("01a247d6689572bda71c88e9c4612d92"):nullptr;
            const auto wall=equal_angle?original.find_point("01a247d6689572bda71c88e9c4612daf"):nullptr;
            check(!equal_angle||(leg&&wall&&original.points.size()==6),"Equal angle seed changed");
            const auto file=directory/("stock-"+theme.toStdString()+"-"+std::to_string(locked)+".prtz");
            part.save(file,bodies);
            app::AssemblyWorkspaceWindow window(QString::fromStdString(document::path_to_utf8(directory)));
            window.resize(1400,950);window.show();
            check(window.open_document_path(QString::fromStdString(document::path_to_utf8(file))),"Stock GUI copy failed to open");flush();
            check(activate_test_body(application,window,part.body_history.bodies().front().scope.id),"Stock Body missing");flush();
            auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
            for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==original.id&&(*i)->data(0,Qt::UserRole+3)=="part-sketch"){row=*i;break;}
            check(row,"Stock Sketch row missing");window.show_tree_item_properties(row);flush();
            auto* finish=window.findChild<QAction*>("finishSketchAction");check(finish,"Stock Finish action missing");
            if(!finish->isEnabled()) {
                auto* open=window.findChild<QPushButton*>("sketchOpenButton");
                if(!open)open=window.findChild<QPushButton*>("featureSketchButton");
                if(!open)open=window.findChild<QPushButton*>("primitiveOwnSketchButton");
                check(open,"Stock Sketch entry control missing");open->click();flush();
            }
            check(finish->isEnabled(),"Stock Sketch editor did not open");
            QEventLoop animation;QTimer::singleShot(950,&animation,&QEventLoop::quit);animation.exec();
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());check(view,"Stock View missing");
            window.findChild<QAction*>("fitViewAction")->trigger();flush();
            const auto local=[&](QPointF pixel){const auto ray=view->ray_at(pixel);check(ray.has_value(),"Stock ray missing");const auto p=original.intersect_ray(ray->first,ray->second);check(p.has_value(),"Stock plane missing");return *p;};
            const auto screen=[&](double x,double y){
                const auto o=local({0,0}),u=local({100,0}),v=local({0,100});
                const double ux=(u[0]-o[0])/100,uy=(u[1]-o[1])/100,vx=(v[0]-o[0])/100,vy=(v[1]-o[1])/100,det=ux*vy-uy*vx;
                return QPointF(((x-o[0])*vy-(y-o[1])*vx)/det,(ux*(y-o[1])-uy*(x-o[0]))/det);
            };
            const auto mouse=[&](QPointF p,QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons=Qt::NoButton){QMouseEvent event(type,p,QPointF(view->mapToGlobal(p.toPoint())),button,buttons,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();};
            const auto snapshot=[&]{
                auto sketch=original;
                for(auto& point:sketch.points) {
                    const auto found=std::ranges::find_if(view->mesh().points,[&](const auto& p){return p.reference.owner_id==original.id&&p.reference.semantic_key=="point:"+point.id;});
                    check(found!=view->mesh().points.end(),"Stock native point disappeared");
                    const auto p=original.local_point(found->position);point.x=p[0];point.y=p[1];
                }
                return sketch;
            };
            const auto equal_points=[&](const auto& first,const auto& second){
                check(first.points.size()==second.points.size(),"Stock point count changed");
                for(const auto& p:first.points){const auto* q=second.find_point(p.id);check(q&&std::hypot(p.x-q->x,p.y-q->y)<1e-6,"Stock point coordinate or identity changed unexpectedly");}
            };
            std::size_t drags{};
            for(const auto& vertex:original.points) {
                if(std::hypot(vertex.x,vertex.y)<1e-8)continue; // Fixed shared origin.
                // Zoom into each native vertex before the mouse gesture. A
                // fixed screen displacement at whole-profile scale can move
                // a large channel by millimetres and consume its toe fillet.
                // These small authored-coordinate targets are independently
                // checked for valid rounded outlines by the stock verifier.
                view->fit_points({original.world_point(vertex.x-3,vertex.y-3),
                    original.world_point(vertex.x+3,vertex.y+3)});flush();
                for(int repeat=0;repeat<3;++repeat) {
                    const auto before=snapshot();const auto* p=before.find_point(vertex.id);const auto from=screen(p->x,p->y);
                    const bool diagonal=equal_angle&&p->id==wall->id;
                    auto delta=screen(p->x+(std::abs(p->x)>1e-8?.1:0),p->y+(std::abs(p->y)>1e-8?.07:0))-from;
                    if(repeat==1)delta=-delta;
                    const auto to=from+delta;auto wanted=local(to);
                    // The authored zero coordinates are Point-on-axis
                    // constraints. The solver must project the float camera
                    // ray back onto that exact axis, not reproduce its tiny
                    // unprojection error as a forbidden transverse movement.
                    if(std::abs(vertex.x)<1e-8)wanted[0]=0.;
                    if(std::abs(vertex.y)<1e-8)wanted[1]=0.;
                    // Each independent drag starts without a confirmed item.
                    // In particular a rejected locked drag retains selection;
                    // RMB on it opens Properties' context menu, not the picker.
                    view->clear_selection();flush();
                    const auto candidates=view->selection_candidates_at(from);
                    const auto found=std::ranges::find(candidates,"point:"+vertex.id,&viewer::ViewerCandidate::semantic_key);
                    check(found!=candidates.end(),"Common picker did not offer stock native point");
                    mouse(from,QEvent::MouseMove,Qt::NoButton);
                    const auto offers_point=[&] {
                        const auto offered=view->hovered_candidate();
                        return offered&&offered->owner_id==original.id&&offered->semantic_key=="point:"+vertex.id;
                    };
                    // Repeated drags can return to the same pixel after Undo.
                    // The shared picker deliberately retains its current cycle
                    // there. Cycle from the actually offered candidate, rather
                    // than assuming every mouse move resets to index zero.
                    for(std::size_t cycle=0;!offers_point()&&cycle<candidates.size();++cycle) {
                        mouse(from,QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);
                        mouse(from,QEvent::MouseButtonRelease,Qt::RightButton);
                    }
                    check(offers_point(),"Stock mouse cycle did not select the requested native point");
                    mouse(from,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
                    mouse(to,QEvent::MouseMove,Qt::NoButton,Qt::LeftButton);
                    mouse(to,QEvent::MouseButtonRelease,Qt::LeftButton);
                    const auto after=snapshot();
                    if(locked)equal_points(after,before);
                    else {
                        const auto* moved=after.find_point(vertex.id);
                        // The inner corner has one DOF. The off-diagonal
                        // cursor is infeasible. Check direction, equal wall
                        // coordinates and the entire coupled outline below.
                        if(diagonal) {
                            check((moved->x-p->x)*(wanted[0]-p->x)>0.,"Angle wall moved against drag");
                            check(std::abs(moved->x-moved->y)<1e-6,"Angle wall thickness diverged");
                        } else if(std::hypot(moved->x-wanted[0],moved->y-wanted[1])>=1e-6) {
                            std::cerr<<"Stock drag "<<vertex.id<<" repeat="<<repeat<<" from="<<p->x<<','<<p->y
                                <<" requested="<<wanted[0]<<','<<wanted[1]<<" actual="<<moved->x<<','<<moved->y<<std::endl;
                            window.grab().save(QString::fromStdString(document::path_to_utf8(directory/"drag-target-failure.png")));
                            throw std::runtime_error("Stock GUI drag missed its exact target");
                        }
                        check(std::hypot(moved->x-p->x,moved->y-p->y)>.01,"Unlocked stock GUI point did not move");
                        if(equal_angle) {
                            const auto expected=[&](double value) {
                                if(std::abs(value)<1e-8)return 0.;
                                check(std::abs(value-leg->y)<1e-6||std::abs(value-wall->x)<1e-6,"Unexpected angle coordinate");
                                if(std::abs(value-p->x)<1e-6)return diagonal?moved->x:wanted[0];
                                if(std::abs(value-p->y)<1e-6)return wanted[1];
                                return value;
                            };
                            auto predicted=before;
                            for(auto& q:predicted.points){q.x=expected(q.x);q.y=expected(q.y);}
                            equal_points(after,predicted);
                        } else {
                            for(const auto& other:before.points)if(other.id!=vertex.id){const auto* q=after.find_point(other.id);check(q&&std::hypot(q->x-other.x,q->y-other.y)<1e-6,"Stock drag moved an independently dimensioned point");}
                        }
                        window.findChild<QAction*>("undoAction")->trigger();flush();equal_points(snapshot(),before);
                        window.findChild<QAction*>("redoAction")->trigger();flush();equal_points(snapshot(),after);
                        window.findChild<QAction*>("undoAction")->trigger();flush();equal_points(snapshot(),before);
                    }
                    ++drags;
                }
            }
            window.findChild<QAction*>("fitViewAction")->trigger();flush();
            // Numeric edits remain legal even when direct manipulation is locked.
            // Exercise a signed coordinate and an authored corner radius with
            // the actual inline value editor, restoring each before commit.
            for(const auto kind:{sketcher::DimensionKind::DistanceX,sketcher::DimensionKind::DistanceY,sketcher::DimensionKind::Radius}) {
                const auto dim=std::ranges::find(original.dimensions,kind,&sketcher::SketchDimension::kind);
                if(dim==original.dimensions.end())continue;
                viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;candidate.owner_id=original.id;
                candidate.semantic_key="dimension:"+dim->id;
                auto match=std::ranges::find_if(view->mesh().dimensions,[&](const auto& d){return d.reference.semantic_key==candidate.semantic_key;});
                if(match==view->mesh().dimensions.end()&&kind==sketcher::DimensionKind::Radius){candidate.semantic_key="corner_dimension:"+dim->geometry_id;match=std::ranges::find_if(view->mesh().dimensions,[&](const auto& d){return d.reference.semantic_key==candidate.semantic_key;});}
                check(match!=view->mesh().dimensions.end(),"Stock driving dimension missing from View");
                candidate.geometry_index=std::distance(view->mesh().dimensions.begin(),match);
                const auto baseline=view->candidate_dimension_value(candidate);check(baseline.has_value(),"Stock numeric dimension has no value");
                for(double offset:{.02,-.01,0.}) {
                    window.edit_dimension_inline(candidate);flush();
                    auto* field=view->findChild<QLineEdit*>("inlineDimensionValueEdit");check(field,"Stock inline dimension editor missing");
                    field->setText(QString::number(*baseline+offset,'g',14));
                    QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(field,&enter);flush();
                    const auto actual=view->candidate_dimension_value(candidate);
                    check(actual&&std::abs(*actual-*baseline-offset)<1e-6,"Stock inline numeric edit failed");
                }
            }
            equal_points(snapshot(),original);
            view->grabFramebuffer().save(QString::fromStdString(document::path_to_utf8(directory/("stock-"+theme.toStdString()+"-"+std::to_string(locked)+".png"))));
            finish->trigger();flush();
            for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible())if(auto* buttons=dialog->findChild<QDialogButtonBox*>())if(auto* ok=buttons->button(QDialogButtonBox::Ok)){ok->click();flush();break;}
            check(window.execute_console_command("save").ok,"Stock GUI native Save failed");flush();
            const auto saved=document::PartDocument::load(file).sketches.front();equal_points(saved,original);
            check(saved.segments==original.segments&&saved.corner_radii==original.corner_radii&&saved.external_references==original.external_references,"Stock GUI edit/reopen changed topology or external sources");
            for(const auto& dimension:original.dimensions){const auto d=std::ranges::find(saved.dimensions,dimension.id,&sketcher::SketchDimension::id);check(d!=saved.dimensions.end()&&d->locked==locked&&std::abs(d->value-dimension.value)<1e-6,"Stock GUI edit/reopen lost dimension identity, value or lock");}
            std::cout<<"Stock GUI "<<theme.toStdString()<<" locked="<<locked<<": "<<drags<<" mouse drags, signed coordinate/radius edits, Undo/Redo and native reopen passed"<<std::endl;
        }
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
