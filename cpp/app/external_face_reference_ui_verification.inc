static int verify_plane_and_generator_reference_ui(QApplication& application,const std::filesystem::path& directory) {
    using namespace zima;
    const auto check=[](bool value,const char* error){if(!value)throw std::runtime_error(error);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    try {
        for(bool thin:{false,true})for(unsigned mode=0;mode<4;++mode) {
            auto part=document::PartDocument::create_default();auto profile=sketcher::Sketch::create_default();
            if(mode==3) {
                static_cast<void>(profile.add_arc(0,0,5,0,0,5));
                static_cast<void>(profile.add_segment(0,5,0,0));static_cast<void>(profile.add_segment(0,0,5,0));
            } else if(mode)static_cast<void>(profile.add_circle(0,0,5));else static_cast<void>(profile.add_rectangle(0,0,30,20));
            auto feature=document::PartDocument::create_feature_container(profile.id);profile.owner_container_id=feature.id;
            feature.feature.sides[0].length=10;feature.feature.result_type=thin?document::ProfileResultType::Thin:document::ProfileResultType::Solid;
            feature.feature.thin_thickness=1;
            auto target=sketcher::Sketch::create_default();auto owner=document::PartDocument::create_sketch_container();
            target.owner_container_id=owner.id;owner.feature.sketch_id=target.id;target.plane=sketcher::SketchPlane::XZ;target.plane_auto=false;
            if(mode==3){target.plane=sketcher::SketchPlane::XY;target.plane_offset=25;target.refresh_default_frame();}
            part.history={feature,owner};part.sketches={profile,target};document::BodyHistoryGraph graph;
            const auto body=graph.create_body("Plane and generator sources");graph.insert({document::PartHistoryKind::Feature,feature.id});
            graph.insert({document::PartHistoryKind::Feature,owner.id});part.set_body_history(graph);part.resolve_constructions();
            kernel::OcctKernel engine;const auto geometry=engine.evaluate_history(part.kernel_operations());
            const auto file=directory/("plane-generator-"+std::to_string(thin)+"-"+std::to_string(mode)+".prtz");part.save(file,geometry);
            const auto baseline=document::PartDocument::load(file);
            app::AssemblyWorkspaceWindow window(QString::fromStdString(document::path_to_utf8(directory)));window.resize(1100,850);window.show();
            check(window.open_document_path(QString::fromStdString(document::path_to_utf8(file))),"Cannot open plane/generator fixture");flush();
            check(activate_test_body(application,window,body),"Cannot activate plane/generator Body");
            auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row=nullptr;
            for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==target.id&&(*i)->data(0,Qt::UserRole+3).toString()=="part-sketch"){row=*i;break;}
            check(row,"Plane/generator Sketch row is missing");window.show_tree_item_properties(row);flush();
            if(auto* open=window.findChild<QPushButton*>("sketchOpenButton"))open->click();flush();
            check(window.findChild<QAction*>("finishSketchAction")->isEnabled(),"Cannot edit plane/generator Sketch");
            QEventLoop settle;QTimer::singleShot(950,&settle,&QEventLoop::quit);settle.exec();
            auto* action=window.findChild<QAction*>(mode==2?"sketchExternalProfileAction":"sketchExternalReferenceAction");
            check(action&&action->isEnabled(),"Plane/generator reference command is unavailable");action->trigger();flush();
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());check(view,"Plane/generator View is missing");
            view->set_view_direction({1,-2,3},0);
            QEventLoop orbit;QTimer::singleShot(950,&orbit,&QEventLoop::quit);orbit.exec();view->fit_all();flush();
            const auto wanted=[&](const auto& c){
                if(c.owner_id!=feature.id)return false;
                if(mode==3)return c.kind==viewer::CandidateKind::Face&&c.geometry==viewer::CandidateGeometry::Display&&
                    c.geometry_index<view->mesh().triangle_references.size()&&view->mesh().triangle_references[c.geometry_index].surface&&
                    view->mesh().triangle_references[c.geometry_index].surface->kind==kernel::SurfaceGeometry::Kind::Cylinder;
                if(mode)return c.kind==viewer::CandidateKind::Edge&&sketcher::is_face_curve_key(c.semantic_key);
                return c.kind==viewer::CandidateKind::Face&&c.geometry==viewer::CandidateGeometry::Display&&
                    c.geometry_index<view->mesh().triangle_references.size()&&view->mesh().triangle_references[c.geometry_index].surface&&
                    view->mesh().triangle_references[c.geometry_index].surface->kind==kernel::SurfaceGeometry::Kind::Plane&&
                    std::abs(kernel::dimension_dot(view->mesh().triangle_references[c.geometry_index].surface->axis,part.sketches.back().normal()))<1e-8;
            };
            std::optional<QPointF> pixel;
            for(int y=15;y<view->height()-15&&!pixel;y+=3)for(int x=15;x<view->width()-15&&!pixel;x+=3)
                if(std::ranges::any_of(view->selection_candidates_at({double(x),double(y)}),wanted))pixel=QPointF(x,y);
            if(!pixel) {
                std::cerr<<"Missing plane/generator: thin="<<thin<<" mode="<<mode<<" display faces="<<view->mesh().triangle_references.size()
                    <<" original faces="<<view->mesh().original_references.triangle_references.size()<<std::endl;
                for(const auto& face:view->mesh().triangle_references) {
                    std::cerr<<"Display owner="<<face.owner_id<<" expected="<<feature.id<<" key="<<face.semantic_key<<" surface="<<bool(face.surface)<<std::endl;
                    if(face.surface)std::cerr<<"Source surface="<<int(face.surface->kind)<<" axis="<<face.surface->axis.x<<","<<face.surface->axis.y<<","<<face.surface->axis.z<<std::endl;
                }
                window.grab().save(QString::fromStdString(document::path_to_utf8(directory/"plane-generator-missing.png")));
            }
            check(pixel.has_value(),"A planar face or finite generator is absent from the real hover picker");
            const auto mouse=[&](QEvent::Type type,Qt::MouseButton button){QMouseEvent event(type,*pixel,QPointF(view->mapToGlobal(pixel->toPoint())),button,
                type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();};
            mouse(QEvent::MouseMove,Qt::NoButton);
            for(unsigned cycle=0;cycle<64;++cycle){const auto c=view->offered_candidate();if(c&&wanted(*c))break;mouse(QEvent::MouseButtonPress,Qt::RightButton);mouse(QEvent::MouseButtonRelease,Qt::RightButton);}
            const auto offered=view->offered_candidate();check(offered&&wanted(*offered),"Candidate cycling did not retain the plane/generator");
            mouse(QEvent::MouseButtonPress,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,Qt::LeftButton);
            // The owned Sketch is a transient Properties draft until both
            // editing levels are confirmed, just as in the ordinary user flow.
            window.findChild<QAction*>("finishSketchAction")->trigger();flush();
            for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible())if(auto* buttons=dialog->findChild<QDialogButtonBox*>())
                if(auto* ok=buttons->button(QDialogButtonBox::Ok);ok&&ok->isEnabled())ok->click();
            flush();
            const auto snapshot=[&]{window.findChild<QAction*>("saveDocumentAction")->trigger();flush();return document::PartDocument::load(file);};
            const auto saved=snapshot();const auto& result=*std::ranges::find(saved.sketches,target.id,&sketcher::Sketch::id);
            check(result.external_references.size()==((mode==1||mode==2)?4u:1u),
                "Reference insertion did not create the expected support, endpoints and midpoint");
            const auto& reference=result.external_references.front();
            check(!reference.broken&&reference.kind==sketcher::ExternalReferenceKind::Face&&reference.infinite==(mode==0),"Plane/generator support kind or finite extent is wrong");
            check(result.segments.size()==(mode==2?1u:0u)&&result.bsplines.empty()&&result.circles.empty(),"Reference entry created extraneous profile geometry");
            if(mode==3) {
                const auto circle=sketcher::external_reference_circle(reference);
                check(circle&&std::hypot((*circle)[0],(*circle)[1])<1e-8&&std::abs((*circle)[2]-5)<1e-8&&reference.exact_spline,
                    "Partial cylindrical face did not provide its complete exact circular support");
                check(reference.cached_paths.size()==1&&reference.cached_paths.front().front()==reference.cached_paths.front().back(),"Cylindrical support retained a trimmed arc");
            } else if(mode) {
                check(reference.cached_paths.size()==1&&reference.cached_paths.front().size()==2,
                    "Generator entry projected an entire face");
                check(std::ranges::count_if(result.external_references,[](const auto& value) {
                    return sketcher::is_external_endpoint_kind(value.kind);
                })==2,"Finite face outline did not publish both usable endpoints");
                const auto mesh=result.viewer_mesh();
                for(const auto& endpoint:result.external_references)
                    if(sketcher::is_external_endpoint_kind(endpoint.kind))
                        check(std::ranges::any_of(mesh.points,[&](const auto& point) {
                            return point.reference.semantic_key=="external_point:"+endpoint.id;
                        }),"Finite face-outline endpoint has no pickable cross marker");
            }
            else check(reference.cached_paths.empty()&&reference.cached_points.size()==2,"Planar face did not become an infinite dashed support");
            if(mode==0) {
                // Real face entry above verifies source identity/persistence. Exercise
                // its infinite-edge renderer independently of unrelated model strokes.
                viewer::MeshView probe;probe.resize(640,480);probe.show();flush();
                kernel::ViewerMesh support;const auto reference_mesh=result.viewer_mesh();
                const auto found=std::ranges::find_if(reference_mesh.edges,[&](const auto& edge){return edge.reference.semantic_key=="external_face:"+reference.id;});
                check(found!=reference_mesh.edges.end(),"Planar reference has no View edge");auto edge=*found;
                check(edge.infinite,"Planar reference lost its infinite renderer flag");
                edge.points={{0,0,0},{1,0,0}};support.edges={edge};probe.set_mesh(support);
                const auto count_support=[&](const QColor& desired=QColor(145,105,72)) {
                    flush();const auto image=probe.grabFramebuffer().convertToFormat(QImage::Format_RGB32);
                    unsigned count{};for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x) {
                        const QColor color(image.pixel(x,y));
                        if(std::abs(color.red()-desired.red())<8&&std::abs(color.green()-desired.green())<8&&std::abs(color.blue()-desired.blue())<8)++count;
                    }return count;
                };
                for(float scale:{1.F,.01F,.001F})for(float pan:{-100000.F,100000.F}) {
                    probe.set_camera_state({1,0,0,0,scale,pan,0,scale});
                    check(count_support()>100,"Infinite planar support disappeared from real View after zoom/pan");
                }
                support.edges.front().infinite=false;probe.set_mesh(support);
                probe.set_camera_state({1,0,0,0,1,100000,0,1});
                check(count_support()==0,"Viewport extension leaked into a bounded reference");
                probe.set_geometry_editing_presentation(true);
                for(bool circle:{false,true}) {
                    auto native=edge;native.reference={"native-sketch",circle?"circle:front":"segment:front",{}};
                    native.infinite=false;native.construction=false;native.color="#4DD811";
                    native.points={{-100,0,0},{100,0,0}};
                    if(circle) {
                        native.points.clear();for(unsigned i=0;i<=128;++i) {
                            const double angle=2*std::numbers::pi*i/128;
                            native.points.push_back({12*std::cos(angle),12*std::sin(angle),0});
                        }
                    }
                    auto background=edge;background.infinite=false;background.points=native.points;
                    support.points.clear();support.edges={native,background};probe.set_mesh(support);
                    probe.set_camera_state({1,0,0,0,10,0,0,10});
                    check(count_support()==0&&count_support(QColor("#4DD811"))>100,
                        "A read-only reference stroke covered authored Sketch geometry");
                    if(!circle) {
                        support.points.push_back({{0,0,0},{"reference-sketch","external_point:test",{}},{},true});
                        probe.set_mesh(support);probe.set_camera_state({1,0,0,0,10,0,0,10});flush();
                        const auto image=probe.grabFramebuffer();const QColor center(image.pixel(image.width()/2,image.height()/2));
                        check(center.green()>150&&center.red()<120,"An external point marker covered the native line at their crossing");
                    }
                    probe.grabFramebuffer().save(QString::fromStdString(document::path_to_utf8(directory/(circle?"reference-circle-foreground.png":"reference-line-foreground.png"))));
                }
                std::cout<<"Infinite planar support framebuffer: six zoom/pan states, bounded-edge control and line/circle foreground passed"<<std::endl;
            }
            check(saved.history==baseline.history&&saved.sketches.front().serialized()==baseline.sketches.front().serialized(),"Reference entry changed its source definition");
            window.findChild<QAction*>("undoAction")->trigger();flush();const auto undone=snapshot();
            check(std::ranges::find(undone.sketches,target.id,&sketcher::Sketch::id)->external_references.empty(),"Plane/generator reference Undo failed");
            window.findChild<QAction*>("redoAction")->trigger();flush();const auto redone=snapshot();
            check(std::ranges::find(redone.sketches,target.id,&sketcher::Sketch::id)->serialized()==result.serialized(),"Plane/generator reference Redo/reopen changed its identity");
            window.grab().save(QString::fromStdString(document::path_to_utf8(directory/("plane-generator-"+std::to_string(thin)+"-"+std::to_string(mode)+".png"))));
            std::cout<<"Plane/generator real mouse, native geometry, immutable source and Undo/Redo passed: thin="<<thin<<" mode="<<mode<<std::endl;
        }
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<std::endl;return 1;}
}

