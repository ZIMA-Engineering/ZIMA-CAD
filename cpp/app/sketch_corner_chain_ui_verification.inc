int verify_sketch_corner_chain_ui(QApplication& application,const std::filesystem::path& directory) {
    using namespace zima;
    if(qEnvironmentVariableIsSet("ZIMA_SKETCH_TRACE"))qInstallMessageHandler([](QtMsgType,const QMessageLogContext&,const QString& message){std::cerr<<message.toStdString()<<'\n';});
    try {
        const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        const auto source=qEnvironmentVariable("ZIMA_VERIFY_CORNER_CHAIN_FILE");
        auto part=document::PartDocument::create_default();
        if(!source.isEmpty())part=document::PartDocument::load(std::filesystem::path(source.toStdWString()));
        else if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CORNER_THIN")) {
            auto profile=sketcher::Sketch::create_default();
            const auto sides=profile.add_rectangle(0,0,30,40);
            static_cast<void>(profile.add_corner_fillet(sides[1],sides[2],8.619847297682325));
            profile.corner_radii.front().dimension_visible=true;
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CORNER_EQUAL_DIMENSION")) {
                static_cast<void>(profile.add_corner_fillet(sides[0],sides[3],8.619847297682325));
                static_cast<void>(profile.add_equal_radius_constraint(profile.corner_radii[0].id,profile.corner_radii[1].id));
            }
            auto feature=document::PartDocument::create_feature_container(profile.id);
            feature.feature.result_type=document::ProfileResultType::Thin;feature.feature.thin_thickness=1;
            feature.feature.sides[0].length=20;profile.owner_container_id=feature.id;
            part.history={feature};part.sketches={profile};document::BodyHistoryGraph graph;
            static_cast<void>(graph.create_body("Rounded Thin GUI"));graph.insert({document::PartHistoryKind::Feature,feature.id});
            part.set_body_history(graph);part.resolve_constructions();
        }
        else if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CORNER_EQUAL_FOUR")) {
            auto profile=sketcher::Sketch::create_default();
            const auto sides=profile.add_rectangle(0,0,60,40);
            for(std::size_t i=0;i<4;++i)static_cast<void>(profile.add_corner_fillet(sides[i],sides[(i+1)%4],3));
            if(!qEnvironmentVariableIsSet("ZIMA_VERIFY_CORNER_EQUAL_DRAG"))
                profile.corner_radii.back().dimension_visible=true;
            auto feature=document::PartDocument::create_sketch_container();
            profile.owner_container_id=feature.id;
            part.history={feature};part.sketches={profile};document::BodyHistoryGraph graph;
            static_cast<void>(graph.create_body("Four equal rectangle corners"));
            graph.insert({document::PartHistoryKind::Feature,feature.id});part.set_body_history(graph);part.resolve_constructions();
        }
        else {
            auto profile=sketcher::Sketch::create_default();
            for(const auto xy:std::vector<std::array<double,2>>{{0,0},{50,0},{0,-50},{5,-50},{5,-5},{50,-5}})
                profile.points.push_back(sketcher::Sketch::create_point(xy[0],xy[1]));
            for(const auto ij:std::vector<std::array<int,2>>{{0,1},{2,0},{3,4},{4,5},{1,5},{3,2}})
                profile.segments.push_back(sketcher::Sketch::create_segment(profile.points[ij[0]].id,profile.points[ij[1]].id));
            for(const auto i:{0,3,5})static_cast<void>(profile.add_segment_constraint(profile.segments[i].id,sketcher::ConstraintKind::Horizontal));
            for(const auto i:{1,2,4})static_cast<void>(profile.add_segment_constraint(profile.segments[i].id,sketcher::ConstraintKind::Vertical));
            static_cast<void>(profile.add_point_reference_constraint(profile.points[0].id,"sketch_origin"));
            static_cast<void>(profile.add_segment_pair_constraint(profile.segments[0].id,profile.segments[1].id,sketcher::ConstraintKind::EqualLength));
            static_cast<void>(profile.add_segment_pair_constraint(profile.segments[5].id,profile.segments[4].id,sketcher::ConstraintKind::EqualLength));
            profile.apply_dimension(profile.create_segment_dimension(profile.segments[0].id));
            profile.apply_dimension(profile.create_segment_dimension(profile.segments[4].id));
            static_cast<void>(profile.add_corner_fillet(profile.segments[2].id,profile.segments[3].id,9.559749055366167));
            auto feature=document::PartDocument::create_extrusion_container(profile.id);
            feature.feature_kind=document::FeatureKind::Feature;feature.feature.sketch_id=profile.id;
            feature.feature.sides[0].operation=document::FeatureSideOperation::Extrusion;feature.feature.sides[0].length=10;
            profile.owner_container_id=feature.id;part.history={feature};part.sketches={profile};
            document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Corner chain"));
            graph.insert({document::PartHistoryKind::Feature,feature.id});part.set_body_history(graph);part.resolve_constructions();
        }
        const auto sketch=part.sketches.front();
        const auto path=directory/"corner-chain-copy.prtz";
        part.save(path);
        const auto verify_thin=[&] {
            if(!qEnvironmentVariableIsSet("ZIMA_VERIFY_CORNER_THIN"))return;
            std::vector<kernel::BodyResult> calculated;const auto saved=document::PartDocument::load(path,&calculated);
            check(!calculated.empty()&&calculated.back().calculation_errors.empty(),"GUI rounded Thin profile retained a calculation error");
            auto body=calculated.back();kernel::OcctKernel engine;engine.ensure_body_properties(body);
            double rounding{};for(const auto& corner:saved.sketches.front().corner_radii)rounding+=(2*corner.radius-1)*(1-std::acos(-1.)/4);
            const double expected=20*(30*40-28*38-rounding);
            check(std::abs(body.volume-expected)<1e-5,"GUI rounded Thin volume disagrees with its independent section area");
        };
        app::AssemblyWorkspaceWindow window(QString::fromStdString(directory.string()));window.resize(1200,900);window.show();
        check(window.open_document_path(QString::fromStdString(path.string())),"Corner fixture failed to open");flush();
        check(activate_test_body(application,window,part.body_history.bodies().front().scope.id),"Corner Body unavailable");flush();
        auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
        for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==sketch.id&&(*i)->data(0,Qt::UserRole+3)=="part-sketch"){row=*i;break;}
        check(row,"Corner Sketch row missing");window.show_tree_item_properties(row);flush();
        auto* open=window.findChild<QPushButton*>("sketchOpenButton");
        if(!open)open=window.findChild<QPushButton*>("featureSketchButton");
        if(open){open->click();flush();}
        check(window.findChild<QAction*>("finishSketchAction")->isEnabled(),"Sketch editor did not open");
        QEventLoop animation;QTimer::singleShot(950,&animation,&QEventLoop::quit);animation.exec();
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());check(view,"View missing");
        const bool four=qEnvironmentVariableIsSet("ZIMA_VERIFY_CORNER_EQUAL_FOUR");
        if(four) {
            const auto pick_corner=[&](const std::string& id) {
                for(int y=8;y<view->height()-8;y+=3)for(int x=8;x<view->width()-8;x+=3) {
                    const QPointF point(x,y);const auto offered=view->selection_candidates_at(point);
                    if(offered.empty()||offered.front().owner_id!=sketch.id||offered.front().semantic_key!="corner_radius:"+id)continue;
                    for(const auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                        QMouseEvent event(type,point,QPointF(view->mapToGlobal(point.toPoint())),
                            type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                            type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                        QApplication::sendEvent(view,&event);flush();
                    }
                    return;
                }
                throw std::runtime_error("Common picker did not offer a rounded rectangle corner for equality");
            };
            for(std::size_t i=0;i<3;++i) {
                window.findChild<QAction*>("sketchEqualAction")->trigger();flush();
                pick_corner(sketch.corner_radii[i].id);pick_corner(sketch.corner_radii[i+1].id);
            }
            QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(view,&escape);flush();
        }
        const auto committed_before=window.execute_console_command("documents").data;
        const auto draft_history=[&](bool redo) {
            auto* action=window.findChild<QAction*>(redo?"redoAction":"undoAction");
            check(action&&action->isEnabled(),"Corner draft history action is unavailable");
            action->trigger();flush();
            check(window.execute_console_command("documents").data==committed_before,
                "Corner draft history changed the committed document");
        };
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CORNER_EQUAL_DIMENSION")) {
            const auto driver=std::ranges::find_if(sketch.corner_radii,[](const auto& r){return r.dimension_visible;});
            check(driver!=sketch.corner_radii.end(),"Driving corner dimension missing");
            viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;
            candidate.owner_id=sketch.id;candidate.semantic_key="corner_dimension:"+driver->id;
            for(std::size_t i=0;i<view->mesh().dimensions.size();++i) {
                const auto& ref=view->mesh().dimensions[i].reference;
                if(ref.owner_id==candidate.owner_id && ref.semantic_key==candidate.semantic_key)
                    candidate.geometry_index=i;
            }
            const bool thin=qEnvironmentVariableIsSet("ZIMA_VERIFY_CORNER_THIN");
            for(const double value:(four||thin)?std::vector<double>{5,2,4}:std::vector<double>{5}) {
                window.edit_dimension_inline(candidate);flush();
                auto* field=view->findChild<QLineEdit*>("inlineDimensionValueEdit");
                check(field,"Corner dimension inline editor missing");
                field->setText(QString::number(value));QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                QApplication::sendEvent(field,&enter);flush();
                check(view->candidate_dimension_value(candidate).has_value() &&
                    std::abs(*view->candidate_dimension_value(candidate)-value)<1e-7,"Inline corner edit failed");
            }
            if(four) {
                const auto expected=window.active_sketch_for_test()->serialized();
                for(const double value:{2.,5.,3.}) {
                    draft_history(false);
                    check(std::ranges::all_of(window.active_sketch_for_test()->corner_radii,
                        [&](const auto& corner){return std::abs(corner.radius-value)<1e-7;}),
                        "Four-corner draft Undo lost connected equality");
                }
                for(int i=0;i<3;++i)draft_history(true);
                check(window.active_sketch_for_test()->serialized()==expected,
                    "Four-corner draft Redo lost Sketch identities");
            }
            window.findChild<QAction*>("finishSketchAction")->trigger();flush();
            for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible())if(auto* buttons=dialog->findChild<QDialogButtonBox*>())if(auto* ok=buttons->button(QDialogButtonBox::Ok)){ok->click();flush();break;}
            check(window.execute_console_command("save").ok,"Equal corner Save failed");
            const auto after=document::PartDocument::load(path);
            verify_thin();
            check(after.sketches.front().corner_radii.size()==(four?4:2) &&
                    std::ranges::all_of(after.sketches.front().corner_radii,[&](const auto& r){return std::abs(r.radius-((four||thin)?4:5))<1e-7;}),"Saved equal radii differ from edited value");
            check(after.sketches.front().points==sketch.points && after.sketches.front().segments==sketch.segments &&
                (four?std::ranges::count_if(after.sketches.front().constraints,[](const auto& c){return !c.suppressed&&c.kind==sketcher::ConstraintKind::EqualRadius;})==3:
                    after.sketches.front().constraints==sketch.constraints),"Equal radius edit changed source geometry or constraints");
            check(window.execute_console_command("undo").ok && window.execute_console_command("save").ok,"Equal corner Undo failed");
            check(document::PartDocument::load(path).sketches.front().serialized()==sketch.serialized(),
                "One document Undo did not restore the complete pre-Properties Sketch");
            check(window.execute_console_command("redo").ok && window.execute_console_command("save").ok,"Equal corner Redo failed");
            check(document::PartDocument::load(path).sketches.front().serialized()==after.sketches.front().serialized(),"Equal corner Redo did not restore edited sketch");
            std::cout<<"Equal corner inline dimension, native save/reopen and Undo/Redo passed\n";return 0;
        }
        const auto local=[&](QPointF p){const auto ray=view->ray_at(p);check(ray.has_value(),"Camera ray missing");const auto q=sketch.intersect_ray(ray->first,ray->second);check(q.has_value(),"Camera not facing Sketch");return *q;};
        const auto a=local({0,0}),b=local({100,0}),c=local({0,100});
        const double ux=(b[0]-a[0])/100,uy=(b[1]-a[1])/100,vx=(c[0]-a[0])/100,vy=(c[1]-a[1])/100,det=ux*vy-uy*vx;
        const auto screen=[&](double x,double y){return QPointF(((x-a[0])*vy-(y-a[1])*vx)/det,(ux*(y-a[1])-uy*(x-a[0]))/det);};
        const auto mouse=[&](QPointF p,QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons held,Qt::KeyboardModifiers modifiers=Qt::NoModifier){QMouseEvent event(type,p,QPointF(view->mapToGlobal(p.toPoint())),button,held,modifiers);QApplication::sendEvent(view,&event);flush();};
        const auto click=[&](QPointF p,Qt::KeyboardModifiers modifiers){mouse(p,QEvent::MouseMove,Qt::NoButton,Qt::NoButton,modifiers);mouse(p,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton,modifiers);mouse(p,QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton,modifiers);};
        const auto select_segment=[&](std::size_t index) {
            const auto& segment=sketch.segments.at(index);
            const auto ends=sketch.visible_segment_endpoints(segment.id);
            check(ends.has_value(),"Segment endpoints unavailable");
            std::optional<QPointF> hit;std::size_t cycle_count=1000;
            for(int i=10;i<90;++i) {
                const double t=i/100.;const auto p=screen(
                    ends->first[0]*(1-t)+ends->second[0]*t,
                    ends->first[1]*(1-t)+ends->second[1]*t);
                const auto candidates=view->selection_candidates_at(p);
                for(std::size_t j=0;j<candidates.size();++j)
                    if(candidates[j].kind==viewer::CandidateKind::SketchSegment &&
                        candidates[j].semantic_key=="segment:"+segment.id && j<cycle_count){hit=p;cycle_count=j;}
                if(cycle_count==0)break;
            }
            check(hit.has_value(),"Profile leg not offered by common picker");
            mouse(*hit,QEvent::MouseMove,Qt::NoButton,Qt::NoButton,Qt::ControlModifier);
            for(std::size_t i=0;i<cycle_count;++i) {
                mouse(*hit,QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton,Qt::ControlModifier);
                mouse(*hit,QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton,Qt::ControlModifier);
            }
            click(*hit,Qt::ControlModifier);
        };
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_CORNER_EQUAL_DRAG")) {
            const auto read_sketch=[&] {
                // Sketch Properties owns a private draft until OK. Console
                // entity queries intentionally read the committed document.
                const auto* draft=window.active_sketch_for_test();
                check(draft&&draft->id==sketch.id,"Active corner Sketch draft missing");
                return *draft;
            };
            const auto verify_radius=[&](double value) {
                const auto snapshot=read_sketch();const auto* current=&snapshot;
                check(window.execute_console_command("documents").data==committed_before,
                    "Corner mouse gesture committed before Properties OK");
                const double actual=current->corner_radii.front().radius;
                std::cout<<"Mouse radius requested "<<value<<" actual "<<actual<<std::endl;
                check(std::abs(actual-value)<1e-3,"Corner mouse gesture missed its requested radius");
                check(current->points==sketch.points&&current->segments==sketch.segments,
                    "Equal corner drag changed authored supports");
                check(std::ranges::all_of(current->corner_radii,[&](const auto& r){return std::abs(r.radius-actual)<1e-7;}),
                    "Equal corner drag did not update all four radii");
                check(std::ranges::count_if(current->constraints,[](const auto& c){return !c.suppressed&&c.kind==sketcher::ConstraintKind::EqualRadius;})==3,
                    "Equal corner drag lost relation identities");
                const auto profile=current->evaluated_profile_sketch();
                check(profile.arcs.size()==(value==0?0:4),"Zero equal corners did not restore sharp geometry");
                for(const auto& arc:profile.arcs)for(const auto& id:{arc.start_point_id,arc.end_point_id}) {
                    const auto* p=profile.find_point(id);const auto* center=profile.find_point(arc.center_point_id);
                    check(p&&center&&std::abs(std::hypot(p->x-center->x,p->y-center->y)-actual)<1e-7,
                        "Equal corner GUI violates the independent circle equation");
                }
            };
            for(std::size_t i=0;i<4;++i)for(const auto* side:{":first",":second"})for(const double value:{5.,2.}) {
                const auto before=read_sketch().serialized();
                const auto& corner=sketch.corner_radii[i];
                const auto point=std::ranges::find_if(view->mesh().points,[&](const auto& p){
                    return p.reference.owner_id==sketch.id&&p.reference.semantic_key=="corner_radius_handle:"+corner.id+side;
                });
                check(point!=view->mesh().points.end(),"Dependent corner tangent handle missing");
                const auto xy=sketch.local_point(point->position);const auto start=screen(xy[0],xy[1]);
                const auto* vertex=sketch.find_point(corner.vertex_id);
                std::array<double,2> offset{};
                for(const auto& segment_id:{corner.first_segment_id,corner.second_segment_id}) {
                    const auto segment=std::ranges::find(sketch.segments,segment_id,&sketcher::SketchSegment::id);
                    const auto* other=sketch.find_point(segment->first_point_id==vertex->id?segment->second_point_id:segment->first_point_id);
                    const double length=std::hypot(other->x-vertex->x,other->y-vertex->y);
                    offset[0]+=(other->x-vertex->x)*value/length;offset[1]+=(other->y-vertex->y)*value/length;
                }
                const auto target=screen(vertex->x+offset[0],vertex->y+offset[1]);
                mouse(start,QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
                mouse(start,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
                mouse(target,QEvent::MouseMove,Qt::NoButton,Qt::LeftButton);
                mouse(target,QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);flush();
                std::cout<<"Equal corner mouse driver "<<i<<side<<" R "<<value<<std::endl;
                verify_radius(value);
                const auto after=read_sketch().serialized();
                draft_history(false);check(read_sketch().serialized()==before,"Corner drag draft Undo changed identities");
                draft_history(true);check(read_sketch().serialized()==after,"Corner drag draft Redo changed identities");
                verify_radius(value);
            }
            // Collapse through a dependent handle, then recreate through the
            // existing two-support gesture at a sharp authored vertex.
            const auto& corner=sketch.corner_radii.back();
            const auto point=std::ranges::find_if(view->mesh().points,[&](const auto& p){return p.reference.semantic_key=="corner_radius_handle:"+corner.id+":first";});
            check(point!=view->mesh().points.end(),"Collapse handle missing");
            const auto xy=sketch.local_point(point->position);const auto* vertex=sketch.find_point(corner.vertex_id);
            mouse(screen(xy[0],xy[1]),QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
            mouse(screen(xy[0],xy[1]),QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
            const auto sharp=screen(2*vertex->x-xy[0],2*vertex->y-xy[1]);
            mouse(sharp,QEvent::MouseMove,Qt::NoButton,Qt::LeftButton);
            mouse(sharp,QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);flush();verify_radius(0);
            select_segment(0);select_segment(3);
            const auto* original=sketch.find_point(sketch.segments[0].first_point_id);
            mouse(screen(original->x,original->y),QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
            mouse(screen(original->x,original->y),QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
            mouse(screen(original->x+4,original->y+4),QEvent::MouseMove,Qt::NoButton,Qt::LeftButton);
            mouse(screen(original->x+4,original->y+4),QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);flush();verify_radius(4);
            const auto revived=read_sketch().serialized();
            draft_history(false);verify_radius(0);
            draft_history(true);verify_radius(4);
            check(read_sketch().serialized()==revived,"Revival draft Redo changed identities");
            view->grabFramebuffer().save(QString::fromStdString((directory/"equal-corner-drag.png").string()));
            const auto expected=read_sketch().serialized();
            window.findChild<QAction*>("finishSketchAction")->trigger();flush();
            for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible())if(auto* buttons=dialog->findChild<QDialogButtonBox*>())if(auto* ok=buttons->button(QDialogButtonBox::Ok)){ok->click();flush();break;}
            check(window.execute_console_command("save").ok,"Equal corner drag save failed");
            check(document::PartDocument::load(path).sketches.front().serialized()==expected,"Equal corner drag reopen changed identities");
            check(window.execute_console_command("undo").ok&&window.execute_console_command("save").ok,"Equal corner revival Undo failed");
            check(document::PartDocument::load(path).sketches.front().serialized()==sketch.serialized(),
                "One document Undo did not restore the complete pre-Properties Sketch");
            check(window.execute_console_command("redo").ok&&window.execute_console_command("save").ok,"Equal corner revival Redo failed");
            check(document::PartDocument::load(path).sketches.front().serialized()==expected,"Redo lost equal corner identities");
            std::cout<<"Four-corner dependent mouse drags, zero, revival, equations, save/reopen and Undo/Redo passed\n";return 0;
        }
        const bool rectangle_fixture=sketch.segments.size()==4;
        select_segment(rectangle_fixture?0:2);select_segment(rectangle_fixture?3:5);
        check(view->sketch_selection().size()==2,"Ctrl clicks did not select two native legs");
        const auto* corner=rectangle_fixture?sketch.find_point(sketch.segments[0].first_point_id):nullptr;
        const double corner_x=corner?corner->x:5,corner_y=corner?corner->y:-50;
        const double drag_x=corner_x+(rectangle_fixture?2:-2),drag_y=corner_y+2;
        mouse(screen(corner_x,corner_y),QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
        mouse(screen(corner_x,corner_y),QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
        mouse(screen(drag_x,drag_y),QEvent::MouseMove,Qt::NoButton,Qt::LeftButton);
        mouse(screen(drag_x,drag_y),QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
        view->grabFramebuffer().save(QString::fromStdString((directory/"corner-chain.png").string()));
        window.findChild<QAction*>("finishSketchAction")->trigger();flush();
        for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible())if(auto* buttons=dialog->findChild<QDialogButtonBox*>())if(auto* ok=buttons->button(QDialogButtonBox::Ok)){ok->click();flush();break;}
        const auto saved=window.execute_console_command("save");check(saved.ok,"Save failed");
        const auto after=document::PartDocument::load(path);
        verify_thin();
        check(after.sketches.front().corner_radii.size()==sketch.corner_radii.size()+1,"Second corner drag did not add a radius");
        check(after.sketches.front().segments==sketch.segments,"Corner drag changed source segments");
        check(after.sketches.front().constraints==sketch.constraints,"Corner drag changed source constraints");
        if(!sketch.corner_radii.empty())check(after.sketches.front().corner_radii.front()==sketch.corner_radii.front(),"Corner drag changed the first radius");
        check(after.sketches.front().evaluated_profile_sketch().arcs.size()==sketch.corner_radii.size()+1,"Reopened profile lost a fillet");
        check(window.execute_console_command("undo").ok,"Corner Undo failed");
        check(window.execute_console_command("save").ok,"Save after Undo failed");
        check(document::PartDocument::load(path).sketches.front().corner_radii.size()==sketch.corner_radii.size(),"One Undo did not restore the first radius only");
        check(window.execute_console_command("redo").ok,"Corner Redo failed");
        check(window.execute_console_command("save").ok,"Save after Redo failed");
        check(document::PartDocument::load(path).sketches.front().serialized()==after.sketches.front().serialized(),"Redo did not restore both radii exactly");
        std::cout<<"Sequential L corner drag, source constraints, Undo/Redo and native reopening passed\n";return 0;
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
