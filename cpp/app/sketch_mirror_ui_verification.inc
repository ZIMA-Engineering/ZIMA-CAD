#include "sketch_rectangle_drag_ui_verification.inc"

static void verify_mirror_trim_hole_dimension_ui(
        QApplication& application,const std::filesystem::path& directory) {
    using namespace zima;
    const auto check=[](bool value,const char* message) {
        if(!value)throw std::runtime_error(message);
    };
    const auto flush=[&] {
        application.processEvents();
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        application.processEvents();
    };
    for(const bool drive_reflected:{false,true}) {
        auto part=document::PartDocument::create_default();
        auto feature=document::PartDocument::create_sketch_container();
        auto sketch=sketcher::Sketch::create_default();
        sketch.owner_container_id=feature.id;
        constexpr double center_x=30.;
        constexpr double center_y=-36.39238741766315;
        constexpr double outer_radius=7.679739211000449;
        const auto source_outer=sketch.add_circle(
            center_x,center_y,outer_radius);
        const auto source_hole=sketch.add_circle(center_x,center_y,3.5);
        const auto left=sketch.add_segment(center_x-18.81904359069296,
            -6.7707900817850035,center_x-7.2262673488485705,
            -38.992282521690015);
        const auto right=sketch.add_segment(center_x+18.81904359069296,
            -6.7707900817850035,center_x+7.2262673488485705,
            -38.992282521690015);
        const auto contact=[&](const std::string& segment_id,bool first) {
            const auto segment=std::ranges::find(
                sketch.segments,segment_id,&sketcher::SketchSegment::id);
            return first?segment->first_point_id:segment->second_point_id;
        };
        static_cast<void>(sketch.add_point_on_circle_constraint(
            contact(left,false),source_outer));
        static_cast<void>(sketch.add_point_on_circle_constraint(
            contact(right,false),source_outer));
        const auto mirrored=sketch.mirror_geometry(
            {source_outer,source_hole,left,right},"sketch_axis:x");
        check(mirrored.geometry_ids.size()==4,
            "Mirror/Trim GUI fixture lost mirrored geometry");
        const auto reflected_outer=mirrored.geometry_ids[0];
        const auto reflected_hole=mirrored.geometry_ids[1];
        const auto topology=sketcher::sketch_trim_topology(sketch,false);
        const auto removable=std::ranges::find_if(topology,[&](const auto& piece) {
            return piece.geometry_id==reflected_outer;
        });
        check(removable!=topology.end(),
            "Mirror/Trim GUI fixture has no reflected Trim piece");
        static_cast<void>(sketcher::apply_sketch_trim(sketch,{*removable}));
        sketch.refresh_curve_dependencies();
        check(std::ranges::find(sketch.arcs,reflected_outer,
                  &sketcher::SketchArc::id)!=sketch.arcs.end()&&
              std::ranges::find(sketch.circles,source_hole,
                  &sketcher::SketchCircle::id)!=sketch.circles.end()&&
              std::ranges::find(sketch.circles,reflected_hole,
                  &sketcher::SketchCircle::id)!=sketch.circles.end(),
            "Mirror/Trim GUI fixture did not preserve both holes");
        part.history={feature};part.sketches={sketch};
        document::BodyHistoryGraph graph;
        const auto body=graph.create_body("Mirror Trim dimension");
        graph.insert({document::PartHistoryKind::Feature,feature.id});
        part.set_body_history(graph);part.resolve_constructions();
        const auto path=directory/("sketch-mirror-trim-hole-"+
            std::to_string(drive_reflected)+".prtz");
        part.save(path);

        app::AssemblyWorkspaceWindow window(
            QString::fromStdString(directory.string()));
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_HIDDEN_WINDOWS"))window.setAttribute(Qt::WA_DontShowOnScreen);
        window.resize(1200,900);window.show();
        check(window.open_document_path(QString::fromStdString(path.string())),
            "Mirror/Trim dimension fixture cannot open");flush();
        check(activate_test_body(application,window,body),
            "Mirror/Trim dimension Body cannot activate");flush();
        auto* tree=window.findChild<QTreeWidget*>("documentTree");
        QTreeWidgetItem* row{};
        for(QTreeWidgetItemIterator i(tree);*i;++i)
            if((*i)->data(0,Qt::UserRole).toString().toStdString()==sketch.id&&
               (*i)->data(0,Qt::UserRole+3)=="part-sketch") {row=*i;break;}
        check(row,"Mirror/Trim dimension Sketch row missing");
        window.show_tree_item_properties(row);flush();
        auto* open=window.findChild<QPushButton*>("sketchOpenButton");
        check(open,"Mirror/Trim dimension Sketch Open action missing");
        open->click();flush();
        QEventLoop animation;
        QTimer::singleShot(950,&animation,&QEventLoop::quit);animation.exec();
        auto* view=dynamic_cast<viewer::MeshView*>(
            window.findChild<QOpenGLWidget*>());
        check(view,"Mirror/Trim dimension View missing");
        const auto local=[&](QPointF pixel) {
            const auto ray=view->ray_at(pixel);
            check(ray.has_value(),"Mirror/Trim dimension ray missing");
            const auto point=sketch.intersect_ray(ray->first,ray->second);
            check(point.has_value(),"Mirror/Trim dimension plane missing");
            return *point;
        };
        const auto a=local({0,0}),b=local({100,0}),c=local({0,100});
        const double ux=(b[0]-a[0])/100,uy=(b[1]-a[1])/100;
        const double vx=(c[0]-a[0])/100,vy=(c[1]-a[1])/100;
        const double det=ux*vy-uy*vx;
        const auto screen=[&](double x,double y) {
            return QPointF(((x-a[0])*vy-(y-a[1])*vx)/det,
                (ux*(y-a[1])-uy*(x-a[0]))/det);
        };
        const auto mouse=[&](QPointF point,QEvent::Type type,
                Qt::MouseButton button,Qt::MouseButtons buttons=Qt::NoButton) {
            QMouseEvent event(type,point,
                QPointF(view->mapToGlobal(point.toPoint())),button,buttons,
                Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        };
        const auto click=[&](QPointF point) {
            mouse(point,QEvent::MouseMove,Qt::NoButton);
            mouse(point,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
            mouse(point,QEvent::MouseButtonRelease,Qt::LeftButton);
        };
        const auto pick=[&](QPointF point,const std::string& key) {
            const auto candidates=view->selection_candidates_at(point);
            const auto target=std::ranges::find(
                candidates,key,&viewer::ViewerCandidate::semantic_key);
            check(target!=candidates.end(),
                "Mirror/Trim hole is not offered to the dimension picker");
            mouse(point,QEvent::MouseMove,Qt::NoButton);
            for(auto current=candidates.begin();current!=target;++current) {
                mouse(point,QEvent::MouseButtonPress,Qt::RightButton,
                    Qt::RightButton);
                mouse(point,QEvent::MouseButtonRelease,Qt::RightButton);
            }
            mouse(point,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
            mouse(point,QEvent::MouseButtonRelease,Qt::LeftButton);
        };
        auto* dimension=window.findChild<QAction*>(
            "sketchUniversalDimensionAction");
        check(dimension&&dimension->isEnabled(),
            "Universal Dimension is unavailable after Mirror/Trim");
        dimension->trigger();flush();
        const auto driven=drive_reflected?reflected_hole:source_hole;
        const double hole_y=drive_reflected?-center_y:center_y;
        pick(screen(center_x+3.5,hole_y),"circle:"+driven);
        click(screen(center_x+13,hole_y+13));
        QEventLoop editor_delay;
        QTimer::singleShot(30,&editor_delay,&QEventLoop::quit);
        editor_delay.exec();flush();
        check(view->mesh().dimensions.size()==1,
            "Universal Dimension did not create the Mirror/Trim hole diameter");
        const auto& shown=view->mesh().dimensions.front();
        viewer::ViewerCandidate candidate;
        candidate.kind=viewer::CandidateKind::Dimension;
        candidate.owner_id=sketch.id;
        candidate.semantic_key=shown.reference.semantic_key;
        candidate.geometry_index=0;
        if(auto* automatic=view->findChild<QLineEdit*>(
                "inlineDimensionValueEdit");automatic&&automatic->isVisible()) {
            automatic->setText("8");
            QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
            QApplication::sendEvent(automatic,&enter);flush();
        } else {
            window.edit_dimension_inline(candidate);flush();
            auto* field=view->findChild<QLineEdit*>("inlineDimensionValueEdit");
            check(field&&field->isVisible(),
                "Created Mirror/Trim hole diameter is not editable");
            field->setText("8");
            QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
            QApplication::sendEvent(field,&enter);flush();
        }
        check(view->candidate_dimension_value(candidate).has_value()&&
              std::abs(*view->candidate_dimension_value(candidate)-8)<1e-6,
            "Mirror/Trim hole diameter edit did not reach the View");
        window.findChild<QAction*>("undoAction")->trigger();flush();
        check(view->mesh().dimensions.size()==1,
            "Mirror/Trim hole value Undo removed the dimension definition");
        window.findChild<QAction*>("undoAction")->trigger();flush();
        check(view->mesh().dimensions.empty(),
            "Mirror/Trim hole creation Undo failed");
        window.findChild<QAction*>("redoAction")->trigger();flush();
        check(view->mesh().dimensions.size()==1,
            "Mirror/Trim hole creation Redo failed");
        window.findChild<QAction*>("redoAction")->trigger();flush();
        check(view->mesh().dimensions.size()==1,
            "Mirror/Trim hole value Redo failed");
        window.findChild<QAction*>("finishSketchAction")->trigger();flush();
        for(auto* dialog:window.findChildren<QDialog*>())
            if(auto* properties=dynamic_cast<app::SketchPropertiesDialog*>(dialog);
                    properties&&properties->isVisible()) {
                properties->findChild<QDialogButtonBox*>()->button(
                    QDialogButtonBox::Ok)->click();flush();break;
            }
        check(window.execute_console_command("save").ok,
            "Mirror/Trim hole dimension Save failed");
        const auto reopened=document::PartDocument::load(path);
        const auto result=std::ranges::find(
            reopened.sketches,sketch.id,&sketcher::Sketch::id);
        check(result!=reopened.sketches.end()&&result->dimensions.size()==1&&
              result->dimensions.front().kind==sketcher::DimensionKind::Diameter,
            "Mirror/Trim hole diameter did not reopen");
        const auto source=std::ranges::find(
            result->circles,source_hole,&sketcher::SketchCircle::id);
        const auto reflected=std::ranges::find(
            result->circles,reflected_hole,&sketcher::SketchCircle::id);
        check(source!=result->circles.end()&&reflected!=result->circles.end()&&
              std::abs(source->radius-4)<1e-6&&
              std::abs(reflected->radius-4)<1e-6,
            "Mirror/Trim hole diameter did not propagate across the axis");
        check(std::ranges::find(result->arcs,reflected_outer,
                  &sketcher::SketchArc::id)!=result->arcs.end(),
            "Dimensioning a Mirror/Trim hole changed the trimmed outer curve");
    }
    std::cout<<"Mirror/Trim hole GUI: both mirrored selection orders, diameter edit, Undo/Redo and native reopen passed\n";
}

int verify_sketch_mirror_ui(QApplication& application,const std::filesystem::path& directory) {
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SYMMETRIC_RECTANGLE_ONLY"))return verify_sketch_rectangle_drag_ui(application,directory);
    using namespace zima;
    try {
        const auto check=[](bool value,const char* message){if(!value)throw std::runtime_error(message);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        verify_mirror_trim_hole_dimension_ui(application,directory);
        for(int case_id=0;case_id<9;++case_id) {
            const bool junction=case_id==8;
            const int axis_kind=case_id%4;const bool rounded=case_id>=4&&!junction;
            QSettings preferences(QString::fromStdString((directory/"config.ini").string()),QSettings::IniFormat);
            preferences.setValue("Application/Theme",axis_kind%2?"dark":"light");preferences.sync();
            auto part=document::PartDocument::create_default();auto feature=document::PartDocument::create_sketch_container();
            auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=feature.id;
            const auto first=sketch.add_segment(12,10,28,10),second=sketch.add_segment(28,10,28,junction?0:24);
            const auto seam=sketch.segments.back().second_point_id;
            if(junction)static_cast<void>(sketch.add_point_on_line_constraint(seam,"sketch_axis:x"));
            const auto source_circle=sketch.add_circle(18,18,2);
            if(rounded){static_cast<void>(sketch.add_corner_fillet(first,second,2));sketch.corner_radii.front().dimension_visible=true;sketch.corner_radii.front().dimension_placement=std::array{20.,6.};}
            const auto source_point=sketch.segments.front().first_point_id;
            auto dimension=sketch.create_segment_dimension(first);dimension.locked=false;sketch.apply_dimension(dimension);
            auto circle_dimension=sketch.create_circle_radius_dimension(source_circle);
            circle_dimension.locked=false;sketch.apply_dimension(circle_dimension);
            const auto axis=axis_kind<2?std::string(axis_kind==0?"sketch_axis:x":"sketch_axis:y"):
                sketch.add_segment(axis_kind==2?3:-20,-30,axis_kind==2?3:20,30,1e-6,true);
            if(axis_kind==3) {
                sketch.set_point_fixed(sketch.segments.back().first_point_id,true);
                sketch.set_point_fixed(sketch.segments.back().second_point_id,true);
            }
            auto support=sketcher::Sketch::create_default();auto support_feature=document::PartDocument::create_sketch_container();
            support.owner_container_id=support_feature.id;support_feature.feature.sketch_id=support.id;
            const auto support_point=support.add_point(20,18);
            auto reference=sketcher::Sketch::create_external_reference(sketcher::ExternalReferenceKind::Point);
            reference.source_document_id=part.document_id;reference.source_owner_id=support.id;
            reference.source_semantic_key="point:"+support_point;reference.cached_points={{20,18}};
            const auto reference_id=reference.id;sketch.add_external_reference(std::move(reference));
            part.history={support_feature,feature};part.sketches={support,sketch};document::BodyHistoryGraph graph;
            const auto body=graph.create_body("Mirror interaction");graph.insert({document::PartHistoryKind::Feature,support_feature.id});
            graph.insert({document::PartHistoryKind::Feature,feature.id});part.set_body_history(graph);part.resolve_constructions();
            const auto support_before=part.sketches.front().serialized();
            const auto path=directory/("sketch-mirror-"+std::to_string(case_id)+".prtz");part.save(path);
            app::AssemblyWorkspaceWindow window(QString::fromStdString(directory.string()));if(qEnvironmentVariableIsSet("ZIMA_VERIFY_HIDDEN_WINDOWS"))window.setAttribute(Qt::WA_DontShowOnScreen);window.resize(1200,900);window.show();
            check(window.open_document_path(QString::fromStdString(path.string())),"Mirror fixture cannot open");flush();
            check(activate_test_body(application,window,body),"Mirror fixture Body cannot activate");flush();
            auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
            for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==sketch.id&&(*i)->data(0,Qt::UserRole+3)=="part-sketch"){row=*i;break;}
            check(row,"Mirror Sketch row missing");window.show_tree_item_properties(row);flush();
            window.findChild<QPushButton*>("sketchOpenButton")->click();flush();
            QEventLoop animation;QTimer::singleShot(950,&animation,&QEventLoop::quit);animation.exec();
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());check(view,"Mirror View missing");
            const auto local=[&](QPointF pixel){const auto ray=view->ray_at(pixel);check(ray.has_value(),"Mirror View has no ray");const auto q=sketch.intersect_ray(ray->first,ray->second);check(q.has_value(),"Mirror View is not facing Sketch");return *q;};
            const auto a=local({0,0}),b=local({100,0}),c=local({0,100});
            const double ux=(b[0]-a[0])/100,uy=(b[1]-a[1])/100,vx=(c[0]-a[0])/100,vy=(c[1]-a[1])/100,det=ux*vy-uy*vx;
            const auto screen=[&](double x,double y){return QPointF(((x-a[0])*vy-(y-a[1])*vx)/det,(ux*(y-a[1])-uy*(x-a[0]))/det);};
            const auto mouse=[&](QPointF p,QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons=Qt::NoButton){QMouseEvent e(type,p,QPointF(view->mapToGlobal(p.toPoint())),button,buttons,Qt::NoModifier);QApplication::sendEvent(view,&e);flush();};
            const auto click=[&](QPointF p){mouse(p,QEvent::MouseMove,Qt::NoButton);mouse(p,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);mouse(p,QEvent::MouseButtonRelease,Qt::LeftButton);};
            auto* mirror=window.findChild<QAction*>("sketchMirrorAction");check(mirror&&mirror->isEnabled(),"Mirror command unavailable");
            // No preselection is an explicit no-op. Cancel after preselection
            // also leaves the Sketch unchanged and restores ordinary picking.
            mirror->trigger();flush();check(mirror->isEnabled(),"Mirror armed without source selection");
            click(screen(16,10));check(view->confirmed_candidate()&&view->confirmed_candidate()->semantic_key=="segment:"+first,"Mirror source click did not select its exact segment");
            mirror->trigger();flush();QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(view,&escape);flush();
            check(mirror->isEnabled(),"Cancelled Mirror did not restore command availability");
            // Use the ordinary selection rectangle for a connected pair.
            const auto p=screen(9,27),q=screen(31,junction?-3:7);
            mouse(p,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);mouse(q,QEvent::MouseMove,Qt::NoButton,Qt::LeftButton);mouse(q,QEvent::MouseButtonRelease,Qt::LeftButton);
            check(view->sketch_selection().size()>=2,"Mirror box selection did not collect a connected pair");
            check(std::ranges::any_of(view->sketch_selection(),[&](const auto& candidate){return candidate.semantic_key.find(reference_id)!=std::string::npos;}),
                "Mirror rectangle did not include the read-only reference");
            mirror->trigger();flush();check(!mirror->isEnabled(),"Mirror did not enter axis selection");
            const std::string axis_key=axis_kind<2?axis:"segment:"+axis;
            const auto axis_pixel=axis_kind==0?screen(-12,0):axis_kind==1?screen(0,-20):axis_kind==2?screen(3,-20):screen(-12,-18);
            const auto candidates=view->selection_candidates_at(axis_pixel);
            check(!candidates.empty()&&candidates.front().semantic_key==axis_key,"Mirror axis was not offered by the common picker");
            click(axis_pixel);
            check(mirror->isEnabled(),"Mirror axis click was ignored; command remained active");
            const auto geometry_keys=[&]{std::set<std::string> keys;for(const auto& edge:view->mesh().edges)if(edge.reference.owner_id==sketch.id&&edge.reference.semantic_key.starts_with("segment:"))keys.insert(edge.reference.semantic_key);return keys;};
            check(geometry_keys().size()==(axis_kind<2?4u:5u),"Mirror axis confirmation did not create both copied segments");
            window.findChild<QAction*>("undoAction")->trigger();flush();check(geometry_keys().size()==(axis_kind<2?2u:3u),"Mirror Undo did not remove exactly the copied pair");
            window.findChild<QAction*>("redoAction")->trigger();flush();check(geometry_keys().size()==(axis_kind<2?4u:5u),"Mirror Redo did not restore the copied pair");
            const double edited_circle_radius=2.25+.1*case_id;
            viewer::ViewerCandidate radius_candidate;radius_candidate.kind=viewer::CandidateKind::Dimension;
            radius_candidate.owner_id=sketch.id;radius_candidate.semantic_key="dimension:"+circle_dimension.id;
            for(std::size_t i=0;i<view->mesh().dimensions.size();++i)
                if(view->mesh().dimensions[i].reference.semantic_key==radius_candidate.semantic_key)
                    radius_candidate.geometry_index=i;
            window.edit_dimension_inline(radius_candidate);flush();
            auto* radius_editor=view->findChild<QLineEdit*>("inlineDimensionValueEdit");
            check(radius_editor&&radius_editor->isVisible(),"Mirrored circle radius editor did not open");
            radius_editor->setText(QString::number(edited_circle_radius,'g',15));
            QKeyEvent radius_enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
            QApplication::sendEvent(radius_editor,&radius_enter);flush();
            window.findChild<QAction*>("undoAction")->trigger();flush();
            window.findChild<QAction*>("redoAction")->trigger();flush();
            if(rounded) {
                const auto id=sketch.corner_radii.front().id;
                const auto dimension_row=[&]()->QTreeWidgetItem* {
                    for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==id&&
                        (*i)->data(0,Qt::UserRole+3)=="part-sketch-dimension")return *i;
                    return nullptr;
                };
                check(dimension_row(),"Intrinsic rounded radius is missing in the Sketch Tree");
                viewer::ViewerCandidate dimension;dimension.kind=viewer::CandidateKind::Dimension;dimension.owner_id=sketch.id;dimension.semantic_key="corner_dimension:"+id;
                for(std::size_t i=0;i<view->mesh().dimensions.size();++i)if(view->mesh().dimensions[i].reference.semantic_key==dimension.semantic_key)dimension.geometry_index=i;
                if(axis_kind%2==0) {
                    const auto label=view->candidate_dimension_label_position(dimension);check(label.has_value(),"Rounded radius has no pickable label");
                    std::optional<QPointF> hit;
                    for(int radius=0;radius<=24&&!hit;++radius)for(int dy=-radius;dy<=radius&&!hit;++dy)
                        for(int dx=-radius;dx<=radius&&!hit;++dx)if(std::max(std::abs(dx),std::abs(dy))==radius) {
                            const QPointF p=*label+QPoint(dx,dy);const auto candidates=view->selection_candidates_at(p);
                            if(!candidates.empty()&&candidates.front().semantic_key==dimension.semantic_key)hit=p;
                        }
                    check(hit.has_value(),"Rounded radius label has no unobstructed pickable text");click(*hit);
                    if(!view->confirmed_candidate()||view->confirmed_candidate()->semantic_key!=dimension.semantic_key) {
                        if(view->confirmed_candidate())std::cerr<<"Confirmed instead "<<view->confirmed_candidate()->semantic_key<<'\n';
                        window.grab().save(QString::fromStdString((directory/"rounded-radius-selection-failure.png").string()));
                    }
                    check(view->confirmed_candidate()&&view->confirmed_candidate()->semantic_key==dimension.semantic_key,"Rounded radius View click lost exact identity");
                    check(tree->currentItem()==dimension_row(),"Rounded radius View click did not synchronize Tree");
                } else {
                    auto* item=dimension_row();tree->scrollToItem(item);flush();const auto p=tree->visualItemRect(item).center();
                    QMouseEvent press(QEvent::MouseButtonPress,p,tree->viewport()->mapToGlobal(p),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
                    QMouseEvent release(QEvent::MouseButtonRelease,p,tree->viewport()->mapToGlobal(p),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(tree->viewport(),&press);QApplication::sendEvent(tree->viewport(),&release);flush();
                    check(view->confirmed_candidate()&&view->confirmed_candidate()->semantic_key==dimension.semantic_key,"Rounded radius Tree click lost exact View identity");
                }
                QKeyEvent remove(QEvent::KeyPress,Qt::Key_Delete,Qt::NoModifier);QApplication::sendEvent(&window,&remove);flush();
                check(!dimension_row()&&!view->candidate_dimension_label_position(dimension),"Intrinsic rounded radius survived Delete");
                check(geometry_keys().size()==(axis_kind<2?4u:5u),"Radius Delete removed supporting geometry");
                window.findChild<QAction*>("undoAction")->trigger();flush();check(dimension_row(),"Radius Delete Undo did not restore Tree annotation");
                window.findChild<QAction*>("redoAction")->trigger();flush();check(!dimension_row(),"Radius Delete Redo did not remove annotation");
                window.findChild<QAction*>("undoAction")->trigger();flush();
                view->clear_selection();click(screen(16,10));
                check(view->confirmed_candidate()&&
                    view->confirmed_candidate()->semantic_key=="segment:"+first,
                    "Rounded source segment was not selected for deletion");
                QKeyEvent remove_segment(QEvent::KeyPress,Qt::Key_Delete,Qt::NoModifier);
                QApplication::sendEvent(&window,&remove_segment);flush();
                check(!geometry_keys().contains("segment:"+first)&&
                    geometry_keys().size()==(axis_kind<2?3u:4u),
                    "Rounded source segment survived GUI Delete");
                window.findChild<QAction*>("undoAction")->trigger();flush();
                check(geometry_keys().contains("segment:"+first)&&
                    geometry_keys().size()==(axis_kind<2?4u:5u),
                    "Rounded segment Delete Undo did not restore geometry");
                window.findChild<QAction*>("redoAction")->trigger();flush();
                check(!geometry_keys().contains("segment:"+first),
                    "Rounded segment Delete Redo restored removed geometry");
                window.findChild<QAction*>("undoAction")->trigger();flush();
                check(geometry_keys().contains("segment:"+first),
                    "Rounded segment Delete restoration failed");
            }
            // Real point drag after leaving the command; verify its reflection
            // independently from persisted Symmetric equations after saving.
            click(screen(-18,35));const auto from=screen(12,10),to=screen(15,13);
            mouse(from,QEvent::MouseMove,Qt::NoButton);mouse(from,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);mouse(to,QEvent::MouseMove,Qt::NoButton,Qt::LeftButton);mouse(to,QEvent::MouseButtonRelease,Qt::LeftButton);
            window.findChild<QAction*>("finishSketchAction")->trigger();flush();
            for(auto* dialog:window.findChildren<QDialog*>())if(auto* properties=dynamic_cast<app::SketchPropertiesDialog*>(dialog);properties&&properties->isVisible())properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            const auto reopened=document::PartDocument::load(path);
            const auto& result=*std::ranges::find(reopened.sketches,sketch.id,&sketcher::Sketch::id);
            check(reopened.sketches.front().serialized()==support_before&&result.external_references.size()==1&&
                result.external_references.front().id==reference_id,"Mixed Mirror changed or copied its read-only source");
            check(result.segments.size()==(axis_kind<2?4u:5u),"Mirror native save/reopen lost geometry");
            check(result.circles.size()==2,"Mirror native save/reopen lost its reflected circle");
            const auto source_circle_value=std::ranges::find(result.circles,source_circle,&sketcher::SketchCircle::id);
            const auto reflected_circle_value=std::ranges::find_if(result.circles,[&](const auto& circle){return circle.id!=source_circle;});
            check(source_circle_value!=result.circles.end()&&reflected_circle_value!=result.circles.end()&&
                std::abs(source_circle_value->radius-edited_circle_radius)<1e-8&&
                std::abs(reflected_circle_value->radius-edited_circle_radius)<1e-8,
                "Mirrored circle did not follow its source radius edit after reopen");
            check(std::ranges::any_of(result.constraints,[&](const auto& relation){return
                relation.kind==sketcher::ConstraintKind::EqualRadius&&
                ((relation.geometry_id==source_circle&&relation.second_geometry_id==reflected_circle_value->id)||
                 (relation.second_geometry_id==source_circle&&relation.geometry_id==reflected_circle_value->id));}),
                "Mirror did not persist its circle radius relation");
            check(result.corner_radii.size()==(rounded?2u:0u),"Mirror GUI lost a selected rounded corner");
            if(rounded)check(std::abs(result.corner_radii[0].radius-result.corner_radii[1].radius)<1e-8,
                "Mirror GUI lost linked corner radii after dragging and reopen");
            check(std::hypot(result.find_point(source_point)->x-12,result.find_point(source_point)->y-10)>1,"Mirror source could not be dragged after completion");
            auto origin=std::array{0.,0.};auto direction=axis_kind==0?std::array{1.,0.}:std::array{0.,1.};
            if(axis_kind>=2) {
                const auto line=std::ranges::find(result.segments,axis,&sketcher::SketchSegment::id);
                check(line!=result.segments.end(),"Mirror lost its authored axis");
                const auto* a=result.find_point(line->first_point_id);const auto* b=result.find_point(line->second_point_id);
                origin={a->x,a->y};direction={b->x-a->x,b->y-a->y};
                if(axis_kind==3)check(origin==std::array{-20.,-30.}&&direction==std::array{40.,60.},"Locked Mirror axis moved");
            }
            int relations=0;
            for(const auto& relation:result.constraints)if(relation.kind==sketcher::ConstraintKind::Symmetric&&relation.geometry_id==axis) {
                const auto* source=result.find_point(relation.first_point_id);const auto* copy=result.find_point(relation.second_point_id);
                const auto dot=((source->x-origin[0])*direction[0]+(source->y-origin[1])*direction[1])/(direction[0]*direction[0]+direction[1]*direction[1]);
                check(std::hypot(copy->x-(2*(origin[0]+dot*direction[0])-source->x),copy->y-(2*(origin[1]+dot*direction[1])-source->y))<1e-6,"Saved Mirror point does not satisfy independent reflection equation");++relations;
            }
            if(junction) {
                check(std::ranges::count_if(result.segments,[&](const auto& line){
                    return line.first_point_id==seam||line.second_point_id==seam;
                })==2&&std::abs(result.find_point(seam)->y)<1.e-9,
                    "Mirror lost shared axis endpoint after Undo/Redo, drag and reopen");
            }
            check(relations==(junction?3:4)&&result.dimensions.size()==2&&
                std::ranges::any_of(result.dimensions,[&](const auto& value){return value.id==dimension.id;})&&
                std::ranges::any_of(result.dimensions,[&](const auto& value){return value.id==circle_dimension.id;}),
                "Mirror lost shared topology or duplicated source dimensions");
            if(axis_kind==3)view->grabFramebuffer().save(QString::fromStdString((directory/"sketch-mirror.png").string()));
            std::cout<<"Sketch Mirror GUI axis "<<axis_kind<<" rounded="<<rounded<<": source/axis picking, circle R edit, Cancel, Undo/Redo, point drag and native reopen passed\n";
        }
        return 0;
    }catch(const std::exception& error){std::cerr<<"Sketch Mirror GUI: "<<error.what()<<'\n';return 1;}
}

int verify_form_edge_display_ui(QApplication& application,const std::filesystem::path& directory) {
    using namespace zima;
    try {
        const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        for(std::size_t index:{0u,1u}) {
            auto part=document::PartDocument::load(std::filesystem::u8path(qgetenv("ZIMA_FORM_EDGE_EDIT_FIXTURE").toStdString()));
            const auto sketch=part.sketches.at(index);const auto body=part.body_history.active_body_id();
            const auto path=directory/("form-edge-edit-"+std::to_string(index)+".prtz");part.save(path);
            app::AssemblyWorkspaceWindow window(QString::fromStdString(directory.string()));window.resize(1200,900);window.show();
            check(window.open_document_path(QString::fromStdString(path.string())),"Edit fixture cannot open");flush();check(activate_test_body(application,window,body),"Edit Body cannot activate");flush();
            auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
            for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==sketch.id&&(*i)->data(0,Qt::UserRole+3)=="part-sketch"){row=*i;break;}
            check(row,"Edit Sketch missing");window.show_tree_item_properties(row);flush();
            QEventLoop animation;QTimer::singleShot(950,&animation,&QEventLoop::quit);animation.exec();
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());check(view,"Edit View missing");
            const auto local=[&](QPointF pixel){const auto ray=view->ray_at(pixel);check(ray.has_value(),"Edit ray missing");const auto p=sketch.intersect_ray(ray->first,ray->second);check(p.has_value(),"Edit plane missing");return *p;};
            const auto o=local({0,0}),u=local({100,0}),v=local({0,100});const double ux=(u[0]-o[0])/100,uy=(u[1]-o[1])/100,vx=(v[0]-o[0])/100,vy=(v[1]-o[1])/100,det=ux*vy-uy*vx;
            const auto screen=[&](double x,double y){return QPointF(((x-o[0])*vy-(y-o[1])*vx)/det,(ux*(y-o[1])-uy*(x-o[0]))/det);};
            const auto mouse=[&](QPointF p,QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons=Qt::NoButton){QMouseEvent e(type,p,QPointF(view->mapToGlobal(p.toPoint())),button,buttons,Qt::NoModifier);QApplication::sendEvent(view,&e);flush();};
            const auto value=[&](const std::string& id){const auto d=std::ranges::find(view->mesh().dimensions,"dimension:"+id,[](const auto& x){return x.reference.semantic_key;});check(d!=view->mesh().dimensions.end(),"Current dimension missing");return d->value;};
            const auto point=[&](const std::string& id){const auto p=std::ranges::find(view->mesh().points,"point:"+id,[](const auto& x){return x.reference.semantic_key;});check(p!=view->mesh().points.end(),"Current point missing");const auto q=sketch.intersect_ray(p->position,sketch.normal());check(q.has_value(),"Point plane missing");return *q;};
            const auto hover_current_only=[&](const kernel::ViewerMesh& old){
                view->clear_selection();
                for(const auto& edge:old.edges)if(edge.reference.owner_id==sketch.id&&!edge.construction&&edge.points.size()>1){
                    const auto p=sketch.intersect_ray(edge.points[edge.points.size()/3],sketch.normal());check(p.has_value(),"Old curve plane missing");const auto pixel=screen((*p)[0],(*p)[1]);mouse(pixel,QEvent::MouseMove,Qt::NoButton);
                    for(const auto& c:view->selection_candidates_at(pixel))check(c.owner_id!=sketch.id||c.geometry!=viewer::CandidateGeometry::OriginalReference,"Stale active Sketch reference offered after edit");
                    if(const auto c=view->hovered_candidate();c&&c->owner_id==sketch.id&&(c->kind==viewer::CandidateKind::SketchCurve||c->kind==viewer::CandidateKind::SketchSegment)){
                        const auto exact=view->candidate_edge(*c);check(exact.has_value(),"Hovered curve missing");check(exact->reference.semantic_key==c->semantic_key,"Hover identity disagrees with exact curve");
                    }
                }
            };
            const auto geometry_count=[&]{return std::ranges::count_if(view->mesh().edges,[&](const auto& e){return e.reference.owner_id==sketch.id&&(e.reference.semantic_key.starts_with("segment:")||e.reference.semantic_key.starts_with("circle:")||e.reference.semantic_key.starts_with("arc:"));});};
            const auto click=[&](double x,double y){const auto p=screen(x,y);mouse(p,QEvent::MouseMove,Qt::NoButton);mouse(p,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);mouse(p,QEvent::MouseButtonRelease,Qt::LeftButton);};
            for(const auto tool:{"sketchSegmentAction","sketchCircleAction"}) {
                std::set<std::string> existing;for(const auto& e:view->mesh().edges)if(e.reference.owner_id==sketch.id)existing.insert(e.reference.semantic_key);
                const auto before=geometry_count();auto* action=window.findChild<QAction*>(tool);check(action&&action->isEnabled(),"Draft geometry command unavailable");action->trigger();flush();click(-1,-3);click(1,-3);
                QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(view,&escape);flush();check(geometry_count()==before+1,"Draft geometry creation failed");
                const auto created=std::ranges::find_if(view->mesh().edges,[&](const auto& e){return e.reference.owner_id==sketch.id&&!existing.contains(e.reference.semantic_key);});check(created!=view->mesh().edges.end(),"Created curve identity missing");const auto created_key=created->reference.semantic_key;
                std::optional<QPointF> offered_pixel;
                for(double fraction:{.37,.63,.19,.81}) {
                    const auto position=fraction*(created->points.size()-1);const auto n=std::size_t(position);const auto t=position-n;
                    const auto a=created->points[n],b=created->points[std::min(n+1,created->points.size()-1)];
                    const auto p=sketch.intersect_ray({a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t},sketch.normal());check(p.has_value(),"Created curve plane missing");const auto pixel=screen((*p)[0],(*p)[1]);
                    const auto choices=view->selection_candidates_at(pixel);if(std::ranges::any_of(choices,[&](const auto& c){return c.owner_id==sketch.id&&c.semantic_key==created_key;})){offered_pixel=pixel;break;}
                }
                check(offered_pixel.has_value(),"Created curve has no offered pixel");view->clear_selection();const auto pick=*offered_pixel;
                mouse(pick,QEvent::MouseMove,Qt::NoButton);
                const auto offered=view->selection_candidates_at(pick);bool found=false;
                for(std::size_t attempt=0;attempt<offered.size();++attempt) {
                    if(const auto c=view->hovered_candidate();c&&c->owner_id==sketch.id&&c->semantic_key==created_key){found=true;break;}
                    mouse(pick,QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);mouse(pick,QEvent::MouseButtonRelease,Qt::RightButton);
                }
                check(found,"Created curve not offered for deletion");mouse(pick,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);mouse(pick,QEvent::MouseButtonRelease,Qt::LeftButton);
                QKeyEvent remove(QEvent::KeyPress,Qt::Key_Delete,Qt::NoModifier);QApplication::sendEvent(&window,&remove);flush();
                check(geometry_count()==before,"Draft geometry deletion failed");window.findChild<QAction*>("undoAction")->trigger();flush();check(geometry_count()==before+1,"Draft deletion Undo failed");window.findChild<QAction*>("redoAction")->trigger();flush();check(geometry_count()==before,"Draft deletion Redo failed");window.findChild<QAction*>("undoAction")->trigger();flush();check(geometry_count()==before+1,"Draft deletion restoration failed");
                if(std::string_view(tool)=="sketchCircleAction") {
                    const auto circle=std::ranges::find_if(view->mesh().edges,[&](const auto& e){return e.reference.owner_id==sketch.id&&e.reference.semantic_key.starts_with("circle:");});check(circle!=view->mesh().edges.end(),"Draft Circle missing before Trim");const auto circle_key=circle->reference.semantic_key;
                    auto* trim=window.findChild<QAction*>("sketchTrimAction");check(trim&&trim->isEnabled(),"Draft Trim unavailable");trim->trigger();flush();mouse(pick,QEvent::MouseMove,Qt::NoButton);mouse(pick,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);mouse(pick,QEvent::MouseButtonRelease,Qt::LeftButton);mouse(pick,QEvent::MouseButtonPress,Qt::MiddleButton,Qt::MiddleButton);mouse(pick,QEvent::MouseButtonRelease,Qt::MiddleButton);flush();
                    const auto has_circle=[&]{return std::ranges::any_of(view->mesh().edges,[&](const auto& e){return e.reference.owner_id==sketch.id&&e.reference.semantic_key==circle_key;});};
                    check(!has_circle(),"Draft Trim did not change Circle");window.findChild<QAction*>("undoAction")->trigger();flush();check(has_circle(),"Draft Trim Undo failed");window.findChild<QAction*>("redoAction")->trigger();flush();check(!has_circle(),"Draft Trim Redo failed");window.findChild<QAction*>("undoAction")->trigger();flush();check(has_circle(),"Draft Trim restoration failed");
                }
                window.findChild<QAction*>("undoAction")->trigger();flush();check(geometry_count()==before,"Draft creation Undo failed");window.findChild<QAction*>("redoAction")->trigger();flush();check(geometry_count()==before+1,"Draft creation Redo failed");window.findChild<QAction*>("undoAction")->trigger();flush();check(geometry_count()==before,"Draft geometry cleanup failed");
            }
            for(const auto& d:sketch.dimensions)for(double factor:{1.1,.95,1.05}){
                const auto old=view->mesh();const auto previous=value(d.id);viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;candidate.owner_id=sketch.id;candidate.semantic_key="dimension:"+d.id;
                for(std::size_t i=0;i<view->mesh().dimensions.size();++i)if(view->mesh().dimensions[i].reference.semantic_key==candidate.semantic_key)candidate.geometry_index=i;
                const auto label=view->candidate_dimension_label_position(candidate);check(label.has_value(),"Edit dimension label missing");
                mouse(*label,QEvent::MouseMove,Qt::NoButton);mouse(*label,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);mouse(*label,QEvent::MouseButtonRelease,Qt::LeftButton);mouse(*label,QEvent::MouseButtonDblClick,Qt::LeftButton,Qt::LeftButton);mouse(*label,QEvent::MouseButtonRelease,Qt::LeftButton);
                auto* editor=view->findChild<QLineEdit*>("inlineDimensionValueEdit");check(editor&&editor->isVisible(),"Mouse double-click did not open dimension editor");editor->setText(QString::number(sketcher::dimension_display_value(d,sketch.plane)*factor,'g',15));QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(editor,&enter);flush();const auto expected=sketcher::dimension_display_value(d,sketch.plane)*factor;if(std::abs(value(d.id)-expected)>=1e-6)std::cerr<<"Sketch "<<index<<" dimension "<<d.id<<" requested "<<expected<<" actual "<<value(d.id)<<'\n';check(std::abs(value(d.id)-expected)<1e-6,"GUI dimension edit rejected");hover_current_only(old);
                auto* undo=window.findChild<QAction*>("undoAction");auto* redo=window.findChild<QAction*>("redoAction");check(undo&&undo->isEnabled(),"Edited Sketch has no Undo");undo->trigger();flush();check(std::abs(value(d.id)-previous)<1e-6,"Dimension Undo failed");check(redo&&redo->isEnabled(),"Edited Sketch has no Redo");redo->trigger();flush();check(std::abs(value(d.id)-expected)<1e-6,"Dimension Redo failed");hover_current_only(old);
            }
            const auto handle=index==0?sketch.arcs.front().center_point_id:sketch.points[3].id;
            for(double delta:{.8,-.5,.6}){
                view->clear_selection();const auto old=view->mesh();const auto from=point(handle);const auto target=std::array{from[0]+(index?delta:0),from[1]+delta};
                mouse(screen(from[0],from[1]),QEvent::MouseMove,Qt::NoButton);mouse(screen(from[0],from[1]),QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);mouse(screen(target[0],target[1]),QEvent::MouseMove,Qt::NoButton,Qt::LeftButton);mouse(screen(target[0],target[1]),QEvent::MouseButtonRelease,Qt::LeftButton);
                const auto moved=point(handle);
                if(std::hypot(moved[0]-from[0],moved[1]-from[1])<=.03) {
                    std::cerr<<"Sketch "<<index<<" drag "<<handle<<" from "<<from[0]<<','<<from[1]<<" target "<<target[0]<<','<<target[1]<<" actual "<<moved[0]<<','<<moved[1]<<'\n';
                    for(const auto& c:view->selection_candidates_at(screen(from[0],from[1])))std::cerr<<"Candidate "<<int(c.kind)<<" "<<c.semantic_key<<'\n';
                    for(auto* label:window.findChildren<QLabel*>())if(label->isVisible()&&!label->text().isEmpty())std::cerr<<label->objectName().toStdString()<<": "<<label->text().toStdString()<<'\n';
                }
                check(std::hypot(moved[0]-from[0],moved[1]-from[1])>.03,"Allowed GUI point drag did not move");hover_current_only(old);
                window.findChild<QAction*>("undoAction")->trigger();flush();check(std::hypot(point(handle)[0]-from[0],point(handle)[1]-from[1])<1e-6,"Point drag Undo failed");window.findChild<QAction*>("redoAction")->trigger();flush();check(std::hypot(point(handle)[0]-moved[0],point(handle)[1]-moved[1])<1e-6,"Point drag Redo failed");hover_current_only(old);
            }
            view->grabFramebuffer().save(QString::fromStdString((directory/("form-edge-edit-"+std::to_string(index)+".png")).string()));
            const auto final_point=point(handle);
            window.findChild<QAction*>("finishSketchAction")->trigger();flush();
            QPointer<app::PrimitivePropertiesDialog> parent;
            for(auto* dialog:window.findChildren<QDialog*>())if(auto* properties=dynamic_cast<app::PrimitivePropertiesDialog*>(dialog);properties&&properties->isVisible())parent=properties;
            check(parent,"Edited profile did not return to Properties");parent->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            if(parent&&parent->isVisible())for(auto* label:parent->findChildren<QLabel*>())if(label->isVisible())std::cerr<<label->text().toStdString()<<'\n';
            check(!parent||!parent->isVisible(),"Edited profile OK did not close Properties");
            window.findChild<QAction*>("saveDocumentAction")->trigger();flush();const auto reopened=document::PartDocument::load(path);const auto& result=reopened.sketches.at(index);verification::tangency::arc_equations(result);
            const auto* saved=result.find_point(handle);check(saved,"Native reopen lost point identity");
            if(std::hypot(saved->x-final_point[0],saved->y-final_point[1])>=1e-6)std::cerr<<"Final point "<<final_point[0]<<','<<final_point[1]<<" saved "<<saved->x<<','<<saved->y<<'\n';
            check(std::hypot(saved->x-final_point[0],saved->y-final_point[1])<1e-6,"Native reopen lost Sketch edits");
            std::cout<<"FORM-EDGE Sketch "<<index<<": every dimension edited three times by mouse, three real point drags, hover of old curves, Undo/Redo, native reopen and independent equations passed\n";
        }
        return 0;
    }catch(const std::exception& error){std::cerr<<"FORM-EDGE edit/hover: "<<error.what()<<'\n';return 1;}
}

void verify_form_edge_dimension_ui(QApplication& application,const std::filesystem::path& directory,bool rectangle=false) {
    using namespace zima;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    std::ifstream file(qgetenv("ZIMA_FORM_EDGE_SKETCH_FIXTURE").toStdString());check(bool(file),"FORM-EDGE GUI fixture missing");std::stringstream buffer;buffer<<file.rdbuf();auto sketch=sketcher::Sketch::from_serialized(buffer.str());
    auto part=document::PartDocument::create_default();auto feature=document::PartDocument::create_sketch_container();feature.feature.sketch_id=sketch.id;sketch.owner_container_id=feature.id;part.history={feature};part.sketches={sketch};document::BodyHistoryGraph graph;auto body=graph.create_body("FORM-EDGE dimensions");graph.insert({document::PartHistoryKind::Feature,feature.id});part.set_body_history(graph);part.resolve_constructions();sketch=part.sketches.front();const auto path=directory/"form-edge-dimensions.prtz";part.save(path);
    app::AssemblyWorkspaceWindow window(QString::fromStdString(directory.string()));window.resize(1200,900);window.show();check(window.open_document_path(QString::fromStdString(path.string())),"FORM-EDGE GUI cannot open");flush();check(activate_test_body(application,window,body),"FORM-EDGE Body cannot activate");flush();auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==sketch.id&&(*i)->data(0,Qt::UserRole+3)=="part-sketch"){row=*i;break;}check(row,"FORM-EDGE Sketch missing");window.show_tree_item_properties(row);flush();window.findChild<QPushButton*>("sketchOpenButton")->click();flush();QEventLoop animation;QTimer::singleShot(950,&animation,&QEventLoop::quit);animation.exec();auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());check(view,"FORM-EDGE View missing");
    for(const auto& d:sketch.dimensions)for(double factor:{1.04,.97,1.02}) {
        viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;candidate.owner_id=sketch.id;candidate.semantic_key="dimension:"+d.id;for(std::size_t i=0;i<view->mesh().dimensions.size();++i)if(view->mesh().dimensions[i].reference.semantic_key==candidate.semantic_key)candidate.geometry_index=i;
        window.edit_dimension_inline(candidate);flush();auto* editor=view->findChild<QLineEdit*>("inlineDimensionValueEdit");check(editor&&editor->isVisible(),"FORM-EDGE inline dimension editor missing");editor->setText(QString::number(sketcher::dimension_display_value(d,sketch.plane)*factor,'g',15));QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(editor,&enter);flush();window.findChild<QAction*>("undoAction")->trigger();flush();window.findChild<QAction*>("redoAction")->trigger();flush();
    }
    const auto local=[&](QPointF pixel){const auto ray=view->ray_at(pixel);check(ray.has_value(),"FORM-EDGE ray missing");const auto p=sketch.intersect_ray(ray->first,ray->second);check(p.has_value(),"FORM-EDGE sketch plane missing");return *p;};const auto o=local({0,0}),u=local({100,0}),v=local({0,100});const double ux=(u[0]-o[0])/100,uy=(u[1]-o[1])/100,vx=(v[0]-o[0])/100,vy=(v[1]-o[1])/100,det=ux*vy-uy*vx;const auto screen=[&](std::array<double,2> p){return QPointF(((p[0]-o[0])*vy-(p[1]-o[1])*vx)/det,(ux*(p[1]-o[1])-uy*(p[0]-o[0]))/det);};const auto mouse=[&](QPointF p,QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons=Qt::NoButton){QMouseEvent e(type,p,QPointF(view->mapToGlobal(p.toPoint())),button,buttons,Qt::NoModifier);QApplication::sendEvent(view,&e);flush();};
    const auto center_id=sketch.arcs.back().center_point_id;std::optional<kernel::Vec3> center;for(const auto& p:view->mesh().original_references.points)if(p.reference.semantic_key=="point:"+center_id)center=p.position;check(center.has_value(),"FORM-EDGE center cannot be dragged");const auto c=sketch.intersect_ray(*center,sketch.normal());check(c.has_value(),"FORM-EDGE center frame missing");const auto from=screen(*c),to=screen({(*c)[0],(*c)[1]-.3});mouse(from,QEvent::MouseMove,Qt::NoButton);mouse(from,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);mouse(to,QEvent::MouseMove,Qt::NoButton,Qt::LeftButton);mouse(to,QEvent::MouseButtonRelease,Qt::LeftButton);
    window.findChild<QAction*>("finishSketchAction")->trigger();flush();for(auto* dialog:window.findChildren<QDialog*>())if(auto* properties=dynamic_cast<app::SketchPropertiesDialog*>(dialog);properties&&properties->isVisible())properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();window.findChild<QAction*>("saveDocumentAction")->trigger();flush();const auto loaded=document::PartDocument::load(path);const auto& result=loaded.sketches.front();verification::tangency::arc_equations(result);for(const auto& d:sketch.dimensions)if(d.kind==sketcher::DimensionKind::Radius)check(std::abs(std::ranges::find(result.dimensions,d.id,&sketcher::SketchDimension::id)->value-(d.value*1.02+(rectangle?(*c)[1]-result.find_point(center_id)->y:0.)))<1e-6,"FORM-EDGE GUI radius edit failed");check(std::abs(result.find_point(center_id)->y-(*c)[1])>.1,"FORM-EDGE GUI center drag failed");view->grabFramebuffer().save(QString::fromStdString((directory/"form-edge-dimensions.png").string()));std::cout<<"FORM-EDGE GUI: all four dimensions edited three times, Undo/Redo, center drag, native reopen and independent equations passed\n";
}