int verify_external_face_reference_ui(QApplication& application,const std::filesystem::path& directory) {
    using namespace zima;
    try {
        const auto check=[](bool yes,const char* message){if(!yes)throw std::runtime_error(message);};
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PLANE_GENERATOR_REFERENCE"))return verify_plane_and_generator_reference_ui(application,directory);
        const auto user=qEnvironmentVariable("ZIMA_VERIFY_EXTERNAL_FACE_SOURCE");
        for(bool thin:{false,true})for(bool end_cap:{false,true}) {
            document::PartDocument part;std::vector<kernel::BodyResult> calculated;
            std::string source_id,sketch_id,body_id,curve_id;
            if(!user.isEmpty()) {
                if(thin)break;
                part=document::PartDocument::load(std::filesystem::u8path(user.toStdString()),&calculated);
                check(part.history.size()>=2,"Reference fixture needs preceding source history");
                source_id=part.history.front().id;body_id=part.body_owner_for_object(source_id)->scope.id;
                sketch_id=part.history.back().feature.sketch_id;
                const auto& source=*std::ranges::find(part.sketches,part.history.front().feature.sketch_id,&sketcher::Sketch::id);
                curve_id=source.arcs.empty()?source.segments.front().id:source.arcs.front().id;
                const auto& target=*std::ranges::find(part.sketches,sketch_id,&sketcher::Sketch::id);
                for(const auto& reference:target.external_references)if(reference.source_owner_id==source_id)
                    for(const auto& arc:source.arcs)if(reference.source_semantic_key.find(arc.id)!=std::string::npos)
                        curve_id=arc.id;
            } else {
                part=document::PartDocument::create_default();auto source=sketcher::Sketch::create_default();
                static_cast<void>(source.add_rectangle(0,0,30,20));
                auto feature=document::PartDocument::create_feature_container(source.id);source.owner_container_id=feature.id;
                feature.feature.type=document::FeatureType::Modeling;feature.feature.sides[0].length=10;
                feature.feature.result_type=thin?document::ProfileResultType::Thin:document::ProfileResultType::Solid;
                feature.feature.thin_thickness=2;source_id=feature.id;curve_id=source.segments.front().id;
                auto target=sketcher::Sketch::create_default();auto owner=document::PartDocument::create_sketch_container();
                target.owner_container_id=owner.id;target.plane=sketcher::SketchPlane::XZ;target.plane_auto=false;sketch_id=target.id;
                static_cast<void>(target.add_circle(10,5,3));part.history={feature,owner};part.sketches={source,target};
                document::BodyHistoryGraph graph;body_id=graph.create_body("External face verification");
                graph.insert({document::PartHistoryKind::Feature,feature.id});graph.insert({document::PartHistoryKind::Feature,owner.id});
                part.set_body_history(graph);part.resolve_constructions();kernel::OcctKernel kernel;calculated=kernel.evaluate_history(part.kernel_operations());
            }
            const std::string fixture_name=std::string(thin?"thin-":"solid-")+(end_cap?"end-cap":"start-cap");
            const auto file=directory/(fixture_name+"-reference.prtz");part.save(file,calculated);
            app::AssemblyWorkspaceWindow window(QString::fromStdString(document::path_to_utf8(directory)));window.resize(1100,850);window.show();
            const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
            check(window.open_document_path(QString::fromStdString(document::path_to_utf8(file))),"Cannot open cap reference fixture");flush();
            check(activate_test_body(application,window,body_id),"Cannot activate cap reference Body");
            auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
            for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==sketch_id&&(*i)->data(0,Qt::UserRole+3).toString()=="part-sketch"){row=*i;break;}
            check(row,"Cap reference Sketch row unavailable");window.show_tree_item_properties(row);flush();
            auto* open=window.findChild<QPushButton*>("sketchOpenButton");
            if(!open)open=window.findChild<QPushButton*>("featureSketchButton");
            if(!open)open=window.findChild<QPushButton*>("primitiveOwnSketchButton");
            if(open){open->click();flush();}
            check(window.findChild<QAction*>("finishSketchAction")->isEnabled(),"Cannot enter cap reference Sketch");
            QEventLoop settle;QTimer::singleShot(950,&settle,&QEventLoop::quit);settle.exec();
            auto* action=window.findChild<QAction*>("sketchExternalReferenceAction");check(action&&action->isEnabled(),"External reference command unavailable");action->trigger();flush();
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());check(view,"Cap reference View unavailable");
            // Look at the requested cap and its first (y=0) rim. Ordinary
            // Reference offers current visible edges; the opposite cap may be
            // occluded. Planar faces can additionally supply their straight
            // infinite support, never a curved whole-face outline.
            view->set_view_direction({1,2,end_cap?-3.:3.},0);
            QEventLoop orbit;QTimer::singleShot(950,&orbit,&QEventLoop::quit);orbit.exec();
            view->fit_all();flush();
            std::optional<QPointF> hit;
            std::map<std::string,unsigned> offered;
            const auto is_cap=[&](const auto& candidate){
                const auto source=app::sketch_external_reference_source_candidate(candidate);
                return candidate.kind==viewer::CandidateKind::Edge&&source.owner_id==source_id&&
                    source.semantic_key.starts_with(end_cap?"end:":"start:")&&
                    source.semantic_key.find(curve_id)!=std::string::npos;};
            for(int y=15;y<view->height()-15&&!hit;y+=3)for(int x=15;x<view->width()-15&&!hit;x+=3) {
                const auto candidates=view->selection_candidates_at(QPointF(x,y));
                check(std::ranges::all_of(candidates,[&](const auto& candidate){return candidate.kind!=viewer::CandidateKind::Face||
                    app::sketch_external_reference_has_stable_geometry(candidate,false,false,&view->mesh());}),"Ordinary Reference offered an uncertified curved face");
                if(candidates.empty())continue;
                for(const auto& candidate:candidates)if(candidate.owner_id==source_id)++offered[std::to_string(int(candidate.kind))+":"+candidate.semantic_key.substr(0,60)];
                if(std::ranges::any_of(candidates,is_cap))hit=QPointF(x,y);
            }
            if(!hit) {
                std::cerr<<"Reference triangles="<<view->mesh().original_references.triangle_references.size()<<" display="<<view->mesh().triangle_references.size()<<" source="<<source_id<<std::endl;
                for(const auto& [key,count]:offered)std::cerr<<key<<" "<<count<<std::endl;
                window.grab().save(QString::fromStdString(document::path_to_utf8(directory/"cap-failed.png")));
            }
            check(hit.has_value(),"Original source rim has no selectable individual edge");
            const auto mouse=[&](QEvent::Type type,Qt::MouseButton button){QMouseEvent event(type,*hit,QPointF(view->mapToGlobal(hit->toPoint())),button,
                type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();};
            mouse(QEvent::MouseMove,Qt::NoButton);
            for(unsigned cycle=0;cycle<32;++cycle){const auto offered=view->offered_candidate();if(offered&&is_cap(*offered))break;
                mouse(QEvent::MouseButtonPress,Qt::RightButton);mouse(QEvent::MouseButtonRelease,Qt::RightButton);}
            const auto cap=view->offered_candidate();check(cap&&is_cap(*cap),"Right-click cannot offer the individual original rim edge");
            check(cap->geometry==viewer::CandidateGeometry::Display&&view->candidate_edge(*cap).has_value(),
                "Ordinary Reference did not select the current visible rim fragment");
            mouse(QEvent::MouseButtonPress,Qt::LeftButton);mouse(QEvent::MouseButtonRelease,Qt::LeftButton);
            const auto original_settings=app::ApplicationSettings::load(QString::fromStdString(document::path_to_utf8(directory)));
            QTemporaryDir languages;
            const auto prompt=QString::fromUtf8("Reference: vyberte hranu, obrysovou křivku, vrchol, osu nebo rovinu. Pravým tlačítkem lze přepínat kandidáty.");
            for(const auto* language:{"cs","en","de","fr","ru"}) {
                QSettings config(languages.filePath("config.ini"),QSettings::IniFormat);config.setValue("Application/Language",language);
                config.setValue("Paths/Localization",original_settings.resolved_paths.value("Localization"));config.sync();
                auto settings=app::ApplicationSettings::load(languages.path());app::apply_application_translations(application,settings);
                // Main-window actions are created in the selected language;
                // changing the translator alone does not rebuild existing actions.
                {
                    app::AssemblyWorkspaceWindow localized(languages.path());
                    const auto* translated=localized.findChild<QAction*>("sketchExternalReferenceAction");
                    check(translated&&translated->text()==settings.qt_translations.value("Reference"),"Reference command name did not follow the selected language");
                }
                for(const auto* theme:{"light","dark"}) {
                    settings.theme=theme;app::apply_application_appearance(application,settings);
                    action->trigger();flush();action->trigger();flush();
                    const auto* status=window.findChild<QLabel*>("workspaceState");
                    check(status&&!settings.qt_translations.value(prompt).isEmpty()&&status->text()==settings.qt_translations.value(prompt),"Individual reference guidance did not follow language/theme");
                }
            }
            app::apply_application_translations(application,original_settings);app::apply_application_appearance(application,original_settings);
            const auto entered_points=view->mesh().points;
            {
                // Factory fixtures also enter through the owning Properties
                // dialog; Save alone must not commit that pending draft.
                window.findChild<QAction*>("finishSketchAction")->trigger();flush();
                for(auto* dialog:window.findChildren<QDialog*>())if(dialog->isVisible())if(auto* buttons=dialog->findChild<QDialogButtonBox*>())
                    if(auto* ok=buttons->button(QDialogButtonBox::Ok);ok&&ok->isEnabled())ok->click();
                flush();
            }
            const auto snapshot=[&]{window.findChild<QAction*>("saveDocumentAction")->trigger();flush();return document::PartDocument::load(file);};
            const auto saved=snapshot();const auto& sketch=*std::ranges::find(saved.sketches,sketch_id,&sketcher::Sketch::id);
            const auto& original=*std::ranges::find(part.sketches,sketch_id,&sketcher::Sketch::id);
            check(sketch.external_references.size()==original.external_references.size()+4,
                "Mouse selection did not insert one edge, its two endpoints and midpoint");
            const auto ref_it=std::ranges::find_if(sketch.external_references,
                [&](const auto& reference) {
                    return reference.kind==sketcher::ExternalReferenceKind::Edge&&
                        std::ranges::find(original.external_references,reference.id,
                            &sketcher::SketchExternalReference::id)==
                            original.external_references.end();
                });
            check(ref_it!=sketch.external_references.end(),
                "Individual edge reference record is missing");
            const auto& ref=*ref_it;check(!ref.infinite&&!ref.broken,
                "Individual edge selection did not retain finite original support");
            if(user.isEmpty()) {
                check(!ref.body_edge,"Visible rim selection changed ordinary authored-support semantics");
                const auto first=sketcher::external_edge_point_position(ref,sketcher::ExternalReferenceKind::EdgeStart);
                const auto last=sketcher::external_edge_point_position(ref,sketcher::ExternalReferenceKind::EdgeEnd);
                const double inset=thin&&ref.source_semantic_key.find("thin:inside:")!=std::string::npos?2.:0.;
                check(first&&last&&std::abs(std::min((*first)[0],(*last)[0])-inset)<1e-8&&
                    std::abs(std::max((*first)[0],(*last)[0])-(30-inset))<1e-8&&
                    std::abs(std::abs((*first)[1])-(end_cap?10.:0.))<1e-8&&
                    std::abs((*first)[1]-(*last)[1])<1e-8,
                    "Visible rim reference did not retain the exact authored cap segment and thickness offset");
            }
            check(ref.cached_paths.empty()||ref.cached_paths.size()==1,"Individual edge selection projected multiple face contours");
            check(std::equal(original.external_references.begin(),original.external_references.end(),sketch.external_references.begin()),
                "Adding an edge rewrote a stored face reference");
            const auto source=app::sketch_external_reference_source_candidate(*cap);
            check(ref.source_owner_id==source.owner_id&&ref.source_semantic_key==source.semantic_key,"Edge acceptance changed the exact offered source identity");
            const auto endpoints=std::ranges::count_if(sketch.external_references,
                [&](const auto& reference) {
                    return sketcher::is_external_endpoint_kind(reference.kind)&&
                        reference.source_owner_id==source.owner_id&&
                        reference.source_semantic_key==source.semantic_key;
                });
            check(endpoints==2,
                "Individual edge does not expose both source endpoints as point references");
            for(const auto& reference:sketch.external_references)
                if(sketcher::is_external_endpoint_kind(reference.kind)&&
                   reference.source_owner_id==source.owner_id&&
                   reference.source_semantic_key==source.semantic_key)
                    check(std::ranges::any_of(entered_points,[&](const auto& point) {
                        return point.reference.owner_id==sketch_id&&
                            point.reference.semantic_key=="external_point:"+reference.id;
                    }),"External edge endpoint is not published to View picking");
            check(saved.history==part.history,"Adding an edge reference changed feature parameters");
            window.findChild<QAction*>("undoAction")->trigger();flush();auto undone=snapshot();
            check(std::ranges::find(undone.sketches,sketch_id,&sketcher::Sketch::id)->external_references==original.external_references,"Edge reference Undo failed");
            window.findChild<QAction*>("redoAction")->trigger();flush();auto redone=snapshot();
            check(std::ranges::find(redone.sketches,sketch_id,&sketcher::Sketch::id)->external_references==sketch.external_references,"Edge reference Redo/reopen changed its identity");
            window.grab().save(QString::fromStdString(document::path_to_utf8(directory/(fixture_name+".png"))));
            std::cout<<"Verified "<<fixture_name<<" source="<<source_id<<" cap="<<cap->semantic_key<<'\n';
        }
        std::cout<<"Individual source edge mouse selection, stored face preservation, Undo/Redo and native reopen passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<std::endl;return 1;}
}
