int verify_sketch_external_constraints_ui(QApplication& application,const std::filesystem::path& directory) {
    using namespace zima;
    using K=sketcher::ConstraintKind;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    try {
        int failures{};
        for(int scenario:{0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,36,37,38}) {
          try {
            std::cout<<"Starting external constraint GUI scenario "<<scenario<<std::endl;
            const auto supplied=qEnvironmentVariable("ZIMA_VERIFY_EXTERNAL_CONSTRAINT_FILE");
            const auto form=qEnvironmentVariable("ZIMA_VERIFY_TANGENT_FORM_FILE");
            const bool form_scenario=scenario==23||scenario==24;
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_EXTERNAL_LINE_SEGMENT_ONLY")&&
                (scenario<25||scenario>26))continue;
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_EXTERNAL_DIRECTION_ORDER_ONLY")&&
                scenario<27)continue;
            if(form_scenario && form.isEmpty())continue;
            // The private Part retains calculated boundaries for its actual
            // Sketch. Endpoint-creation variants use the generated fixture,
            // without rewriting a calculated boundary to fabricate an input.
            if(!supplied.isEmpty()&&scenario>=4)continue;
            auto part=document::PartDocument::create_default();
            std::vector<kernel::BodyResult> calculated;
            if(form_scenario) {
                part=document::PartDocument::load(std::filesystem::path(form.toStdWString()),&calculated);
                const auto sweep=std::ranges::find_if(part.history,[](const auto& c){return c.feature_kind==document::FeatureKind::Sweep2D;});
                check(sweep!=part.history.end(),"Actual FORM Sweep missing");
                const auto sweep_id=sweep->id;
                const auto frame=sketcher::Sketch::from_serialized(sweep->sweep2d.profiles.front().sketch_serialized);
                auto feature=document::PartDocument::create_sketch_container();
                feature.placement.x=frame.resolved_origin.x;feature.placement.y=frame.resolved_origin.y;feature.placement.z=frame.resolved_origin.z;
                feature.placement.absolute_rotation_x=-90;feature.placement.absolute_rotation_z=180;
                QFile fixture(qEnvironmentVariable("ZIMA_TANGENT_TRIM_SOURCE"));
                check(fixture.open(QIODevice::ReadOnly),"Actual FORM persisted fillet fixture missing");
                auto sketch=sketcher::Sketch::from_serialized(fixture.readAll().toStdString());
                sketch.id=sketcher::Sketch::create_default().id;sketch.owner_container_id=feature.id;sketch.plane_reference_owner_id.clear();
                sketch.resolved_origin=frame.resolved_origin;sketch.resolved_x_axis=frame.resolved_x_axis;
                sketch.resolved_y_axis=frame.resolved_y_axis;sketch.resolved_normal=frame.resolved_normal;
                const auto circle=sketch.add_circle(-14,-10.6,13.63);
                static_cast<void>(sketch.add_tangent_constraint("sketch_axis:x",circle));
                static_cast<void>(sketch.add_tangent_constraint(sketch.external_references.front().id,circle));
                static_cast<void>(sketch.add_external_profile_geometry(sketch.external_references.front().id));
                auto graph=part.body_history;
                const auto boundary=graph.rollback_before(sweep_id);graph.activate(boundary.body_id);graph.set_history_cursor(boundary.body_id,boundary.entry_count);
                graph.insert({document::PartHistoryKind::Feature,feature.id});
                part.history.insert(sweep,feature);part.sketches.push_back(sketch);part.set_body_history(graph);part.resolve_constructions();
            } else if(!supplied.isEmpty())part=document::PartDocument::load(std::filesystem::path(supplied.toStdWString()),&calculated);
            else {
                auto source_feature=document::PartDocument::create_sketch_container();
                auto feature=document::PartDocument::create_sketch_container();
                auto source=sketcher::Sketch::create_default();source.owner_container_id=source_feature.id;
                const auto source_line=source.add_segment(-50,10,50,10);
                const auto source_vertical=source.add_segment(-20,-20,-20,20);
                const auto tangent_scenario=scenario==11||(scenario>=13&&scenario<=22);
                const auto source_arc=tangent_scenario?source.add_arc(3,-7,0,-7,3,-10):source.add_arc(3,3,0,3,3,0);
                auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=feature.id;
                const auto ab=sketch.add_segment(0,3,-8.31,3),bc=sketch.add_segment(-8.31,3,-8.31,10);
                if(scenario>=27)static_cast<void>(sketch.add_segment(5,-5,12,-2));
                // Match the exact authored reference packet used by real
                // projection; display strokes are not reference definitions.
                for(const auto& edge:source.placement_reference_geometry().edges) {
                    if(edge.reference.semantic_key!="segment:"+source_line&&edge.reference.semantic_key!="arc:"+source_arc&&
                        edge.reference.semantic_key!="segment:"+source_vertical)continue;
                    auto ref=sketcher::Sketch::create_external_reference(sketcher::ExternalReferenceKind::Edge);
                    ref.source_document_id=part.document_id;ref.source_owner_id=source.id;ref.source_semantic_key=edge.reference.semantic_key;
                    ref.infinite=edge.reference.semantic_key.starts_with("segment:");ref.exact_spline=edge.exact_spline;
                    for(const auto& p:edge.points)ref.cached_points.push_back(sketch.local_point(p));
                    sketch.add_external_reference(ref);
                }
                auto point=sketcher::Sketch::create_external_reference(sketcher::ExternalReferenceKind::Point);
                point.source_document_id=part.document_id;point.source_owner_id=source.id;
                point.source_semantic_key="point:"+source.arcs.front().start_point_id;
                const auto* source_contact=source.find_point(source.arcs.front().start_point_id);
                point.cached_points={sketch.local_point(source.world_point(source_contact->x,source_contact->y))};
                sketch.add_external_reference(point);
                auto isolated=sketcher::Sketch::create_external_reference(sketcher::ExternalReferenceKind::Point);
                isolated.source_document_id=part.document_id;isolated.source_owner_id=source.id;
                isolated.source_semantic_key="point:"+source.segments[1].first_point_id;
                isolated.cached_points={{-20,-20}};sketch.add_external_reference(isolated);
                const auto horizontal=std::ranges::find_if(sketch.external_references,[](const auto& r){return r.infinite&&std::abs(r.cached_points.front()[1]-10)<1e-8;});
                check(horizontal!=sketch.external_references.end(),"Generated horizontal reference missing");
                const auto horizontal_id=horizontal->id;
                static_cast<void>(sketch.add_point_reference_constraint(sketch.segments[0].first_point_id,point.id));
                static_cast<void>(sketch.add_point_pair_constraint(sketch.segments[0].first_point_id,sketch.segments[0].second_point_id,K::Horizontal));
                static_cast<void>(sketch.add_point_on_line_constraint(sketch.segments[1].second_point_id,horizontal_id));
                static_cast<void>(sketch.add_point_pair_constraint(sketch.segments[1].second_point_id,sketch.segments[1].first_point_id,K::Vertical));
                const auto circle=sketch.add_circle(-14.113200233087127,tangent_scenario?-10.6:-3.5749458189590086,13.633686118333486);
                if(!tangent_scenario) {
                    const auto rim=sketch.add_point(-12.848983801629856,10,1e-9);
                    static_cast<void>(sketch.add_point_on_circle_constraint(rim,circle));
                    static_cast<void>(sketch.add_point_on_line_constraint(rim,horizontal_id));
                }
                if(scenario==12) {
                    const auto external=std::ranges::find_if(sketch.external_references,[](const auto& r){return sketcher::external_reference_circle(r).has_value();});
                    static_cast<void>(sketch.add_external_profile_geometry(external->id));
                    static_cast<void>(sketch.add_segment(1,-1,1,4));
                }
                if(scenario>=13&&scenario<=22) {
                    const auto external=std::ranges::find_if(sketch.external_references,[](const auto& r){return sketcher::external_reference_circle(r).has_value();});
                    const auto external_id=external->id;
                    if(scenario==21 || scenario==22)static_cast<void>(sketch.add_external_profile_geometry(external_id));
                    static_cast<void>(sketch.add_tangent_constraint("sketch_axis:x",circle));
                    static_cast<void>(sketch.add_tangent_constraint(external_id,circle));
                    if(scenario>=19) {
                        if(scenario!=21 && scenario!=22)static_cast<void>(sketch.add_external_profile_geometry(external_id));
                    } else if(scenario>=16) {
                        const auto* center=sketch.find_point(sketch.circles.front().center_point_id);
                        const auto topology=sketcher::sketch_trim_topology(sketch,false);
                        const auto removed=sketcher::nearest_sketch_trim_piece(topology,{center->x-sketch.circles.front().radius,center->y},.01);
                        check(removed.has_value(),"GUI tangent arc fixture has no removable circle piece");
                        static_cast<void>(sketcher::apply_sketch_trim(sketch,{*removed}));
                    }
                }
                static_cast<void>(sketch.add_point(15,-15,1e-9));
                part.history={source_feature,feature};part.sketches={source,sketch};
                document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("External constraints"));
                graph.insert({document::PartHistoryKind::Feature,source_feature.id});graph.insert({document::PartHistoryKind::Feature,feature.id});
                part.set_body_history(graph);part.resolve_constructions();
                (void)ab;(void)bc;
            }
            const auto target=std::ranges::find_if(part.sketches,[&](const auto& s){return form_scenario?!s.circles.empty() && !s.bsplines.empty():s.external_references.size()>=3&&(!s.circles.empty()||!s.arcs.empty())&&s.segments.size()>=2;});
            check(target!=part.sketches.end(),"External constraint target Sketch missing");
            const auto sketch_index=std::size_t(target-part.sketches.begin());
            auto& editable=*target;
            if(scenario>=4 && scenario<=6) {
                editable.remove_geometry(editable.segments[1].id);
                editable.remove_geometry(editable.circles.front().id);
            }
            const auto sketch=editable;
            std::optional<sketcher::Sketch> expected_trim;
            const auto horizontal=std::ranges::find_if(sketch.external_references,[](const auto& r){return r.infinite&&r.cached_points.size()>=2&&std::abs(r.cached_points.front()[1]-10)<1e-8;});
            const auto vertical=std::ranges::find_if(sketch.external_references,[](const auto& r){return r.infinite&&r.cached_points.size()>=2&&std::abs(r.cached_points.front()[0]+20)<1e-8;});
            const auto arc=std::ranges::find_if(sketch.external_references,[](const auto& r){return sketcher::external_reference_circle(r).has_value();});
            check((form_scenario || (horizontal!=sketch.external_references.end()&&vertical!=sketch.external_references.end()))&&arc!=sketch.external_references.end(),"External test references missing");
            const auto path=directory/("external-constraints-"+std::to_string(scenario)+".prtz");part.save(path,calculated);
            const auto* owner=part.body_owner_for_object(sketch.owner_container_id);
            check(owner,"External constraint Body hierarchy missing");
            app::AssemblyWorkspaceWindow window(QString::fromStdString(directory.string()));window.resize(1200,900);window.show();
            check(window.open_document_path(QString::fromStdString(path.string())),"External constraint fixture failed to open");flush();
            check(activate_test_body(application,window,owner->scope.id),"External constraint Body unavailable");flush();
            auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
            for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==sketch.id&&(*i)->data(0,Qt::UserRole+3)=="part-sketch"){row=*i;break;}
            check(row,"External constraint Sketch row missing");window.show_tree_item_properties(row);flush();
            auto* finish=window.findChild<QAction*>("finishSketchAction");
            if(!finish||!finish->isEnabled()) {
                auto* open=window.findChild<QPushButton*>("sketchOpenButton");
                if(!open)open=window.findChild<QPushButton*>("featureSketchButton");
                check(open,"External constraint Sketch opening control missing");open->click();flush();
            }
            check(finish&&finish->isEnabled(),"External constraint Sketch editor did not open");
            QEventLoop animation;QTimer::singleShot(950,&animation,&QEventLoop::quit);animation.exec();
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());check(view,"External constraint View missing");
            view->fit_points({sketch.world_point(-35,-22),sketch.world_point(25,22)});flush();
            auto camera=view->camera_state();camera[4]=(scenario==12 || (scenario>=19&&scenario<=24))?8:40;camera[5]=camera[6]=0;view->set_camera_state(camera);flush();
            const auto local=[&](QPointF p){const auto ray=view->ray_at(p);check(ray.has_value(),"External constraint camera ray missing");const auto q=sketch.intersect_ray(ray->first,ray->second);check(q.has_value(),"External constraint camera not facing Sketch");return *q;};
            const auto screen=[&](double x,double y){
                // Command status text can resize the View. Use its current ray
                // transform for each mouse action, including small arc pieces.
                const auto a=local({0,0}),b=local({100,0}),c=local({0,100});
                const double ux=(b[0]-a[0])/100,uy=(b[1]-a[1])/100,vx=(c[0]-a[0])/100,vy=(c[1]-a[1])/100,det=ux*vy-uy*vx;
                return QPointF(((x-a[0])*vy-(y-a[1])*vx)/det,(ux*(y-a[1])-uy*(x-a[0]))/det);
            };
            const auto mouse=[&](QPointF p,QEvent::Type type,Qt::MouseButton button){QMouseEvent event(type,p,QPointF(view->mapToGlobal(p.toPoint())),button,type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();};
            const auto click=[&](QPointF p){mouse(p,QEvent::MouseMove,Qt::NoButton);mouse(p,QEvent::MouseButtonPress,Qt::LeftButton);mouse(p,QEvent::MouseButtonRelease,Qt::LeftButton);};
            const auto pick_exact=[&](QPointF position,const std::string& key) {
                mouse(position,QEvent::MouseMove,Qt::NoButton);
                const auto offered=view->selection_candidates_at(position);
                check(std::ranges::any_of(offered,[&](const auto& candidate) {
                        return candidate.owner_id==sketch.id&&
                            candidate.semantic_key==key;
                    }),"Expected external-line C candidate was not offered");
                for(std::size_t cycle=0;cycle<offered.size()&&
                        (!view->hovered_candidate()||
                         view->hovered_candidate()->semantic_key!=key);++cycle) {
                    mouse(position,QEvent::MouseButtonPress,Qt::RightButton);
                    mouse(position,QEvent::MouseButtonRelease,Qt::RightButton);
                }
                check(view->hovered_candidate()&&
                        view->hovered_candidate()->owner_id==sketch.id&&
                        view->hovered_candidate()->semantic_key==key,
                    "External-line C hover did not select the requested identity");
                click(position);
            };
            if(scenario<=1) {
                window.findChild<QAction*>("sketchTangentAction")->trigger();flush();
                const auto& ref=scenario==0?*horizontal:*arc;
                const auto at=scenario==0?std::array{20.,10.}:ref.cached_points[ref.cached_points.size()/2];
                mouse(screen(at[0],at[1]),QEvent::MouseMove,Qt::NoButton);
                check(view->hovered_candidate()&&view->hovered_candidate()->kind==viewer::CandidateKind::SketchExternalReference,"Tangent common picker did not offer external line/arc");
                click(screen(at[0],at[1]));
                const auto& circle=sketch.circles.front();const auto* center=sketch.find_point(circle.center_point_id);
                click(screen(center->x-circle.radius,center->y));
            } else if(scenario<=3) {
                window.findChild<QAction*>("sketchEqualAction")->trigger();flush();
                click(scenario==2?screen(-4,3):screen(-8.31,6));
                click(scenario==2?screen(-8.31,6):screen(-4,3));
            } else if(scenario==11) {
                window.findChild<QAction*>("sketchTangentAction")->trigger();flush();
                click(screen(25,0));click(screen(-27.746886351420613,-10.6));
                const auto at=arc->cached_points[arc->cached_points.size()/2];
                click(screen(at[0],at[1]));click(screen(-27.746886351420613,-13.633686118333486));
            } else if(scenario==12) {
                window.findChild<QAction*>("sketchTrimAction")->trigger();flush();
                mouse(screen(.228361402466,1.851949702905),QEvent::MouseMove,Qt::NoButton);
                check(view->hovered_candidate()&&view->hovered_candidate()->kind==viewer::CandidateKind::SketchTrimPiece,
                    "GUI does not offer the external circular contour as a trim piece");
                click(screen(.228361402466,1.851949702905));
            } else if(scenario>=27) {
                const bool native=scenario>=35;
                const bool parallel=scenario<=28||(scenario>=31&&scenario<=32)||(scenario>=35&&scenario<=36);
                const bool external=!native&&scenario<=30;
                const bool stationary_first=scenario%2==1;
                auto* action=window.findChild<QAction*>(parallel?
                    "sketchParallelAction":"sketchPerpendicularAction");
                check(action&&action->isEnabled(),
                    "External/axis direction relation action unavailable");
                action->trigger();flush();
                const auto& driven=sketch.segments.back();
                const auto* a=sketch.find_point(driven.first_point_id);
                const auto* b=sketch.find_point(driven.second_point_id);
                const auto driven_position=screen((a->x+b->x)*.5,(a->y+b->y)*.5);
                const auto& native_reference=sketch.segments.front();
                const auto* native_a=sketch.find_point(native_reference.first_point_id);
                const auto* native_b=sketch.find_point(native_reference.second_point_id);
                const auto reference_position=native?
                    screen((native_a->x+native_b->x)*.5,(native_a->y+native_b->y)*.5):
                    external?screen(20,10):screen(20,0);
                const auto driven_key="segment:"+driven.id;
                const auto reference_key=native?"segment:"+native_reference.id:external?
                    "external_edge:"+horizontal->id:std::string("sketch_axis:x");
                if(stationary_first) {
                    pick_exact(reference_position,reference_key);
                    pick_exact(driven_position,driven_key);
                } else {
                    pick_exact(driven_position,driven_key);
                    pick_exact(reference_position,reference_key);
                }
            } else if(scenario>=25) {
                window.findChild<QAction*>("sketchCoincidentAction")->trigger();flush();
                const auto segment_position=screen(-8.31,6.5);
                const auto line_position=screen(-20,0);
                const auto segment_key="segment:"+sketch.segments[1].id;
                const auto line_key="external_edge:"+vertical->id;
                if(scenario==25) {
                    pick_exact(segment_position,segment_key);
                    pick_exact(line_position,line_key);
                } else {
                    pick_exact(line_position,line_key);
                    pick_exact(segment_position,segment_key);
                }
            } else if(scenario>=19) {
                window.findChild<QAction*>("sketchTrimAction")->trigger();flush();
                const auto topology=sketcher::sketch_trim_topology(sketch,true);
                std::vector<sketcher::SketchTrimPiece> pieces;
                for(const auto& piece:topology)if(piece.end-piece.start>1e-4 && std::ranges::any_of(sketch.import_blocks,[&](const auto& block){
                    return block.external_profile && std::ranges::find(block.geometry_ids,piece.geometry_id)!=block.geometry_ids.end();
                }))pieces.push_back(piece);
                check(pieces.size()==2,"GUI tangent Reference Profile has no two selectable trim pieces");
                const auto& piece=pieces[(scenario-19)%2];
                expected_trim=sketch;static_cast<void>(sketcher::apply_sketch_trim(*expected_trim,{piece}));
                const auto at=piece.points[piece.points.size()/2];
                const auto full_topology=sketcher::sketch_trim_topology(sketch,true);
                const auto expected_index=std::ranges::find(full_topology,piece);
                check(expected_index!=full_topology.end(),"GUI tangent Reference Profile piece lost its topology identity");
                const auto expected_key="trim_piece:"+std::to_string(expected_index-full_topology.begin());
                const auto position=screen(at[0],at[1]);
                mouse(position,QEvent::MouseMove,Qt::NoButton);
                const auto offered=view->selection_candidates_at(position);
                check(std::ranges::any_of(offered,[&](const auto& candidate){return candidate.semantic_key==expected_key;}),
                    "GUI does not offer the exact tangent Reference Profile piece");
                for(std::size_t cycle=0;cycle<offered.size()&&
                    (!view->hovered_candidate()||view->hovered_candidate()->semantic_key!=expected_key);++cycle) {
                    mouse(position,QEvent::MouseButtonPress,Qt::RightButton);
                    mouse(position,QEvent::MouseButtonRelease,Qt::RightButton);
                }
                check(view->hovered_candidate()&&view->hovered_candidate()->kind==viewer::CandidateKind::SketchTrimPiece,
                    "GUI does not offer the tangent external contour for trimming");
                check(view->hovered_candidate()->semantic_key==expected_key,
                    "GUI cannot select the exact tangent Reference Profile piece");
                click(position);
            } else if(scenario>=13) {
                std::vector<std::string> ids;
                if(scenario<16) {
                    ids.push_back(sketch.circles.front().center_point_id);
                    for(const auto& c:sketch.constraints)if(c.kind==K::Tangent)ids.push_back(c.first_point_id);
                } else {
                    const auto& a=sketch.arcs.front();ids={a.center_point_id,a.start_point_id,a.end_point_id};
                }
                const auto* point=sketch.find_point(ids[(scenario-13)%3]);
                // Nearby authored and tangent-contact points can share the
                // same screen pick radius. Frame the requested contact before
                // asserting its exact identity and exercising the real drag.
                view->fit_points({sketch.world_point(point->x-4,point->y-4),
                    sketch.world_point(point->x+4,point->y+4)});flush();
                mouse(screen(point->x,point->y),QEvent::MouseMove,Qt::NoButton);
                check(view->hovered_candidate()&&
                    view->hovered_candidate()->kind==viewer::CandidateKind::SketchPoint&&
                    view->hovered_candidate()->semantic_key=="point:"+point->id,
                    "GUI drag did not offer the exact tangent centre/contact point");
                mouse(screen(point->x,point->y),QEvent::MouseButtonPress,Qt::LeftButton);
                const auto at=screen(point->x-1,point->y-.25);
                QMouseEvent drag(QEvent::MouseMove,at,QPointF(view->mapToGlobal(at.toPoint())),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
                QApplication::sendEvent(view,&drag);flush();
                mouse(screen(point->x-1,point->y-.25),QEvent::MouseButtonRelease,Qt::LeftButton);
            } else if(scenario>=7) {
                window.findChild<QAction*>(scenario%2?"sketchHorizontalAction":"sketchVerticalAction")->trigger();flush();
                const auto center=std::ranges::find_if(sketch.points,[](const auto& point){return std::abs(point.x-15)<1e-8 && std::abs(point.y+15)<1e-8;});
                check(center!=sketch.points.end(),"Free H/V point missing");
                const auto first=scenario<9?screen(-20,-20):screen(center->x,center->y);
                const auto second=scenario<9?screen(center->x,center->y):screen(-20,-20);
                click(first);click(second);
            } else {
                if(scenario>=5) {
                    window.findChild<QAction*>("sketchConstraintsAction")->trigger();flush();
                    auto* dialog=window.findChild<QDialog*>("sketchConstraintsDialog");check(dialog,"Automatic constraints dialog missing");
                    // This pair exercises H/V. Parallel and perpendicular
                    // inference have their own scenarios and can take priority.
                    for(const auto* name:{"sketchPerpendicularActionAutomatic","sketchParallelActionAutomatic"}) {
                        auto* toggle=dialog->findChild<QPushButton*>(name);
                        check(toggle,"Automatic direction control missing");toggle->setChecked(false);
                    }
                    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
                }
                window.findChild<QAction*>("sketchSegmentAction")->trigger();flush();
                click(screen(-8.31,3));click(scenario==6?screen(-20,3):screen(-8.31,10));
            }
            window.findChild<QAction*>("finishSketchAction")->trigger();flush();
            QDialog* properties{};
            properties=window.findChild<QDialog*>("featurePropertiesDialog");
            if(!properties)properties=window.findChild<QDialog*>("sketchPropertiesDialog");
            if(!properties)for(auto* d:window.findChildren<QDialog*>())if(d->isVisible()&&d->findChild<QDialogButtonBox*>())properties=d;
            check(properties,"External constraint test did not return to Properties");
            properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            const auto saved=window.execute_console_command("save");
            if(!saved.ok){window.grab().save(QString::fromStdString((directory/"external-constraint-failure.png").string()));throw std::runtime_error("External constraint save failed: "+saved.code+": "+saved.message);}
            const auto reopened=document::PartDocument::load(path);
            const auto result=reopened.sketches[sketch_index];
            if(supplied.isEmpty()&&!form_scenario)
                for(std::size_t i=0;i<sketch_index;++i)
                    check(reopened.sketches[i].serialized()==part.sketches[i].serialized(),
                        "Sketch interaction changed a preceding read-only source Sketch");
            if(scenario<=1)check(std::ranges::any_of(result.constraints,[](const auto& c){return c.kind==K::Tangent;}),"External Tangent was not committed by mouse selection");
            else if(scenario<=3) {
                check(std::ranges::any_of(result.constraints,[](const auto& c){return c.kind==K::EqualLength;}),"External sliding EqualLength was not committed");
                check(std::abs(result.find_point(result.segments[0].second_point_id)->x+7)<1e-8,"GUI EqualLength did not produce 7 mm arms");
            } else if(scenario==11) {
                check(std::ranges::count_if(result.constraints,[](const auto& c){return c.kind==K::Tangent&&!c.first_point_id.empty();})==2,
                    "GUI double tangent did not persist two real contact points");
                const auto* center=result.find_point(result.circles.front().center_point_id);
                check(std::abs(center->y+result.circles.front().radius)<1e-8 &&
                    std::abs(std::hypot(center->x-3,center->y+7)-result.circles.front().radius-3)<1e-8,
                    "GUI circle did not remain tangent to both axis and external arc");
            } else if(scenario==12) {
                check(!result.curve_trims.empty(),"GUI external arc contour was not trimmed");
            } else if(scenario>=27) {
                const bool native=scenario>=35;
                const bool parallel=scenario<=28||(scenario>=31&&scenario<=32)||(scenario>=35&&scenario<=36);
                const bool external=!native&&scenario<=30;
                const auto& driven=result.segments.back();
                const auto* first=result.find_point(driven.first_point_id);
                const auto* second=result.find_point(driven.second_point_id);
                const double dx=second->x-first->x,dy=second->y-first->y;
                const double length=std::hypot(dx,dy);
                check(length>1e-8&&(parallel?std::abs(dy):std::abs(dx))/length<1e-8,
                    "GUI external/axis direction relation did not satisfy its equation");
                const auto kind=parallel?K::Parallel:K::Perpendicular;
                const auto reference=native?result.segments.front().id:external?
                    horizontal->id:std::string("sketch_axis:x");
                check(std::ranges::any_of(result.constraints,[&](const auto& c) {
                        if(c.suppressed||c.kind!=kind)return false;
                        if(native)return (c.geometry_id==reference&&c.second_geometry_id==driven.id)||
                            (c.geometry_id==driven.id&&c.second_geometry_id==reference);
                        return c.geometry_id==reference&&c.second_geometry_id==driven.id;
                    }),native?"GUI native direction relation lost one selection order":
                        "GUI external/axis direction relation lost stationary/driven identity");
            } else if(scenario>=25) {
                const auto& side=result.segments[1];
                const auto* first=result.find_point(side.first_point_id);
                const auto* second=result.find_point(side.second_point_id);
                check(first&&second&&std::abs(first->x+20)<1e-8&&
                        std::abs(second->x+20)<1e-8,
                    "GUI whole-segment C did not move both endpoints onto the external line");
                check(std::ranges::count_if(result.constraints,[&](const auto& c) {
                        return !c.suppressed&&c.kind==K::PointOnLine&&
                            c.geometry_id==vertical->id&&
                            (c.first_point_id==side.first_point_id||
                             c.first_point_id==side.second_point_id);
                    })==2,
                    "GUI whole-segment C did not persist two endpoint incidences");
            } else if(scenario>=19) {
                check(!result.bsplines.empty() && result.curve_trims.size()==expected_trim->curve_trims.size() &&
                    std::ranges::none_of(result.curve_trims,[](const auto& t){return t.broken;}),
                    "GUI tangent contour trim deleted the complete Reference Profile");
                for(const auto& expected:expected_trim->curve_trims)check(std::ranges::any_of(result.curve_trims,[&](const auto& t){return std::abs(t.start-expected.start)<1e-8 && std::abs(t.end-expected.end)<1e-8;}),
                    "GUI trim retained another exact contour interval");
            } else if(scenario>=13) {
                const auto center_id=scenario<16?result.circles.front().center_point_id:result.arcs.front().center_point_id;
                const auto* center=result.find_point(center_id);const auto* original=sketch.find_point(center_id);
                const double radius=scenario<16?result.circles.front().radius:result.arcs.front().radius;
                check(std::hypot(center->x-original->x,center->y-original->y)>1e-5,
                    "GUI tangent point drag did not move actual geometry");
                check(std::abs(center->y+radius)<1e-8 && std::abs(std::hypot(center->x-3,center->y+7)-radius-3)<1e-8,
                    "GUI tangent point drag lost one of its tangencies");
            } else if(scenario>=7) {
                const auto kind=scenario%2?K::Horizontal:K::Vertical;
                const auto original=std::ranges::find_if(sketch.points,[](const auto& point){return std::abs(point.x-15)<1e-8 && std::abs(point.y+15)<1e-8;});
                check(std::ranges::any_of(result.constraints,[&](const auto& c){return c.kind==kind &&
                    (c.first_point_id==original->id || c.second_point_id==original->id);}),
                    "GUI H/V did not accept an external point and free native point");
                const auto* center=result.find_point(original->id);
                check(std::abs((kind==K::Horizontal?center->y:center->x)+20)<1e-8,"GUI H/V did not follow external point");
            } else {
                check(result.segments.size()==2,"Endpoint line was rejected");
                const auto expected=scenario==4?K::Perpendicular:scenario==5?K::Vertical:K::Horizontal;
                check(std::ranges::any_of(result.constraints,[&](const auto& c){return c.kind==expected&&
                    (expected==K::Perpendicular?c.second_geometry_id==result.segments.back().id:
                        c.first_point_id==result.segments.back().first_point_id&&c.second_point_id==result.segments.back().second_point_id);}),"Endpoint C lost its P/H/V relation to the first point");
            }
            if(result.external_references!=sketch.external_references) {
                const auto before=commands::Json::parse(sketch.serialized()).at("external_references");
                const auto after=commands::Json::parse(result.serialized()).at("external_references");
                std::cerr<<"External constraint reference difference: "<<commands::Json::diff(before,after).dump()<<'\n';
            }
            check(result.external_references==sketch.external_references,"Sketch constraint changed its external source geometry");
            check(window.execute_console_command("undo").ok&&window.execute_console_command("save").ok,"External constraint Undo failed");
            // Both tangent additions, like all other pending gestures, belong
            // to the single confirmed Properties transaction.
            check(document::PartDocument::load(path).sketches[sketch_index].serialized()==sketch.serialized(),"External constraint Undo changed the original Sketch");
            check(window.execute_console_command("redo").ok&&window.execute_console_command("save").ok,"External constraint Redo failed");
            check(document::PartDocument::load(path).sketches[sketch_index].serialized()==result.serialized(),"External constraint Redo did not restore the saved Sketch");
            std::cout<<"External constraint GUI scenario "<<scenario<<" passed\n";
          } catch(const std::exception& error) {
            ++failures;std::cerr<<"External constraint GUI scenario "<<scenario<<" failed: "<<error.what()<<'\n';
          }
        }
        return failures?1:0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