void verify_form_edge_preview_ui(QApplication& application,const std::filesystem::path& directory) {
    using namespace zima;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    auto part=document::PartDocument::load(qgetenv("ZIMA_FORM_EDGE_LIMIT_FIXTURE").toStdString());
    const auto id=part.history.front().id;const auto body=part.body_history.active_body_id();const auto path=directory/"form-edge-preview.prtz";part.save(path);
    app::AssemblyWorkspaceWindow window(QString::fromStdString(directory.string()));window.resize(1200,900);window.show();check(window.open_document_path(QString::fromStdString(path.string())),"FORM-EDGE preview cannot open");flush();check(activate_test_body(application,window,body),"FORM-EDGE preview Body cannot activate");flush();
    auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==id&&(*i)->data(0,Qt::UserRole+3)=="part-container"){row=*i;break;}check(row,"FORM-EDGE preview Feature missing");window.show_tree_item_properties(row);flush();
    app::PrimitivePropertiesDialog* dialog{};for(auto* widget:window.findChildren<QDialog*>())if(widget->objectName()=="featurePropertiesDialog"&&widget->isVisible())dialog=dynamic_cast<app::PrimitivePropertiesDialog*>(widget);check(dialog&&dialog->isVisible(),"FORM-EDGE preview Properties missing");auto* type=dialog->findChild<QComboBox*>("featureType");type->setCurrentIndex(static_cast<int>(document::FeatureType::Modeling));flush();
    auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());check(view,"FORM-EDGE preview View missing");
    const auto verify=[&]{const auto& wire=view->transient_edges();check(!wire.empty(),"FORM-EDGE GUI cyan wire is empty");bool corner{};for(const auto& edge:wire)for(const auto& p:edge.points){check(p.y<=1e-6&&p.z<=1e-6,"FORM-EDGE GUI wire crossed Origin plane");corner|=std::abs(p.y)<1e-6&&std::abs(p.z)<1e-6;}check(corner,"FORM-EDGE GUI wire lost zero-length contact");};
    verify();auto* result=dialog->findChild<QComboBox*>("featureResult");result->setCurrentIndex(2);dialog->findChild<QDoubleSpinBox*>("featureThickness")->setValue(.5);flush();auto* side=dialog->findChild<QComboBox*>("featureThinSide");for(int i=0;i<3;++i){side->setCurrentIndex(i);flush();verify();}view->grabFramebuffer().save(QString::fromStdString((directory/"form-edge-preview.png").string()));
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();flush();check(view->transient_edges().empty(),"FORM-EDGE Cancel retained cyan preview");window.findChild<QAction*>("saveDocumentAction")->trigger();flush();const auto loaded=document::PartDocument::load(path);check(loaded.history.front().feature.type==document::FeatureType::Sketch,"FORM-EDGE preview committed before OK");
    std::cout<<"FORM-EDGE GUI: tilted Surface and all Thin-side cyan previews, zero contact and Cancel persistence passed\n";
}

int verify_sketch_common_tangent_ui(QApplication& application,const std::filesystem::path& directory) {
    using namespace zima;
    try {
        const auto check=[](bool value,const char* message){if(!value)throw std::runtime_error(message);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        int count{};
        for(int method=0;method<4;++method)for(bool reverse:{false,true})for(double side:{-1.,1.})for(double branch:{-1.,1.}) {
            auto part=document::PartDocument::create_default();auto feature=document::PartDocument::create_sketch_container();
            auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=feature.id;
            auto first=sketch.add_circle(-12,-8,3);const auto second=sketch.add_circle(20,9,5);
            std::optional<document::HistoryContainer> source_feature;std::optional<sketcher::Sketch> source_sketch;
            auto radius=sketch.create_circle_radius_dimension(method==3?second:first);radius.locked=false;sketch.apply_dimension(radius);
            const double angle=std::atan2(17.,32.)+branch*std::acos((3-side*5)/std::hypot(32.,17.));
            std::array<double,2> a{-12+3*std::cos(angle),-8+3*std::sin(angle)},b{20+side*5*std::cos(angle),9+side*5*std::sin(angle)};
            if(method>=2)static_cast<void>(sketch.add_segment(a[0],a[1],b[0],b[1]));
            if(method==3){sketch.remove_geometry(first);source_feature=document::PartDocument::create_sketch_container();source_sketch=sketcher::Sketch::create_default();source_sketch->owner_container_id=source_feature->id;source_feature->feature.sketch_id=source_sketch->id;const auto circle=source_sketch->add_circle(-12,-8,3);auto ref=sketcher::Sketch::create_external_reference(sketcher::ExternalReferenceKind::Edge);ref.source_document_id=part.document_id;ref.source_owner_id=source_sketch->id;ref.source_semantic_key="circle:"+circle;for(int i=0;i<=64;++i){double angle=i*2*std::numbers::pi/64;ref.cached_points.push_back({-12+3*std::cos(angle),-8+3*std::sin(angle)});}sketch.add_external_reference(ref);first=ref.id;}
            part.history={feature};part.sketches={sketch};document::BodyHistoryGraph graph;const auto body=graph.create_body("Tangent interaction");if(source_feature){part.history.insert(part.history.begin(),*source_feature);part.sketches.insert(part.sketches.begin(),*source_sketch);graph.insert({document::PartHistoryKind::Feature,source_feature->id});}graph.insert({document::PartHistoryKind::Feature,feature.id});part.set_body_history(graph);part.resolve_constructions();
            const auto path=directory/("sketch-common-tangent-"+std::to_string(count)+".prtz");part.save(path);
            app::AssemblyWorkspaceWindow window(QString::fromStdString(directory.string()));window.resize(1200,900);window.show();
            check(window.open_document_path(QString::fromStdString(path.string())),"Common tangent fixture cannot open");flush();check(activate_test_body(application,window,body),"Common tangent Body cannot activate");flush();
            auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==sketch.id&&(*i)->data(0,Qt::UserRole+3)=="part-sketch"){row=*i;break;}
            check(row,"Common tangent Sketch missing");window.show_tree_item_properties(row);flush();window.findChild<QPushButton*>("sketchOpenButton")->click();flush();
            QEventLoop animation;QTimer::singleShot(950,&animation,&QEventLoop::quit);animation.exec();
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());check(view,"Common tangent View missing");
            // Make the 3 mm circle larger than the ordinary 9 px point hit
            // area. Otherwise a synthetic click on its rim legitimately
            // selects the centre point and does not exercise curve contact.
            view->fit_points({sketch.world_point(-20,-16),
                sketch.world_point(28,17)});flush();
            const auto local=[&](QPointF pixel){const auto ray=view->ray_at(pixel);check(ray.has_value(),"Common tangent ray missing");const auto q=sketch.intersect_ray(ray->first,ray->second);check(q.has_value(),"Common tangent plane missing");return *q;};
            const auto o=local({0,0}),u=local({100,0}),v=local({0,100});const double ux=(u[0]-o[0])/100,uy=(u[1]-o[1])/100,vx=(v[0]-o[0])/100,vy=(v[1]-o[1])/100,det=ux*vy-uy*vx;
            const auto screen=[&](std::array<double,2> p){return QPointF(((p[0]-o[0])*vy-(p[1]-o[1])*vx)/det,(ux*(p[1]-o[1])-uy*(p[0]-o[0]))/det);};
            const auto mouse=[&](QPointF p,QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons=Qt::NoButton){QMouseEvent e(type,p,QPointF(view->mapToGlobal(p.toPoint())),button,buttons,Qt::NoModifier);QApplication::sendEvent(view,&e);flush();};
            const auto click=[&](QPointF p){mouse(p,QEvent::MouseMove,Qt::NoButton);mouse(p,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);mouse(p,QEvent::MouseButtonRelease,Qt::LeftButton);};
            window.findChild<QAction*>(method>=2?"sketchTangentAction":method==1?"sketchSegmentAction":"sketchCommonTangentAction")->trigger();flush();
            if(method<2){click(screen(reverse?b:a));click(screen(reverse?a:b));}
            else for(int support=0;support<2;++support){
                std::optional<QPointF> line_pixel,circle_pixel;
                for(double fraction:{.2,.3,.4,.6,.7,.8}){const auto pixel=screen({a[0]+fraction*(b[0]-a[0]),a[1]+fraction*(b[1]-a[1])});const auto offered=view->selection_candidates_at(pixel);if(!offered.empty()&&offered.front().semantic_key=="segment:"+sketch.segments.front().id){line_pixel=pixel;break;}}
                const bool external=method==3&&support==0;const std::array center=support==0?std::array{-12.,-8.}:std::array{20.,9.};const double circle_radius=support==0?3.:5.;const std::string key=external?"external_edge:"+first:"circle:"+(support==0?first:second);
                for(int quadrant=0;quadrant<8;++quadrant){double angle=(quadrant+.3)*std::numbers::pi/4;const auto pixel=screen({center[0]+circle_radius*std::cos(angle),center[1]+circle_radius*std::sin(angle)});const auto offered=view->selection_candidates_at(pixel);if(!offered.empty()&&offered.front().semantic_key==key){circle_pixel=pixel;break;}}
                check(line_pixel&&circle_pixel,"Explicit T fixture has no unobstructed offered geometry");
                if(reverse){click(*circle_pixel);click(*line_pixel);}else{click(*line_pixel);click(*circle_pixel);}
            }
            QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);QApplication::sendEvent(&window,&escape);flush();
            const auto lines=[&]{std::set<std::string> ids;for(const auto& edge:view->mesh().edges)if(edge.reference.owner_id==sketch.id&&edge.reference.semantic_key.starts_with("segment:"))ids.insert(edge.reference.semantic_key);return ids.size();};
            check(lines()==1,"Common tangent or C+T Segment clicks failed to create one line");
            const auto tangents=[&]{return std::ranges::count_if(view->mesh().constraint_markers,[](const auto& marker){return marker.label=="T";});};
            check(tangents()==2,"GUI did not create both persistent T markers");
            window.findChild<QAction*>("undoAction")->trigger();flush();check(method>=2?tangents()==1:lines()==0,"Common tangent GUI Undo failed");window.findChild<QAction*>("redoAction")->trigger();flush();check(lines()==1&&tangents()==2,"Common tangent GUI Redo failed");
            viewer::ViewerCandidate dimension;dimension.kind=viewer::CandidateKind::Dimension;dimension.owner_id=sketch.id;dimension.semantic_key="dimension:"+radius.id;
            for(std::size_t i=0;i<view->mesh().dimensions.size();++i)if(view->mesh().dimensions[i].reference.semantic_key==dimension.semantic_key)dimension.geometry_index=i;
            window.edit_dimension_inline(dimension);flush();auto* editor=view->findChild<QLineEdit*>("inlineDimensionValueEdit");check(editor&&editor->isVisible(),"Common tangent radius inline editor missing");editor->setText(QString::number(radius.value+.2));QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(editor,&enter);flush();
            window.findChild<QAction*>("finishSketchAction")->trigger();flush();for(auto* dialog:window.findChildren<QDialog*>())if(auto* properties=dynamic_cast<app::SketchPropertiesDialog*>(dialog);properties&&properties->isVisible())properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();window.findChild<QAction*>("saveDocumentAction")->trigger();flush();
            const auto loaded=document::PartDocument::load(path);const auto& result=*std::ranges::find(loaded.sketches,sketch.id,&sketcher::Sketch::id);check(result.segments.size()==1,"Common tangent native reopen lost line");check(std::abs(result.circles.front().radius-(radius.value+.2))<1e-6,"Common tangent GUI radius edit failed");
            const auto& line=result.segments.front();const auto* p=result.find_point(line.first_point_id);const auto* q=result.find_point(line.second_point_id);const double length=std::hypot(q->x-p->x,q->y-p->y);
            for(const auto& circle:result.circles){const auto* center=result.find_point(circle.center_point_id);check(std::abs(std::abs((center->x-p->x)*(q->y-p->y)-(center->y-p->y)*(q->x-p->x))/length-circle.radius)<1e-5,"GUI-created line is not tangent to both circles after edit");}
            if(method==3){check(result.external_references==sketch.external_references,"GUI Tangent changed its read-only source");check(std::abs(std::abs((-12-p->x)*(q->y-p->y)-(-8-p->y)*(q->x-p->x))/length-3)<1e-5,"GUI external-circle T equation failed");check(loaded.sketches.front().circles.front().radius==3,"GUI Tangent drove the source circle");}
            check(std::ranges::count_if(result.constraints,[](const auto& c){return c.kind==sketcher::ConstraintKind::Tangent;})==2&&std::ranges::count_if(result.constraints,[](const auto& c){return c.kind==sketcher::ConstraintKind::PointOnCircle;})==2,"GUI-created line did not persist both C+T pairs");
            if(count==0)view->grabFramebuffer().save(QString::fromStdString((directory/"sketch-common-tangent.png").string()));
            ++count;
        }
        std::cout<<count<<" common tangent and Segment C+T GUI branches/orders, Undo/Redo, R edit and native reopen passed\n";verify_form_edge_dimension_ui(application,directory);verify_form_edge_preview_ui(application,directory);return 0;
    }catch(const std::exception& error){std::cerr<<"Sketch common tangent GUI: "<<error.what()<<'\n';return 1;}
}
