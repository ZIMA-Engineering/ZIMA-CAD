#include "mesh_surface_ui_verification.inc"
static void verify_twist_centroid_endpoints(QApplication& application,AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    auto part=document::PartDocument::create_default();auto sketch=sketcher::Sketch::create_default();
    static_cast<void>(sketch.add_rectangle(0,0,4,2));static_cast<void>(sketch.add_rectangle(10,0,14,2));
    auto feature=document::PartDocument::create_feature_container(sketch.id);sketch.owner_container_id=feature.id;
    feature.feature.sides[0].operation=document::FeatureSideOperation::Twist;
    feature.feature.sides[0].length=100;feature.feature.sides[0].angle_degrees=90;
    feature.feature.individual_centroid_centerlines=true;
    part.history={feature};part.sketches={sketch};document::BodyHistoryGraph graph;
    const auto body=graph.create_body("Twist axes");graph.insert({document::PartHistoryKind::Feature,feature.id});part.set_body_history(graph);part.resolve_constructions();
    const auto calculated=kernel::OcctKernel{}.evaluate_history(part.kernel_operations());
    check(calculated.back().calculation_errors.empty(),"Twist GUI fixture did not calculate");
    std::vector<kernel::ViewerPoint> endpoints;
    std::set<std::string> paths;
    for(const auto& edge:calculated.back().mesh.original_references.edges)
        if(edge.reference.semantic_key.starts_with("centerline:from:centroid:region:")&&edge.exact_spline)paths.insert(edge.reference.semantic_key);
    check(paths.size()==2,"Twist did not publish two curved individual centroid paths");
    for(const auto& point:calculated.back().mesh.original_references.points)
        if(point.reference.semantic_key.starts_with("profile:path-point:")&&std::ranges::any_of(paths,[&](const auto& key){return point.reference.semantic_key.ends_with(key);}))endpoints.push_back(point);
    check(endpoints.size()==4,"Twist needs both endpoints of both centroid paths");
    const auto path=directory/"twist-centroid-endpoints.prtz";part.save(path,calculated);
    window.resize(1366,850);window.show();flush();
    for(int reopen=0;reopen<2;++reopen) {
        check(window.open_document_path(QString::fromStdString(path.string())),"Twist axes document cannot reopen");flush();
        check(window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",body}}}}.dump())).ok,"Twist axes Body activation failed");flush();
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));check(view,"Twist View missing");
        window.findChild<QAction*>("showAxesAction")->setChecked(true);
        view->set_view_direction({1,1,.2});{QEventLoop wait;QTimer::singleShot(950,&wait,&QEventLoop::quit);wait.exec();}flush();
        view->fit_points({{-10,-10,-10},{25,15,110}});flush();
        const auto revision=window.execute_console_command("documents").data;
        for(const auto& endpoint:endpoints) {
            auto* action=window.findChild<QAction*>("featureShortcut0Action");check(action&&action->isEnabled(),"Point reference command missing");action->trigger();flush();
            auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));check(dialog,"Point Properties missing");
            const auto a=view->ray_at({0,0})->first,b=view->ray_at({100,0})->first,c=view->ray_at({0,100})->first;
            const auto u=kernel::dimension_scale(kernel::dimension_sub(b,a),.01),v=kernel::dimension_scale(kernel::dimension_sub(c,a),.01),d=kernel::dimension_sub(endpoint.position,a);
            const auto dot=[](auto p,auto q){return kernel::dimension_dot(p,q);};
            const double uu=dot(u,u),vv=dot(v,v),uv=dot(u,v),det=uu*vv-uv*uv;
            const QPointF at((dot(d,u)*vv-dot(d,v)*uv)/det,(dot(d,v)*uu-dot(d,u)*uv)/det);
            const auto click=[&](Qt::MouseButton button) {
                for(auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                    QMouseEvent event(type,at,QPointF(view->mapToGlobal(at.toPoint())),type==QEvent::MouseMove?Qt::NoButton:button,
                        type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();
                }
            };
            const auto candidates=view->selection_candidates_at(at);
            const auto selected=std::ranges::find_if(candidates,[&](const auto& candidate){return candidate.owner_id==endpoint.reference.owner_id&&candidate.semantic_key==endpoint.reference.semantic_key;});
            check(selected!=candidates.end(),"Twisted centroid endpoint cannot be picked in the Point command");
            for(auto i=candidates.begin();i!=selected;++i)click(Qt::RightButton);click(Qt::LeftButton);
            const auto pending=dialog->pending_value();
            check(std::ranges::any_of(pending.placement.references,[&](const auto& ref){return ref.semantic_key==endpoint.reference.semantic_key&&ref.owner_id==endpoint.reference.owner_id;}),"Point command did not retain the clicked Twist endpoint identity");
            check(std::hypot(pending.placement.x-endpoint.position.x,pending.placement.y-endpoint.position.y,pending.placement.z-endpoint.position.z)<1e-7,"Point preview is displaced from the twisted centroid endpoint");
            dialog->reject();flush();check(window.execute_console_command("documents").data==revision,"Twist endpoint inspection changed the document");
        }
        window.grab().save(QString::fromStdString((directory/("twist-centroid-endpoints-"+std::to_string(reopen)+".png")).string()));
        check(window.execute_console_command("close").ok,"Twist axes document cannot close");flush();
    }
    std::cout<<"Twist centroid paths: four real endpoint mouse references, exact identity/position, Cancel and native reopen passed\n";
}
static void verify_feature_profile_axes(QApplication& application,const std::filesystem::path& directory) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    for(const QString language:{"cs","en","de","fr","ru"}) {
    QTemporaryDir settings_directory;
    QSettings settings(settings_directory.filePath("config.ini"),QSettings::IniFormat);
    settings.setValue("Application/Language",language);settings.sync();
    AssemblyWorkspaceWindow window(settings_directory.path());window.resize(1366,850);window.show();flush();
    const auto translations=ApplicationSettings::load(settings_directory.path()).qt_translations;
    for(bool ellipse:{false,true}) {
        auto part=document::PartDocument::create_default();auto sketch=sketcher::Sketch::create_default();
        if(ellipse)static_cast<void>(sketch.add_ellipse(4,2,9,2,4,5));
        else static_cast<void>(sketch.add_circle(4,2,5));
        auto feature=document::PartDocument::create_feature_container(sketch.id);
        feature.feature.origin_centerline=feature.feature.centroid_centerline=true;
        for(auto& side:feature.feature.sides){side.operation=document::FeatureSideOperation::Extrusion;side.length=10;}
        sketch.owner_container_id=feature.id;part.history={feature};part.sketches={sketch};
        auto next_sketch=sketcher::Sketch::create_default();static_cast<void>(next_sketch.add_rectangle(4,-5,14,9));
        auto next_feature=document::PartDocument::create_feature_container(next_sketch.id);
        next_feature.feature.sides[0].operation=document::FeatureSideOperation::Extrusion;next_feature.feature.sides[0].length=5;
        next_sketch.owner_container_id=next_feature.id;part.history.push_back(next_feature);part.sketches.push_back(next_sketch);
        document::BodyHistoryGraph graph;const auto body=graph.create_body("Profile axes");
        graph.insert({document::PartHistoryKind::Feature,feature.id});graph.insert({document::PartHistoryKind::Feature,next_feature.id});part.set_body_history(graph);part.resolve_constructions();
        const auto calculated=kernel::OcctKernel{}.evaluate_history(part.kernel_operations());
        const auto path=directory/(ellipse?"feature-ellipse-axes.prtz":"feature-circle-axes.prtz");part.save(path,calculated);
        for(int reopen=0;reopen<2;++reopen) {
            check(window.open_document_path(QString::fromStdString(path.string())),"Profile axes document cannot open");flush();
            check(window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",body}}}}.dump())).ok,"Profile axes Body activation failed");flush();
            auto* tree=window.findChild<QTreeWidget*>("documentTree");
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));
            check(tree&&view,"Profile axes workspace missing");
            auto* show=window.findChild<QAction*>("showAxesAction");check(show,"Axes visibility action missing");show->setChecked(true);flush();
            check(window.findChild<QAction*>("showAxisPointsAction")==nullptr,
                "Ordinary View still exposes the obsolete axis-endpoint filter");
            const auto visibility_revision=view->base_mesh_revision();
            check(!view->reference_visible(viewer::ReferenceVisibility::AxisPoints)&&
                view->reference_visible(viewer::ReferenceVisibility::Axes),
                "Ordinary View does not start with permanent axis endpoints hidden");
            show->setChecked(false);show->setChecked(true);flush();
            check(!view->reference_visible(viewer::ReferenceVisibility::AxisPoints),
                "Parent axis visibility exposed permanent endpoint markers");
            check(view->base_mesh_revision()==visibility_revision,
                "Axis visibility republished/calculated the base scene");
            if(language=="cs"&&!ellipse&&reopen==0) {
                viewer::MeshView probe;probe.resize(640,480);probe.show();flush();
                kernel::ViewerMesh support;
                support.axes.push_back({{5,0,0},{1,0,0},10,{"test-axis","axis",{}}});
                support.points.push_back({{0,0,0},{"test-axis","axis:point:start",{}},{},true});
                support.points.push_back({{10,0,0},{"test-axis","axis:point:end",{}},{},true});
                support.points.push_back({{0,10,0},{"ordinary-point","point",{}},{},true});
                probe.set_mesh(support);probe.set_camera_state({1,0,0,0,10,0,0,10});
                const auto image=[&]{flush();return probe.grabFramebuffer();};
                const auto hidden=image();
                check(!probe.reference_visible(viewer::ReferenceVisibility::AxisPoints),
                    "Standalone View exposed axis endpoints by default");
                probe.set_reference_visibility(viewer::ReferenceVisibility::Axes,false);
                check(image()!=hidden,"Hidden axis endpoints also hid their parent axis wire");
                probe.set_reference_visibility(viewer::ReferenceVisibility::Axes,true);
                check(image()==hidden,"Reenabling axes exposed permanent axis endpoints");
                probe.set_selection_contract({viewer::CandidateKind::Vertex});
                // Command endpoints are offered at the pointer, not all drawn
                // permanently merely because reference entry is active.
                std::optional<QPointF> endpoint_pixel;
                for(int x=0;x<probe.width()&&!endpoint_pixel;x+=2)
                    for(int y=0;y<probe.height()&&!endpoint_pixel;y+=2)
                        for(const auto& hit:probe.selection_candidates_at({double(x),double(y)}))
                            if(hit.owner_id=="test-axis"&&hit.semantic_key=="axis:point:start")
                                endpoint_pixel=QPointF(x,y);
                check(endpoint_pixel.has_value(),"Explicit command entry cannot pick the exact axis endpoint");
                QMouseEvent endpoint_move(QEvent::MouseMove,*endpoint_pixel,
                    probe.mapToGlobal(endpoint_pixel->toPoint()),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(&probe,&endpoint_move);
                const auto command_visible=image();
                check(command_visible!=hidden,
                    "Explicit command entry did not reveal transient axis endpoints");
                probe.set_selection_contract({});
                check(image()==hidden,
                    "Ending command entry left axis endpoints in ordinary View");
                support.points.erase(support.points.begin(),support.points.begin()+2);probe.set_mesh(support,false);
                check(image()==hidden,"Hidden endpoints affected ordinary point rendering");
                std::cout<<"Axis endpoints: ordinary View hidden, command-only entry visible and parent axes independent passed"<<std::endl;
                auto construction=sketcher::Sketch::create_default();
                static_cast<void>(construction.add_segment(-10,0,10,0,1e-6,true));
                static_cast<void>(construction.add_segment(-10,0,-10,10));
                static_cast<void>(construction.add_point(6,10));
                support=construction.viewer_mesh();
                const auto shared=std::ranges::find_if(support.points,[](const auto& point){return point.position==kernel::Vec3{-10,0,0};});
                check(shared!=support.points.end()&&!shared->construction,"Shared construction/profile vertex lost its profile role");
                support.axes.clear();support.constraint_markers.clear();
                std::erase_if(support.points,[](const auto& point){return !point.reference.semantic_key.starts_with("point:");});
                probe.set_active_sketch_owner(construction.id);
                probe.set_geometry_editing_presentation(true,construction.id);
                probe.set_selection_contract({viewer::CandidateKind::SketchPoint,viewer::CandidateKind::SketchSegment,viewer::CandidateKind::SketchCurve});
                probe.set_mesh(support);
                const auto construction_visible=image();const auto revision=probe.base_mesh_revision();
                check(!probe.reference_visible(viewer::ReferenceVisibility::AxisPoints)&&
                    probe.base_mesh_revision()==revision,
                    "Active Sketch changed the permanent axis-point visibility setting");
                const auto construction_point=std::ranges::find_if(support.points,[](const auto& point){return point.construction;});
                check(construction_point!=support.points.end(),"Construction fixture lost its exclusive endpoint");
                // Active Sketch points are authored editable geometry. Their
                // marker and the picker use the same point, with no surrogate.
                bool pickable=false;
                for(int x=0;x<probe.width()&&!pickable;x+=2)for(int y=0;y<probe.height()&&!pickable;y+=2)
                    for(const auto& candidate:probe.selection_candidates_at(QPointF(x,y)))
                        if(candidate.owner_id==construction.id&&candidate.semantic_key==construction_point->reference.semantic_key)pickable=true;
                check(pickable,"Visible construction endpoint lost editable/snapping identity");
                std::erase_if(support.points,[](const auto& point){return point.construction;});
                probe.set_mesh(support,false);
                check(image()!=construction_visible,"Active construction endpoint has no visible authored marker");
                check(probe.mesh().edges.size()==support.edges.size()&&
                    std::equal(probe.mesh().edges.begin(),probe.mesh().edges.end(),support.edges.begin(),
                        [](const auto& left,const auto& right){return left.reference==right.reference&&left.points==right.points;}),
                    "Updating active construction points changed the Sketch wires");
                std::cout<<"Active construction points: authored markers, shared profile incidence, unchanged scene revision and real endpoint picking passed"<<std::endl;
                // A modeled profile publishes only its visible construction
                // curves outside Sketcher. Its shared native vertex is now
                // presented solely as an axis endpoint, with the same ID.
                construction.set_segment_centerline(construction.segments.front().id,true);
                check(!construction.geometry_visible_in_3d(construction.segments.front().id),"New construction geometry is visible in the model by default");
                construction.set_geometry_visible_in_3d(construction.segments.front().id,true);
                const auto definition=construction.serialized();
                support=construction.viewer_mesh();construction.filter_hidden_3d_geometry(support,true);
                support.axes.clear();support.constraint_markers.clear();
                check(support.points.size()==2&&std::ranges::all_of(support.points,[](const auto& point){return point.construction;}),
                    "A construction-only display retained a shared profile marker outside the axis-points switch");
                probe.set_active_sketch_owner({});probe.set_geometry_editing_presentation(false);probe.set_selection_contract({});
                probe.set_mesh(support);
                const auto passive_hidden=image();const auto passive_revision=probe.base_mesh_revision();
                probe.set_selection_contract({viewer::CandidateKind::SketchPoint});
                endpoint_pixel.reset();
                for(int x=0;x<probe.width()&&!endpoint_pixel;x+=2)
                    for(int y=0;y<probe.height()&&!endpoint_pixel;y+=2)
                        for(const auto& hit:probe.selection_candidates_at({double(x),double(y)}))
                            if(hit.owner_id==construction.id&&hit.semantic_key==support.points.front().reference.semantic_key)
                                endpoint_pixel=QPointF(x,y);
                check(endpoint_pixel.has_value(),"Explicit Sketch command cannot pick the persisted passive endpoint");
                QMouseEvent passive_move(QEvent::MouseMove,*endpoint_pixel,
                    probe.mapToGlobal(endpoint_pixel->toPoint()),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(&probe,&passive_move);
                check(image()!=passive_hidden&&probe.base_mesh_revision()==passive_revision,
                    "Explicit Sketch command did not reveal its real passive axis endpoint");
                probe.set_selection_contract({});
                check(image()==passive_hidden,
                    "Ending Sketch command left passive axis endpoints visible");
                support.points.clear();probe.set_mesh(support,false);
                check(image()==passive_hidden,"Hidden shared axis endpoint left a white marker");
                check(construction.serialized()==definition,"Axis display classification modified native Sketch incidence");
                std::cout<<"Passive shared construction/profile point: exact hidden pixels and unchanged native definition passed"<<std::endl;
            }
            std::vector<kernel::AxisReference> axes;
            for(const auto& axis:calculated.back().mesh.original_references.axes)
                if(axis.reference.semantic_key.starts_with("axis:profile:from:")||axis.reference.semantic_key.starts_with("centerline:from:"))axes.push_back(axis.reference);
            check(axes.size()==6,"Profile fixture needs two profile, origin and centroid axes");
            std::vector<kernel::ViewerPoint> endpoints;
            for(const auto& point:calculated.back().mesh.original_references.points)
                if(point.reference.owner_id==feature.id&&point.reference.semantic_key.starts_with("profile:path-point:"))endpoints.push_back(point);
            check(endpoints.size()==12,"Profile fixture needs two independent endpoints for every automatic and optional axis");
            const auto expect_axes=[&](bool enabled=true) {
                for(const auto& ref:axes)check(std::ranges::count_if(view->mesh().axes,[&](const auto& a){return a.reference==ref;})==
                    (enabled||ref.semantic_key.starts_with("axis:profile:")?1:0),"Properties/cursor lost or duplicated a profile axis");
                for(const auto& point:endpoints) {
                    const bool visible=enabled||point.reference.semantic_key.find(":from:axis:")!=std::string::npos;
                    const auto found=std::ranges::find(view->mesh().points,point.reference,&kernel::ViewerPoint::reference);
                    check((found!=view->mesh().points.end())==visible,"Properties/cursor lost or exposed a disabled axis endpoint");
                    if(visible) {
                        check(found->always_visible&&found->display_owner_id==feature.id,"Axis endpoint lost its visible construction role");
                        check(found->position==point.position,"Axis endpoint changed its persisted position");
                        check(std::ranges::count_if(view->mesh().points,[&](const auto& p){return p.reference==point.reference;})==1,"Axis endpoint duplicated");
                    }
                }
            };
            auto* history_tree=dynamic_cast<HistoryTreeWidget*>(tree);check(history_tree,"Axes history Tree missing");
            history_tree->body_cursor_moved(QString::fromStdString(body),1);flush();expect_axes();
            if(language=="cs"&&reopen==0) {
                const auto open_properties=[&] {
                    QTreeWidgetItem* item{};
                    for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==feature.id&&(*it)->data(0,Qt::UserRole+3)=="part-container"){item=*it;break;}
                    check(item,"Axes Feature row missing");window.show_tree_item_properties(item);flush();
                    auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));
                    check(dialog,"Axes Feature properties missing");return dialog;
                };
                auto* dialog=open_properties();
                auto* individual=dialog->findChild<QCheckBox*>("featureIndividualCentroidAxes");
                check(individual&&individual->text()==translations.value("Osy jednotlivých profilů"),
                    "Individual profile axes control is missing or untranslated");
                check(!individual->isChecked(),"Individual profile axes must be opt-in");
                check(!dialog->findChild<QCheckBox*>("featureShowPoint")&&
                    !dialog->findChild<QCheckBox*>("featureShowText"),
                    "Removed Feature Point/Text controls returned to Properties");
                dialog->reject();flush();
                dialog=open_properties();
                dialog->findChild<QCheckBox*>("featureOriginAxis")->setChecked(false);
                dialog->findChild<QCheckBox*>("featureCentroidAxis")->setChecked(false);dialog->reject();flush();expect_axes();
                dialog=open_properties();dialog->findChild<QCheckBox*>("featureOriginAxis")->setChecked(false);
                dialog->findChild<QCheckBox*>("featureCentroidAxis")->setChecked(false);
                dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();expect_axes(false);
                check(window.execute_console_command("undo").ok,"Axes Undo failed");flush();expect_axes();
                check(window.execute_console_command("redo").ok,"Axes Redo failed");flush();expect_axes(false);
                dialog=open_properties();dialog->findChild<QCheckBox*>("featureOriginAxis")->setChecked(true);
                dialog->findChild<QCheckBox*>("featureCentroidAxis")->setChecked(true);
                dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();expect_axes();
            }
            history_tree->body_cursor_moved(QString::fromStdString(body),0);flush();
            check(std::ranges::none_of(view->mesh().axes,[&](const auto& a){return a.reference.owner_id==feature.id;}),"Cursor exposed downstream axes");
            check(std::ranges::none_of(view->mesh().points,[&](const auto& p){return p.reference.owner_id==feature.id&&p.reference.semantic_key.starts_with("profile:path-point:");}),"Cursor exposed downstream axis endpoints");
            history_tree->body_cursor_moved(QString::fromStdString(body),1);flush();expect_axes();
            history_tree->body_cursor_moved(QString::fromStdString(body),2);flush();expect_axes();
            for(const auto& ref:axes) {
                QTreeWidgetItem* found{};
                for(QTreeWidgetItemIterator row(tree);*row;++row)
                    if((*row)->data(0,Qt::UserRole+3)=="origin-reference"&&
                       (*row)->data(0,Qt::UserRole+5).toString().toStdString()==ref.semantic_key&&
                       (*row)->data(0,Qt::UserRole+6).toString().toStdString()==ref.owner_id){found=*row;break;}
                check(found,"Calculated profile/origin/centroid axis missing from Tree");
                const auto label=ref.semantic_key.starts_with("axis:profile:from:")?QStringLiteral("Profile axis %1"):
                    ref.semantic_key.starts_with("centerline:from:origin:")?QStringLiteral("Osa počátku profilu"):QStringLiteral("Osa těžiště profilu");
                const auto translated=translations.value(label);
                check(!translated.isEmpty()&&found->text(0).startsWith(translated.section("%1",0,0)),"Axis Tree label is not localized");
                check(std::ranges::any_of(view->mesh().axes,[&](const auto& a){return a.reference==ref;}),"Tree axis missing from ordinary View");
                tree->setCurrentItem(found);tree->itemClicked(found,0);flush();
                const auto selected=view->confirmed_candidate();
                check(selected&&selected->kind==viewer::CandidateKind::Axis&&selected->owner_id==ref.owner_id&&selected->semantic_key==ref.semantic_key,
                    "Tree axis did not select its exact View reference");
                if(found->parent())found->parent()->setExpanded(true);
            }
            if(reopen==0)window.grab().save(QString::fromStdString((directory/((ellipse?"feature-ellipse-axes-":"feature-circle-axes-")+language.toStdString()+".png")).string()));
            check(window.execute_console_command("save").ok,"Profile axes cannot save");
            check(window.execute_console_command("close").ok,"Profile axes document cannot close");flush();
        }
    }
    }
}
// Surface modes use the public Feature editor and real persisted cylinder data.
static void verify_feature_surface_placement(QApplication& application, AssemblyWorkspaceWindow& window,
                                            const std::filesystem::path& directory) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    window.show();window.raise();window.activateWindow();flush();
    const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
        const auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",args}}.dump()));
        if(!result.ok)throw std::runtime_error(result.message);flush();
    };
    auto part=document::PartDocument::create_default();
    auto sketch=sketcher::Sketch::create_default();sketch.add_circle(0,0,5);
    auto source=document::PartDocument::create_feature_container(sketch.id);source.feature.sides[0].length=20;
    sketch.owner_container_id=source.id;part.history={source};part.sketches={sketch};
    document::BodyHistoryGraph graph;const auto body=graph.create_body("Surface placement");
    graph.insert({document::PartHistoryKind::Feature,source.id});part.set_body_history(graph);part.resolve_constructions();
    const kernel::OcctKernel kernel;auto calculated=kernel.evaluate_history(part.kernel_operations());
    const auto face=std::ranges::find_if(calculated.back().mesh.original_references.triangle_references,[](const auto& f) {
        return f.surface&&f.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder;
    });
    check(face!=calculated.back().mesh.original_references.triangle_references.end(),"Cylinder packet missing");
    const auto path=directory/("feature-surface-"+source.id+".prtz");part.save(path,calculated);
    check(window.open_document_path(QString::fromStdString(path.string())),"Surface fixture cannot open");flush();
    run("body.activate",{{"body",body}});
    const auto dialog=[&]{return dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));};
    for(int i=0;i<6;++i) {
        auto* shortcut=window.findChild<QAction*>(QStringLiteral("featureShortcut%1Action").arg(i));
        check(shortcut&&shortcut->isEnabled()&&!shortcut->icon().isNull(),"Feature shortcut missing or disabled");
        shortcut->trigger();flush();check(dialog(),"Feature shortcut did not open shared dialog");
        check(!dialog()->findChild<QCheckBox*>("featureShowPoint")&&
            !dialog()->findChild<QCheckBox*>("featureShowText"),
            "Removed Feature Point/Text controls returned to creation Properties");
        const auto check_collapsed=[&] {
            bool found=false;
            for(QTreeWidgetItemIterator row(window.findChild<QTreeWidget*>("documentTree"));*row;++row)
                if((*row)->data(0,Qt::UserRole).toString().toStdString()==dialog()->pending_value().id &&
                   (*row)->data(0,Qt::UserRole+12).toBool()) {
                    check(!(*row)->isExpanded(),"New Feature automatically expanded in the tree");found=true;break;
                }
            check(found,"Pending Feature tree row missing");
        };
        check_collapsed();
        const auto preset=dialog()->pending_value().feature;
        check(preset.type==static_cast<document::FeatureType>(std::min(i,4)),"Feature shortcut selected wrong type");
        if(i==5)check(preset.sides[0].operation==document::FeatureSideOperation::Revolution&&
            preset.sides[1].operation==document::FeatureSideOperation::Revolution,"Rotation shortcut did not preset both sides");
        dialog()->reject();flush();
    }
    // Confirm an actual View candidate away from the cylinder's default station.
    window.findChild<QAction*>("featureShortcut0Action")->trigger();flush();
    auto* pick_view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());
    auto* input=dialog()->findChild<QTableWidget*>("primitiveReferenceTable");
    check(pick_view&&input,"Click placement controls missing");
    input->cellClicked(0,1);flush();pick_view->fit_all();flush();
    std::optional<QPointF> click_position;std::optional<kernel::Vec3> expected;
    for(int y=20;y<pick_view->height()-20&&!click_position;y+=12)
        for(int x=20;x<pick_view->width()-20&&!click_position;x+=12) {
            const QPointF position(x,y);const auto candidates=pick_view->selection_candidates_at(position);
            if(candidates.empty()||candidates.front().kind!=viewer::CandidateKind::Face||
               candidates.front().owner_id!=face->owner_id||candidates.front().semantic_key!=face->semantic_key)continue;
            const auto ray=pick_view->ray_at(position);if(!ray)continue;
            const auto hit=confirmed_face_hit(pick_view->candidate_face_triangles(candidates.front()),ray->first,ray->second);
            if(!hit||hit->z<3||hit->z>17)continue;
            auto seeded=dialog()->pending_value().placement;
            seeded.x=hit->x;seeded.y=hit->y;seeded.z=hit->z;
            seeded.references={{{},face->owner_id,face->semantic_key,0,true}};
            check(document::resolve_placement(seeded,calculated.back().mesh.original_references),"Clicked cylinder point cannot resolve");
            click_position=position;expected=kernel::Vec3{seeded.x,seeded.y,seeded.z};
        }
    check(click_position.has_value(),"No cylinder View candidate for click placement");
    for(const auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
        QMouseEvent event(type,*click_position,QPointF(pick_view->mapToGlobal(click_position->toPoint())),
            type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
            type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(pick_view,&event);flush();
    }
    auto clicked=dialog()->pending_value().placement;
    check(!clicked.references.empty(),"View click did not create a placement reference");
    check(document::resolve_placement(clicked,calculated.back().mesh.original_references),"Clicked placement invalid");
    check(std::abs(clicked.x-expected->x)<1e-5&&std::abs(clicked.y-expected->y)<1e-5&&std::abs(clicked.z-expected->z)<1e-5,
        "First View reference did not place the Feature at the clicked surface point");
    dialog()->reject();flush();
    // Explicit branch selection uses the same View candidate pipeline as hover.
    // A point on the end rim cannot move to a different axial station. This
    // reproduces the saved POKUS point edited through its plane-offset field.
    window.findChild<QAction*>("featureShortcut0Action")->trigger();flush();
    const auto rim=std::ranges::find_if(calculated.back().mesh.original_references.edges,[](const auto& edge) {
        return edge.exact_spline && edge.exact_spline->degree>1 &&
            std::ranges::all_of(edge.exact_spline->poles,[](const auto& p){return std::abs(p.z-20)<1e-7;});
    });
    check(rim!=calculated.back().mesh.original_references.edges.end(),"End rim fixture missing");
    document::ConstructionReference rim_ref{{},rim->reference.owner_id,rim->reference.semantic_key,0,false,"front",true};
    check(dialog()->set_reference(0,rim_ref,"Rim"),"End rim reference rejected");flush();
    document::ConstructionReference axial_ref{{},source.container_origin.id,"origin:plane:xy",0,true,"top",true};
    axial_ref.measured_offset=20;
    check(dialog()->set_reference(1,axial_ref,"Station"),"End station reference rejected");flush();
    check(dialog()->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),"Valid circular-edge contact disabled OK");
    const auto station_field=[&] {return qobject_cast<QDoubleSpinBox*>(dialog()->findChild<QTableWidget*>("primitiveReferenceTable")->cellWidget(1,3));};
    check(station_field() && station_field()->isReadOnly(),"Parallel circle plane offset is editable");
    check(std::abs(station_field()->value()-20)<1e-6,"Parallel circle plane did not display actual distance");
    document::ConstructionReference tilted_ref{{},source.container_origin.id,"origin:plane:yz",0,true};
    tilted_ref.measured_offset=3;
    check(dialog()->set_reference(1,tilted_ref,"Tilted station"),"Tilted station rejected");flush();
    check(station_field() && !station_field()->isReadOnly(),"Tilted plane distance stayed read-only");
    station_field()->setValue(17);flush();
    check(!dialog()->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),"Impossible tilted circle plane allowed OK");
    check(dialog()->set_reference(1,axial_ref,"Station"),"Parallel station replacement rejected");flush();
    check(station_field()->isReadOnly() && dialog()->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),"Parallel station did not recover");
    dialog()->reject();flush();
    window.findChild<QAction*>("featureShortcut0Action")->trigger();flush();
    check(dialog()->set_reference(0,{{},face->owner_id,face->semantic_key,0,true},"Cylinder"),"Branch cylinder entry failed");flush();
    auto* position_table=dialog()->findChild<QTableWidget*>("primitiveReferenceTable");
    auto* orientation_cell=position_table?position_table->cellWidget(0,5):nullptr;
    auto* use_orientation=orientation_cell?orientation_cell->findChild<QCheckBox*>():nullptr;
    check(use_orientation&&use_orientation->isChecked() &&
        dialog()->pending_value().placement.references.front().orientation_drives_rotation,
        "The first Point reference did not provide the default orientation");
    use_orientation->click();flush();
    const auto retained_point_frame=dialog()->pending_value().placement;
    document::ConstructionReference xref{{},source.container_origin.id,"origin:plane:yz",0,true};
    xref.measured_offset=3;
    check(dialog()->set_reference(1,xref,"X"),"Branch X entry failed");flush();
    check(dialog()->pending_value().placement.references[1].offset==3,"Curved reference did not capture the next plane distance");
    document::ConstructionReference zref{{},source.container_origin.id,"origin:plane:xy",0,true};
    zref.measured_offset=7;
    check(dialog()->set_reference(2,zref,"Z"),"Branch Z entry failed");flush();
    check(dialog()->pending_value().placement.references[2].offset==7,"Curved reference did not capture the third plane distance");
    const auto point_intersection=dialog()->pending_value().placement;
    check(point_intersection.references.size()==3&&
        std::ranges::none_of(point_intersection.references,[](const auto& reference) {
            return reference.orientation_drives_rotation;
        }),"Point position references were silently copied into FRONT/TOP");
    if (std::abs(point_intersection.rotation_x-retained_point_frame.rotation_x)>=1e-9 ||
            std::abs(point_intersection.rotation_y-retained_point_frame.rotation_y)>=1e-9 ||
            std::abs(point_intersection.rotation_z-retained_point_frame.rotation_z)>=1e-9) {
        throw std::runtime_error("Plane/plane/cylinder Point intersection rotated its container Origin: "+
            std::to_string(point_intersection.rotation_x)+", "+
            std::to_string(point_intersection.rotation_y)+", "+
            std::to_string(point_intersection.rotation_z));
    }
    auto* branches=dialog()->findChild<QTableWidget*>("placementSolutionBranchTable");
    check(branches && branches->isVisible(),"Solution branch field missing");
    auto* branch_references=dialog()->findChild<QTableWidget*>("primitiveReferenceTable");
    check(branch_references && branch_references->rowCount()==3 &&
        branch_references->rowViewportPosition(2)+branch_references->rowHeight(2)<=branch_references->viewport()->height(),
        "Solution branch field clipped the third placement reference");
    branches->cellClicked(0,1);flush();
    check(dynamic_cast<ui::ReferenceCellItem*>(branches->item(0,1))->is_active_input(),"Branch field did not own input");
    std::optional<QPointF> branch_click;
    for(int y=0;y<pick_view->height()&&!branch_click;y+=3)
        for(int x=0;x<pick_view->width()&&!branch_click;x+=3) {
            const auto candidates=pick_view->selection_candidates_at({double(x),double(y)});
            if(!candidates.empty()&&candidates.front().owner_id=="placement-solution-branch")branch_click=QPointF(x,y);
        }
    check(branch_click.has_value(),"Solution points were not offered by the common picker");
    for(const auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
        QMouseEvent event(type,*branch_click,QPointF(pick_view->mapToGlobal(branch_click->toPoint())),
            type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
            type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(pick_view,&event);flush();
    }
    check(dialog()->pending_value().placement.references.front().solution_branch!=0,"View choice did not persist the branch");
    check(!dynamic_cast<ui::ReferenceCellItem*>(branches->item(0,1))->is_active_input(),"Branch click did not end entry");
    auto* eye=branches->cellWidget(0,2)->findChild<QToolButton*>();eye->click();flush();
    check(dynamic_cast<ui::ReferenceCellItem*>(branches->item(0,1))->is_inspected(),"Branch eye did not inspect independently");
    ui::ContainerPlacementSection* placement_section{};
    for(auto* object:dialog()->findChildren<QObject*>())
        if(auto* section=dynamic_cast<ui::ContainerPlacementSection*>(object)){placement_section=section;break;}
    check(placement_section,"Cylinder placement section missing");
    auto placement_geometry=calculated.back().mesh.original_references;
    workspace::append_reference_geometry(placement_geometry,part.history_origin_reference_geometry_before({}));
    const auto edit_offset=[&](int row,double value) {
        // Reacquire the widget after each preview; callbacks may rebuild controls.
        auto* field=qobject_cast<QDoubleSpinBox*>(branch_references->cellWidget(row,3));
        check(field&&field->isEnabled()&&!field->isReadOnly(),"Cylinder offset is not editable");
        if(row==2) {
            auto* editor=field->findChild<QLineEdit*>();check(editor,"Cylinder offset text editor missing");
            field->setFocus();editor->selectAll();
            const auto text=QString::number(value);
            QKeyEvent typed(QEvent::KeyPress,0,Qt::NoModifier,text);
            QApplication::sendEvent(editor,&typed);field->interpretText();
        } else field->setValue(value);
        flush();
        check(std::abs(dialog()->pending_value().placement.references[row].offset-value)<1e-7,
            "Edited cylinder offset was not retained");
    };
    const auto verify_contact=[&](double x,double z,int side) {
        const auto pending=dialog()->pending_value().placement;
        auto resolved=pending;
        if(!document::resolve_placement(resolved,placement_geometry))
            throw std::runtime_error("Edited cylinder contact cannot resolve x="+std::to_string(x)+" z="+std::to_string(z)+
                " side="+std::to_string(side)+" placement="+nlohmann::json(pending).dump());
        if(std::abs(resolved.x-x)>=1e-7||std::abs(resolved.z-z)>=1e-7||
            std::abs(resolved.y-side*std::sqrt(std::max(0.,25-x*x)))>=1e-7)
            throw std::runtime_error("Edited cylinder contact violates equations x="+std::to_string(x)+" z="+std::to_string(z)+
                " side="+std::to_string(side)+" resolved="+std::to_string(resolved.x)+","+
                std::to_string(resolved.y)+","+std::to_string(resolved.z));
        // At tangency the local Jacobian leaves Y free; numeric fields retain
        // a seed. Verify the actually published preview point instead.
        const auto matches_preview_point=[&](const auto& p) {
            const auto& pending=dialog()->pending_value();
            return (p.reference.owner_id==pending.container_origin.id&&
                    p.reference.semantic_key=="point") ||
                (p.display_owner_id==pending.id&&
                    p.reference.semantic_key=="container:origin-marker");
        };
        std::vector<kernel::ViewerPoint> origin_points;
        for(const auto* points:{&pick_view->mesh().points,
                &pick_view->transient_context_mesh().points}) {
            for(const auto& candidate:*points)
                if(matches_preview_point(candidate)&&candidate.always_visible)
                    origin_points.push_back(candidate);
        }
        check(origin_points.size()==1,
            "Placement edit left two visible Origins for the same Feature");
        const auto& point=origin_points.front();
        check(std::hypot(point.position.x-resolved.x,point.position.y-resolved.y,point.position.z-resolved.z)<1e-6,
            "Published cylinder preview violates the resolved contact");
        std::vector<kernel::ViewerAxis> origin_axes;
        for(const auto* axes:{&pick_view->mesh().axes,
                &pick_view->transient_context_mesh().axes})
            for(const auto& axis:*axes)
                if(axis.reference.owner_id==dialog()->pending_value().container_origin.id&&
                   axis.reference.semantic_key.starts_with("origin:axis:"))
                    origin_axes.push_back(axis);
        check(origin_axes.size()==3,
            "Placement edit left an old or duplicate Feature Origin");
        check(std::ranges::all_of(origin_axes,[&](const auto& axis) {
            return std::hypot(axis.point.x-resolved.x,axis.point.y-resolved.y,
                axis.point.z-resolved.z)<1e-6;
        }),"Feature Origin axes did not atomically replace their previous position");
        check(dialog()->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),"Valid edited cylinder contact disabled OK");
    };
    for(int feature_type:{0,2,4}) {
    dialog()->findChild<QComboBox*>("featureType")->setCurrentIndex(feature_type);flush();
    for(int choice:{0,1}) {
        const auto solutions=placement_section->solution_branches();
        check(solutions.size()==2,"Cylinder must offer both solutions");
        const int side=solutions[choice].y<0?-1:1;
        branches->cellClicked(0,1);flush();
        std::optional<QPointF> position;
        for(int y=0;y<pick_view->height()&&!position;y+=3)
            for(int x=0;x<pick_view->width()&&!position;x+=3) {
                const auto candidates=pick_view->selection_candidates_at({double(x),double(y)});
                if(!candidates.empty()&&candidates.front().owner_id=="placement-solution-branch"&&
                    candidates.front().semantic_key==std::to_string(choice))position=QPointF(x,y);
            }
        check(position.has_value(),"One cylinder solution is absent from the common picker");
        for(const auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,*position,QPointF(pick_view->mapToGlobal(position->toPoint())),
                type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(pick_view,&event);flush();
        }
        verify_contact(3,7,side);
        const auto selected=dialog()->pending_value().placement.references.front();
        // Edit while inspection and then branch entry are active, as well as idle.
        eye->click();flush();
        for(double x:{4.,0.,-3.,5.,3.}) {edit_offset(1,x);verify_contact(x,7,side);}
        branches->cellClicked(0,1);flush();
        for(double z:{12.,0.,-4.,25.,7.}) {edit_offset(2,z);verify_contact(3,z,side);}
        check(dialog()->pending_value().placement.references.front().solution_branch==selected.solution_branch&&
            dialog()->pending_value().placement.references.front().branch_sources==selected.branch_sources,
            "Offset edits changed the selected cylinder branch identity");
        const auto valid=dialog()->pending_value().placement;
        edit_offset(1,6);
        check(!dialog()->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),"Impossible cylinder offset allowed OK");
        const auto invalid=dialog()->pending_value().placement;
        check(std::abs(invalid.x-valid.x)<1e-7&&std::abs(invalid.y-valid.y)<1e-7&&std::abs(invalid.z-valid.z)<1e-7,
            "Impossible cylinder offset moved the last valid preview");
        edit_offset(2,11);edit_offset(1,3);verify_contact(3,11,side);
        edit_offset(2,7);verify_contact(3,7,side);
    }
    }
    dialog()->findChild<QComboBox*>("featureType")->setCurrentIndex(0);flush();
    // Replace the third datum plane with the actual cylinder end face.
    const auto cap=std::ranges::find_if(calculated.back().mesh.original_references.triangle_references,[](const auto& f) {
        return f.surface&&f.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&
            std::abs(f.surface->origin.z-20)<1e-7;
    });
    check(cap!=calculated.back().mesh.original_references.triangle_references.end(),"Cylinder end face missing");
    document::ConstructionReference cap_ref{{},cap->owner_id,cap->semantic_key,0,true};
    const double cap_sign=cap->surface->axis.z*(cap->surface->reversed?-1:1);
    cap_ref.measured_offset=(7-20)*cap_sign;
    check(dialog()->set_reference(2,cap_ref,"End face"),"Cylinder end-face reference rejected");flush();
    branch_references=dialog()->findChild<QTableWidget*>("primitiveReferenceTable");
    const int cap_side=dialog()->pending_value().placement.y<0?-1:1;
    for(double z:{9.,15.,0.,7.}) {edit_offset(2,(z-20)*cap_sign);verify_contact(3,z,cap_side);}
    zref.offset=7;
    check(dialog()->set_reference(2,zref,"Z"),"Cylinder datum-plane restoration rejected");flush();
    branch_references=dialog()->findChild<QTableWidget*>("primitiveReferenceTable");
    verify_contact(3,7,cap_side);
    const auto branch_value=dialog()->pending_value();const auto branch_id=branch_value.id;
    std::cout<<"Cylinder placement: both View branches, repeated second/third offsets, tangency and invalid recovery passed\n";
    const auto check_branch_layout=[&] {
        check(branch_references->rowViewportPosition(2)+branch_references->rowHeight(2)<=branch_references->viewport()->height() &&
            branches->geometry().top()>branch_references->geometry().bottom(),
            "Solution branch inspection overlapped placement references");
    };
    check_branch_layout();
    const auto reference_top=branch_references->geometry().top();
    const auto natural_size=dialog()->size();
    dialog()->resize(natural_size+QSize(60,60));flush();check_branch_layout();
    check(branch_references->geometry().top()==reference_top,"Resizing moved the anchored placement fields");
    dialog()->resize(natural_size);flush();check_branch_layout();
    window.grab().save(QString::fromStdString((directory/"placement-solution-branch.png").string()));
    dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!dialog(),"Branch OK failed");run("save");
    auto branch_saved=document::PartDocument::load(path);
    const auto committed_branch=branch_saved.find_container(branch_id)->placement.references;
    const auto same_branch=[&](const auto& refs) {
        return refs.size()==committed_branch.size() && refs.front().solution_branch==branch_value.placement.references.front().solution_branch &&
            refs.front().branch_sources==branch_value.placement.references.front().branch_sources &&
            refs.front().owner_id==branch_value.placement.references.front().owner_id &&
            refs.front().semantic_key==branch_value.placement.references.front().semantic_key;
    };
    check(same_branch(committed_branch),"Native file lost branch selection");
    run("undo");run("save");check(!document::PartDocument::load(path).find_container(branch_id),"Branch creation Undo failed");
    run("redo");run("save");check(document::PartDocument::load(path).find_container(branch_id),"Branch creation Redo failed");
    QTreeWidgetItem* branch_row{};
    for(QTreeWidgetItemIterator row(window.findChild<QTreeWidget*>("documentTree"));*row;++row)
        if((*row)->data(0,Qt::UserRole).toString().toStdString()==branch_id){branch_row=*row;break;}
    check(branch_row,"Branch tree row missing");window.show_tree_item_properties(branch_row);flush();
    check(dialog()&&same_branch(dialog()->pending_value().placement.references),"Reopened branch changed");
    placement_section=nullptr;
    for(auto* object:dialog()->findChildren<QObject*>())
        if(auto* section=dynamic_cast<ui::ContainerPlacementSection*>(object)){placement_section=section;break;}
    check(placement_section,"Reopened cylinder placement section missing");
    branch_references=dialog()->findChild<QTableWidget*>("primitiveReferenceTable");
    const int reopened_side=dialog()->pending_value().placement.y<0?-1:1;
    edit_offset(1,4);verify_contact(4,7,reopened_side);
    edit_offset(2,12);verify_contact(4,12,reopened_side);
    edit_offset(1,6);check(!dialog()->buttons()->button(QDialogButtonBox::Ok)->isEnabled(),"Invalid reopened offset allowed OK");
    edit_offset(1,3);verify_contact(3,12,reopened_side);
    branches=dialog()->findChild<QTableWidget*>("placementSolutionBranchTable");branches->cellClicked(0,1);flush();
    dialog()->reject();flush();run("save");
    check(document::PartDocument::load(path).find_container(branch_id)->placement.references==committed_branch,"Cancel changed saved branch");
    window.findChild<QAction*>("featurePrototypeAction")->trigger();flush();check(dialog(),"Axis Feature dialog missing");
    dialog()->findChild<QComboBox*>("featureType")->setCurrentIndex(1);
    check(dialog()->set_reference(0,{{},face->owner_id,face->semantic_key,0,true,"front",true},"Cylinder"),"Cylinder cannot be selected");flush();
    auto* mode=dialog()->findChild<QComboBox*>("placementReferenceType0");
    check(mode&&mode->count()==2&&!mode->currentData().toBool(),"Surface mode is not default or axis mode missing");
    auto value=dialog()->pending_value();
    check(document::resolve_placement(value.placement,calculated.back().mesh.original_references),"Surface pending placement invalid");
    check(std::abs(std::hypot(value.placement.x,value.placement.y)-5)<1e-7,"Surface placement left cylinder");
    mode->setCurrentIndex(1);flush();value=dialog()->pending_value();const auto axis_id=value.id;
    check(value.placement.references.front().use_axis,"Axis mode did not update definition");
    check(!dialog()->findChild<QCheckBox*>("featureShowPoint")&&
        !dialog()->findChild<QCheckBox*>("featureShowText"),
        "Removed Feature Point/Text controls returned to surface placement Properties");
    auto* preview_view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());
    check(preview_view,"Feature preview view missing");
    const kernel::ViewerPoint* visible_origin{};
    for(const auto* points:{&preview_view->mesh().points,
            &preview_view->transient_context_mesh().points}) {
        const auto found=std::ranges::find_if(*points,[&](const auto& p) {
            return (p.reference.owner_id==axis_id&&
                    p.reference.semantic_key=="point") ||
                (p.display_owner_id==axis_id&&
                    p.reference.semantic_key=="container:origin-marker");
        });
        if(found!=points->end()){visible_origin=&*found;break;}
    }
    check(visible_origin&&visible_origin->always_visible,
        "Properties hid the automatic Feature origin marker");
    check(std::abs(value.placement.z-10)<1e-7&&std::abs(value.feature.effective_side(0).length-10)<1e-7&&
        std::abs(value.feature.effective_side(1).length-10)<1e-7,"Axis extent was not derived from whole face");
    window.grab().save(QString::fromStdString((directory/"feature-surface-axis-ui.png").string()));
    dialog()->grab().save(QString::fromStdString((directory/"feature-visibility-properties.png").string()));
    dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!dialog(),"Axis Feature OK failed");run("save");
    auto saved=document::PartDocument::load(path,&calculated);
    const auto* axis=saved.find_container(axis_id);check(axis&&axis->placement.references.front().use_axis,"Axis mode not persisted");
    const auto saved_axis_sketch=std::ranges::find(saved.sketches,axis->feature.sketch_id,
        &sketcher::Sketch::id);
    check(saved_axis_sketch!=saved.sketches.end(),"Feature Axis owned Sketch is missing");
    const auto saved_axis_plane=saved_axis_sketch->plane;
    const bool saved_axis_plane_auto=saved_axis_sketch->plane_auto;
    const auto mesh=saved.feature_result_mesh(*axis);check(mesh.axes.size()==1&&mesh.original_references.axes.size()==1&&std::abs(mesh.original_references.axes.front().direction.z)>1-1e-7,
        "Feature axis is not coaxial with selected cylinder");
    check(!axis->feature.show_point&&!axis->feature.show_text&&!mesh.points.front().always_visible&&mesh.points.front().label.empty(),
        "Feature visibility settings did not persist");
    check(std::abs(calculated.back().volume-std::numbers::pi*25*20)<1e-5,"Axis changed source body");
    run("undo");run("save");check(!document::PartDocument::load(path).find_container(axis_id),"Axis Undo failed");
    run("redo");run("save");check(document::PartDocument::load(path).find_container(axis_id),"Axis Redo failed");
    auto* tree=window.findChild<QTreeWidget*>();QTreeWidgetItem* item{};
    for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==axis_id){item=*i;break;}
    check(item,"Axis tree item missing");window.show_tree_item_properties(item);flush();check(dialog(),"Axis edit missing");
    mode=dialog()->findChild<QComboBox*>("placementReferenceType0");check(mode&&mode->currentData().toBool(),"Reopened axis mode lost");
    check(!dialog()->findChild<QCheckBox*>("featureShowPoint")&&
        !dialog()->findChild<QCheckBox*>("featureShowText"),
        "Removed Feature Point/Text controls returned after reopen");
    auto* axis_direction=dialog()->findChild<QComboBox*>("featureAxisDirection");
    check(axis_direction&&dialog()->findChild<QWidget*>("featureAxisDirectionSelector")->isVisible()&&
            !dialog()->findChild<QDoubleSpinBox*>("featureProfileOffset")->isVisible()&&
            !dialog()->findChild<QComboBox*>("featureProfilePlane")->isVisible(),
        "Feature Axis local X/Y/Z direction editor is missing");
    axis_direction->setCurrentIndex(axis_direction->findData(
        static_cast<int>(sketcher::SketchPlane::YZ)));flush();
    mode->setCurrentIndex(0);flush();dialog()->reject();flush();run("save");
    check(document::PartDocument::load(path).find_container(axis_id)->placement.references.front().use_axis,"Cancel changed mode");
    check(!document::PartDocument::load(path).find_container(axis_id)->feature.show_point&&
        !document::PartDocument::load(path).find_container(axis_id)->feature.show_text,"Cancel changed visibility");
    {
        const auto cancelled=document::PartDocument::load(path);
        const auto sketch=std::ranges::find(cancelled.sketches,axis->feature.sketch_id,
            &sketcher::Sketch::id);
        check(sketch!=cancelled.sketches.end()&&sketch->plane==saved_axis_plane&&
                sketch->plane_auto==saved_axis_plane_auto,
            "Cancel committed the pending Feature Axis direction");
    }
    const auto encoded_geometry=[&] {
        std::vector<kernel::BodyResult> results;static_cast<void>(document::PartDocument::load(path,&results));
        commands::Json rows=commands::Json::array();
        for(const auto& result:results)rows.push_back(document::serialize_body_result(result));return rows.dump();
    };
    const auto before_direction=encoded_geometry();unsigned display_calculations=0;
    const auto edit_axis=[&] {
        QTreeWidgetItem* row{};
        for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==axis_id){row=*i;break;}
        check(row,"Axis Tree row missing after direction edit");window.show_tree_item_properties(row);flush();
        check(dialog(),"Axis editor missing");
    };
    {
        workspace::CalculationExecutionScope counted([&](auto action){++display_calculations;action();});
        edit_axis();
        axis_direction=dialog()->findChild<QComboBox*>("featureAxisDirection");
        check(axis_direction&&dialog()->findChild<QWidget*>("featureAxisDirectionSelector")->isVisible(),
            "Reopened Feature Axis has no direction editor");
        axis_direction->setCurrentIndex(axis_direction->findData(
            static_cast<int>(sketcher::SketchPlane::YZ)));flush();
        dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();run("save");
        const auto visible=document::PartDocument::load(path);
        const auto visible_axis=visible.find_container(axis_id);
        check(visible_axis,"Reopened Feature Axis is missing");
        const auto visible_sketch=std::ranges::find(visible.sketches,
            visible_axis->feature.sketch_id,&sketcher::Sketch::id);
        check(visible_sketch!=visible.sketches.end(),
            "Reopened Feature Axis owned Sketch is missing");
        const auto visible_mesh=visible.feature_result_mesh(*visible_axis);
        const auto expected=visible_sketch->normal();
        check(visible_mesh.axes.size()==1&&
            !visible_sketch->plane_auto&&
            visible_sketch->plane==sketcher::SketchPlane::YZ&&
            std::abs(visible_mesh.axes.front().direction.x-expected.x)<1e-9&&
            std::abs(visible_mesh.axes.front().direction.y-expected.y)<1e-9&&
            std::abs(visible_mesh.axes.front().direction.z-expected.z)<1e-9,
            "Reopened Feature Axis is not visible in 3D");
        check(encoded_geometry()==before_direction,
            "Feature Axis direction edit changed calculated body geometry");
        run("undo");run("save");
        const auto undone=document::PartDocument::load(path);
        const auto undo_sketch=std::ranges::find(undone.sketches,
            undone.find_container(axis_id)->feature.sketch_id,&sketcher::Sketch::id);
        check(undo_sketch!=undone.sketches.end()&&undo_sketch->plane==saved_axis_plane&&
                undo_sketch->plane_auto==saved_axis_plane_auto,
            "Feature Axis direction Undo failed");
        run("redo");run("save");
        const auto redone=document::PartDocument::load(path);
        const auto redo_sketch=std::ranges::find(redone.sketches,
            redone.find_container(axis_id)->feature.sketch_id,&sketcher::Sketch::id);
        check(redo_sketch!=redone.sketches.end()&&
                redo_sketch->plane==sketcher::SketchPlane::YZ&&!redo_sketch->plane_auto,
            "Feature Axis direction Redo failed");
    }
    check(display_calculations==0,"Axis Properties invoked geometry calculation");
    std::cout<<"Feature Axis: permanent authored 3D result, local X/Y/Z direction, no redundant display checkbox, Cancel, Undo/Redo, zero body calculations and native reopen passed\n";
    run("close");check(window.open_document_path(QString::fromStdString(path.string())),"Saved axis cannot reopen");flush();
    check(!window.findChild<QAction*>("cylinderAxisAction"),"Retired cylinder axis action remains");
    verify_mesh_surface_placement(application,window,directory);
    for(const auto* type:{"part","assembly"}) {
        window.findChild<QAction*>("newDocumentAction")->trigger();flush();
        auto* create=window.findChild<QDialog*>("newDocumentDialog");
        check(create,"New template dialog missing");
        create->findChild<QLineEdit*>("newDocumentFileName")->setText(
            QString("Surface template %1 %2").arg(type).arg(QUuid::createUuid().toString(QUuid::Id128)));
        for(auto* radio:create->findChildren<QRadioButton*>())
            radio->setChecked(radio->property("documentType").toString()==type);
        create->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(!window.findChild<QDialog*>("newDocumentDialog"),"Template creation did not commit");
        const auto command=std::string(type)=="part"?"featurePrototypeAction":"insertComponentAction";
        check(window.findChild<QAction*>(command)->isEnabled(),"Template has no active editable context");
    }
}

static void verify_feature_operation_tree(QApplication& application,AssemblyWorkspaceWindow& window,
                                          const std::filesystem::path& directory) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    using Op=document::FeatureSideOperation;
    auto part=document::PartDocument::create_default();auto sketch=sketcher::Sketch::create_default();
    static_cast<void>(sketch.add_rectangle(3,0,8,5));
    const auto axis=sketch.add_segment(0,-2,0,8);sketch.set_segment_centerline(axis,true);
    auto feature=document::PartDocument::create_feature_container(sketch.id);sketch.owner_container_id=feature.id;
    feature.feature.axis_segment_id=axis;part.history={feature};part.sketches={sketch};
    document::BodyHistoryGraph graph;const auto body=graph.create_body("Operation tree");
    graph.insert({document::PartHistoryKind::Feature,feature.id});part.set_body_history(graph);part.resolve_constructions();
    auto* tree=window.findChild<QTreeWidget*>("documentTree");
    auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());
    const auto root=[&]() -> QTreeWidgetItem* {
        for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==feature.id&&
            (*i)->data(0,Qt::UserRole+3)=="part-container")return *i;
        throw std::runtime_error("Operation tree Feature missing");
    };
    int number=0;
    for(const auto modes:std::array<std::array<int,2>,7>{{{1,0},{0,2},{1,1},{2,2},{1,2},{2,1},{0,0}}}) {
        auto& p=part.history.front().feature;p.sides[0].operation=static_cast<Op>(modes[0]);p.sides[1].operation=static_cast<Op>(modes[1]);
        p.sides[0].angle_degrees=p.sides[1].angle_degrees=90;
        const auto path=directory/("feature-operation-tree-"+feature.id+"-"+std::to_string(number++)+".prtz");
        part.save(path,kernel::OcctKernel{}.evaluate_history(part.kernel_operations()));
        check(window.open_document_path(QString::fromStdString(path.string())),"Operation tree document cannot open");flush();
        check(window.execute_console_command(QString::fromStdString(commands::Json{{"command","body.activate"},{"arguments",{{"body",body}}}}.dump())).ok,"Operation tree Body activation failed");flush();
        const bool extrusion=modes[0]==1||modes[1]==1,rotation=modes[0]==2||modes[1]==2;
        const auto icon=extrusion?(rotation?"protrusion-revolve":"protrusion"):(rotation?"revolve":"sketch");
        auto* row=root();
        check(row->icon(0).pixmap(48,24).toImage()==resource_icon(icon).pixmap(48,24).toImage(),"Feature tree icon differs from its active operations");
        int operations=0;
        for(int i=0;i<row->childCount();++i) {
            auto* child=row->child(i);if(child->data(0,Qt::UserRole+3)!="feature-operation")continue;
            const int side=child->data(0,Qt::UserRole+5).toInt();++operations;
            check(modes[side]!=0&&child->text(0).contains(QObject::tr(modes[side]==2?"Rotace":"Tažení"))&&
                child->text(0).contains(QObject::tr(side==0?"Strana 1":"Strana 2")),"Operation tree row lost kind or side");
        }
        check(operations==(modes[0]!=0)+(modes[1]!=0),"Operation tree has missing or inactive side rows");
        if(extrusion&&rotation) {
            row->setExpanded(true);tree->scrollToItem(row);flush();
            tree->grab().save(QString::fromStdString((directory/"feature-mixed-operation-tree.png").string()));
        }
        if(operations) {
            auto* operation=row->child(row->childCount()-1);tree->setCurrentItem(operation);flush();
            tree->itemClicked(operation,0);flush();
            check(view->confirmed_candidate()&&view->confirmed_candidate()->owner_id==feature.id,"Operation row cannot select its owning Feature");
            window.show_tree_item_properties(root()->child(root()->childCount()-1));flush();
            auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));
            check(dialog&&dialog->pending_value().id==feature.id,"Operation row did not open the shared Feature editor");
            dialog->reject();flush();
        }
        check(window.execute_console_command("close").ok,"Operation tree document did not close");flush();
    }
}

static void verify_placed_origin_visibility(QApplication& application,AssemblyWorkspaceWindow& window,
    const std::filesystem::path& directory) {
    const auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_PLACEMENT_ORIGIN_PREVIEW_ONLY")){
        window.resize(1366,850);window.show();flush();
    }
    auto part=document::PartDocument::create_default();auto sketch=sketcher::Sketch::create_default();
    static_cast<void>(sketch.add_rectangle(0,0,10,8));
    auto value=document::PartDocument::create_extrusion_container(sketch.id);sketch.owner_container_id=value.id;
    value.origin_point_visible=true;value.origin_text_visible=true;
    part.history={value};part.sketches={sketch};document::BodyHistoryGraph graph;const auto body=graph.create_body("Origin display");
    graph.insert({document::PartHistoryKind::Feature,value.id});part.set_body_history(graph);part.resolve_constructions();
    const auto calculated=kernel::OcctKernel{}.evaluate_history(part.kernel_operations());
    const auto file=directory/("origin-display-"+value.id+".prtz");part.save(file,calculated);
    check(window.open_document_path(QString::fromStdString(file.string())),"Origin fixture cannot open");flush();
    const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
        check(window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",args}}.dump())).ok,"Origin display command failed");flush();
    };
    run("body.activate",{{"body",body}});
    auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());
    check(view,"Origin display viewer missing");
    const auto body_origin_id=body+":origin";
    const auto count_origin_axes=[&](const std::string& owner) {
        const auto count=[&](const auto& mesh) {
            return std::ranges::count_if(mesh.axes,[&](const auto& axis) {
                return axis.reference.owner_id==owner&&
                    axis.reference.semantic_key.starts_with("origin:axis:");
            });
        };
        return count(view->mesh())+count(view->transient_context_mesh());
    };
    check(count_origin_axes(body_origin_id)==3,
        "Active Body Origin is not visible before placement editing");
    const auto edit=[&]() -> PrimitivePropertiesDialog* {
        auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
        for(QTreeWidgetItemIterator i(tree);*i;++i)if((*i)->data(0,Qt::UserRole).toString().toStdString()==value.id&&(*i)->data(0,Qt::UserRole+3)=="part-container"){row=*i;break;}
        check(row,"Placed feature missing from tree");window.show_tree_item_properties(row);flush();
        for(auto* candidate:window.findChildren<QDialog*>())if(candidate->isVisible())
            if(auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(candidate))return dialog;
        throw std::runtime_error("Placed feature editor missing");
    };
    auto* dialog=edit();
    const auto icon_capture=qEnvironmentVariable("ZIMA_PLACEMENT_ICON_CAPTURE");
    if(!icon_capture.isEmpty())for(const auto* theme:{"light","dark"}) {
        ApplicationSettings appearance;appearance.theme=theme;
        apply_application_appearance(application,appearance);flush();
        auto* flip=dialog->findChild<QPushButton*>("containerOrientationFlipButton");
        auto* rotate=dialog->findChild<QPushButton*>("containerOrientationRotateButton");
        const auto bounds=QRect(flip->mapTo(dialog,QPoint{}),flip->size()).united(
            QRect(rotate->mapTo(dialog,QPoint{}),rotate->size())).adjusted(-6,-6,6,6);
        dialog->grab(bounds).save(icon_capture+"/placement-orientation-"+theme+".png");
    }
    const auto pending_origin_id=dialog->pending_value().container_origin.id;
    check(count_origin_axes(body_origin_id)==3,
        "Active Body Origin disappeared while placement Properties is open");
    check(count_origin_axes(pending_origin_id)==3,
        "Placed-container Origin preview is missing while Properties is open");
    check(!dialog->findChild<QWidget*>("originDisplayControls")&&
        !dialog->findChild<QCheckBox*>("originShowPoint")&&
        !dialog->findChild<QCheckBox*>("originShowText"),
        "Placed Feature Properties retained the obsolete Origin point/text row");
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();run("save");
    std::vector<kernel::BodyResult> cache;auto saved=document::PartDocument::load(file,&cache);
    check(saved.find_container(value.id)->origin_point_visible&&saved.find_container(value.id)->origin_text_visible,"Origin flags were not persisted");
    check(cache.size()==calculated.size()&&cache.back().volume==calculated.back().volume&&
        cache.back().kernel_shape==calculated.back().kernel_shape&&
        cache.back().source_fingerprint==calculated.back().source_fingerprint,"Visibility edit changed calculated body");
    check(count_origin_axes(body_origin_id)==3,
        "Active Body Origin was not restored after placement OK");
    check(count_origin_axes(pending_origin_id)==0,
        "Placement preview Origin remained after placement OK");
    const auto marker=std::ranges::find_if(view->mesh().points,[&](const auto& p){return p.reference.owner_id==value.id&&p.reference.semantic_key=="container:origin-marker";});
    check(marker!=view->mesh().points.end()&&marker->always_visible&&marker->label==value.name,"Idle feature marker did not use saved flags");
    dialog=edit();check(!dialog->findChild<QWidget*>("originDisplayControls"),
        "Reopened editor restored the obsolete Origin point/text row");
    check(count_origin_axes(body_origin_id)==3&&count_origin_axes(pending_origin_id)==3,
        "Reopened placement editor lost the Body or pending container Origin");
    for(const double x:{7.0,-4.0,11.0}) {
        check(dialog->set_inline_parameter_value("placement:x",x),
            "Pending placement coordinate is not editable");flush();
        check(count_origin_axes(body_origin_id)==3,
            "Body Origin disappeared during a pending placement edit");
        check(count_origin_axes(pending_origin_id)==3,
            "Pending placement published an old or duplicate container Origin");
        const auto pending_axis=std::ranges::find_if(view->mesh().axes,[&](const auto& axis) {
            return axis.reference.owner_id==pending_origin_id&&
                axis.reference.semantic_key.starts_with("origin:axis:");
        });
        check(pending_axis!=view->mesh().axes.end()&&std::abs(pending_axis->point.x-x)<1e-8,
            "Placement Origin preview did not follow the pending coordinate");
    }
    dialog->reject();flush();run("save");
    check(count_origin_axes(body_origin_id)==3,
        "Active Body Origin was not restored after placement Cancel");
    check(count_origin_axes(pending_origin_id)==0,
        "Placement preview Origin remained after placement Cancel");
    check(document::PartDocument::load(file).find_container(value.id)->origin_text_visible,"Cancel changed Origin flags");
    check(std::abs(document::PartDocument::load(file).find_container(value.id)->placement.x)<1e-8,
        "Cancel persisted a pending placement coordinate");
}

static void verify_polar_datum_placement(QApplication& application,
        AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    const auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    auto part=document::PartDocument::create_default();
    auto datum_sketch=sketcher::Sketch::create_default();static_cast<void>(datum_sketch.add_circle(0,0,2));
    auto datum=document::PartDocument::create_feature_container(datum_sketch.id);
    datum.feature.type=document::FeatureType::Sketch;datum_sketch.owner_container_id=datum.id;
    datum.placement.x=13;datum.placement.y=-17;datum.placement.z=29;
    // Automatic XZ entry drives TOP. Its normal is at the Y pole, with
    // tiny X/Z residues that previously produced an arbitrary azimuth.
    datum.placement.rotation_x=datum.placement.absolute_rotation_x=1e-13;
    datum.placement.rotation_z=datum.placement.absolute_rotation_z=1e-13;
    auto sketch=sketcher::Sketch::create_default();static_cast<void>(sketch.add_rectangle(0,0,10,8));
    auto target=document::PartDocument::create_extrusion_container(sketch.id);sketch.owner_container_id=target.id;
    part.history={datum,target};part.sketches={datum_sketch,sketch};
    document::BodyHistoryGraph graph;const auto body=graph.create_body("Polar datum references");
    graph.insert({document::PartHistoryKind::Feature,datum.id});graph.insert({document::PartHistoryKind::Feature,target.id});
    part.set_body_history(graph);part.resolve_constructions();
    const auto calculated=kernel::OcctKernel{}.evaluate_history(part.kernel_operations());
    const auto file=directory/("polar-datum-"+target.id+".prtz");part.save(file,calculated);
    check(window.open_document_path(QString::fromStdString(file.string())),"Polar datum fixture cannot open");flush();
    const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
        check(window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",args}}.dump())).ok,"Polar datum command failed");flush();
    };
    run("body.activate",{{"body",body}});
    auto* tree=window.findChild<QTreeWidget*>("documentTree");
    const auto row=[&](const std::string& id) {
        for(QTreeWidgetItemIterator i(tree);*i;++i)
            if((*i)->data(0,Qt::UserRole).toString().toStdString()==id)return *i;
        throw std::runtime_error("Polar datum Tree row missing");
    };
    const auto edit=[&] {
        window.show_tree_item_properties(row(target.id));flush();
        auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("extrusionPropertiesDialog"));
        if(!dialog)for(auto* candidate:window.findChildren<QDialog*>())if(candidate->isVisible())
            if(auto* properties=dynamic_cast<PrimitivePropertiesDialog*>(candidate))dialog=properties;
        check(dialog,"Polar datum Properties missing");return dialog;
    };
    auto* dialog=edit();
    const std::array<const char*,3> keys{"origin:plane:xz","origin:plane:yz","origin:plane:xy"};
    for(std::size_t index=0;index<keys.size();++index) {
        check(dialog->set_reference(index,{{},datum.container_origin.id,keys[index],0,true},QString::fromUtf8(keys[index])),"Polar datum plane entry failed");flush();
        if(index>0) {
            // A second independent plane normally completes the frame. This
            // scenario explicitly keeps only the first TOP direction so its
            // polar azimuth and remaining manual rotation can be exercised.
            auto* references=dialog->findChild<QTableWidget*>("primitiveReferenceTable");
            auto* orientation=references->cellWidget(static_cast<int>(index),5)->findChild<QCheckBox*>();
            check(orientation&&orientation->isEnabled(),"Polar positional orientation control missing");
            if(index==1)check(orientation->isChecked(),"Second independent plane did not complete orientation");
            if(orientation->isChecked()){orientation->click();flush();}
        }
        if(std::abs(dialog->pending_value().placement.rotation_y)>=1e-8)
            throw std::runtime_error("Polar datum introduced arbitrary in-plane rotation at reference "+
                std::to_string(index)+": "+nlohmann::json(dialog->pending_value().placement).dump());
    }
    check(dialog->set_inline_parameter_value("placement:rotation_z",17),"Polar datum free rotation is not editable");flush();
    check(dialog->set_inline_parameter_value("placement:rotation_x",11),"Polar datum correction is not editable");flush();
    const auto pending=dialog->pending_value().placement;
    if(pending.absolute_rotation_z!=17||pending.rotation_offset_x!=11)
        throw std::runtime_error("Polar datum lost manual rotation or correction: "+nlohmann::json(pending).dump());
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();run("save");
    auto saved=document::PartDocument::load(file);const auto committed=saved.find_container(target.id)->placement;
    check(committed.references==pending.references&&committed.absolute_rotation_z==17&&committed.rotation_offset_x==11,
        "Polar datum confirmation lost placement inputs");
    check(std::hypot(committed.x-13,committed.y+17,committed.z-29)<1e-8,"Three datum planes do not meet at their source Origin");
    run("undo");run("save");check(document::PartDocument::load(file).find_container(target.id)->placement.references.empty(),"Polar datum Undo lost the original placement");
    run("redo");run("save");check(document::PartDocument::load(file).find_container(target.id)->placement==committed,"Polar datum Redo changed the committed frame");
    dialog=edit();check(dialog->pending_value().placement.references==committed.references,"Polar datum reopen lost references");
    check(dialog->set_inline_parameter_value("placement:rotation_z",-32),"Polar datum reopened rotation is locked");dialog->reject();flush();run("save");
    check(document::PartDocument::load(file).find_container(target.id)->placement==committed,"Polar datum Cancel changed the frame");
    dialog=edit();
    auto* table=dialog->findChild<QTableWidget*>("primitiveReferenceTable");
    check(table&&table->item(0,1),"Polar datum reference field missing");
    const auto click=[&](QWidget* widget,const QPointF& at) {
        for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,at,QPointF(widget->mapToGlobal(at.toPoint())),Qt::LeftButton,
                type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(widget,&event);
        }flush();
    };
    // Whole-Origin entry fills vacant reference rows. Clear the previous
    // three-plane scenario through its ordinary controls before entering it.
    for(int index:{2,1,0}) {
        auto* remove=table->cellWidget(index,0)->findChild<QPushButton*>();
        check(remove&&remove->isVisible(),"Polar reference clear control missing");remove->click();flush();
    }
    check(dialog->pending_value().placement.references.empty(),"Polar reference removal retained a source");
    for(const auto* axis:{"placement:rotation_x","placement:rotation_y","placement:rotation_z"})
        check(dialog->set_inline_parameter_value(axis,0),"Polar free frame cannot be reset");
    flush();click(table->viewport(),table->visualItemRect(table->item(0,1)).center());
    auto* origin=row(datum.container_origin.id);
    for(auto* ancestor=origin->parent();ancestor;ancestor=ancestor->parent())ancestor->setExpanded(true);
    tree->scrollToItem(origin);flush();click(tree->viewport(),tree->visualItemRect(origin).center());
    check(document::placement_references_use_whole_origin(dialog->pending_value().placement.references),"Polar whole-Origin entry did not use the shared contract");
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();run("save");
    saved=document::PartDocument::load(file);const auto whole=saved.find_container(target.id)->placement;
    if(!(std::abs(whole.rotation_x)<1e-8&&std::abs(whole.rotation_y)<1e-8&&std::abs(whole.rotation_z)<1e-8))
        throw std::runtime_error("Polar whole-Origin placement lost the source frame: "+nlohmann::json(whole).dump());
    run("close");check(window.open_document_path(QString::fromStdString(file.string())),"Polar placement cannot reopen");flush();
    run("body.activate",{{"body",body}});dialog=edit();
    check(dialog->pending_value().placement.references==whole.references,"Polar whole-Origin native reopen lost identity");dialog->reject();flush();run("close");
}

static void verify_single_planar_origin_projection(QApplication& application,
    AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    const auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    auto part=document::PartDocument::create_default();
    auto source_sketch=sketcher::Sketch::create_default();
    source_sketch.add_circle(0,0,300);
    auto source=document::PartDocument::create_feature_container(source_sketch.id);
    source.feature.sides[0].length=500;
    source.feature.sides[0].draft_angle_degrees=12;
    source.placement.x=37;source.placement.y=-21;source.placement.z=13;
    source.placement.rotation_x=source.placement.absolute_rotation_x=23;
    source.placement.rotation_y=source.placement.absolute_rotation_y=31;
    source.placement.rotation_z=source.placement.absolute_rotation_z=47;
    source_sketch.owner_container_id=source.id;
    auto target_sketch=sketcher::Sketch::create_default();
    static_cast<void>(target_sketch.add_segment(-2,-2,2,2));
    auto target=document::PartDocument::create_feature_container(target_sketch.id);
    target.feature.type=document::FeatureType::Sketch;
    target.name="One-plane Origin projection";
    target_sketch.owner_container_id=target.id;
    part.history={source,target};part.sketches={source_sketch,target_sketch};
    document::BodyHistoryGraph graph;
    const auto body=graph.create_body("One-plane Origin projection");
    graph.insert({document::PartHistoryKind::Feature,source.id});
    graph.insert({document::PartHistoryKind::Feature,target.id});
    part.set_body_history(graph);part.resolve_constructions();
    const kernel::OcctKernel kernel;
    auto calculated=kernel.evaluate_history(part.kernel_operations());
    std::vector<const kernel::FaceReference*> planes;
    for(const auto& face:calculated.back().mesh.original_references.triangle_references)
        if(face.owner_id==source.id&&face.surface&&
           face.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&
           std::ranges::none_of(planes,[&](const auto* existing) {
               return existing->owner_id==face.owner_id&&
                   existing->semantic_key==face.semantic_key&&
                   existing->instance_path==face.instance_path;
           }))
            planes.push_back(&face);
    check(planes.size()>=2,
        "One-plane fixture does not expose two source planes");
    const auto oblique=[](const kernel::FaceReference& face) {
        const auto& axis=face.surface->axis;
        const auto length=std::hypot(axis.x,axis.y,axis.z);
        return std::abs(axis.x/length)>.05&&std::abs(axis.y/length)>.05&&
            std::abs(axis.z/length)>.05;
    };
    check(std::ranges::all_of(planes,[&](const auto* face) {
        return oblique(*face);
    }),
        "One-plane fixture did not produce generally oblique planes");
    const auto projection=[](const kernel::FaceReference& face) {
        const auto& surface=*face.surface;
        const auto length=std::hypot(surface.axis.x,surface.axis.y,
            surface.axis.z);
        const kernel::Vec3 normal{surface.axis.x/length,
            surface.axis.y/length,surface.axis.z/length};
        const auto distance=normal.x*surface.origin.x+
            normal.y*surface.origin.y+normal.z*surface.origin.z;
        return kernel::Vec3{distance*normal.x,distance*normal.y,
            distance*normal.z};
    };
    const auto file=directory/("one-plane-origin-projection-"+target.id+".prtz");
    part.save(file,calculated);
    check(window.open_document_path(QString::fromStdString(file.string())),
        "One-plane fixture cannot open");flush();
    const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
        const auto result=window.execute_console_command(QString::fromStdString(
            commands::Json{{"command",command},{"arguments",args}}.dump()));
        check(result.ok,"One-plane fixture command failed");flush();
    };
    run("body.activate",{{"body",body}});
    const auto find_row=[&]() {
        auto* tree=window.findChild<QTreeWidget*>("documentTree");
        for(QTreeWidgetItemIterator i(tree);*i;++i)
            if((*i)->data(0,Qt::UserRole).toString().toStdString()==target.id&&
               (*i)->data(0,Qt::UserRole+3)=="part-container")return *i;
        return static_cast<QTreeWidgetItem*>(nullptr);
    };
    auto* row=find_row();check(row,"One-plane Feature tree row missing");
    window.show_tree_item_properties(row);flush();
    auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(
        window.findChild<QWidget*>("featurePropertiesDialog"));
    auto* view=dynamic_cast<viewer::MeshView*>(
        window.findChild<QOpenGLWidget*>());
    check(dialog&&view,"One-plane Feature placement editor missing");
    // Keep the authored open segment a Sketch: this case verifies placement,
    // not the explicit second confirmation of an invalid solid extrusion.
    dialog->findChild<QComboBox*>("featureType")->setCurrentIndex(
        static_cast<int>(document::FeatureType::Sketch));flush();
    const auto current_frame=[&](const char* phase) {
        const auto pending=dialog->pending_value();
        const std::set<std::string> owners{
            pending.id,pending.feature_id,pending.container_origin.id};
        std::vector<kernel::ViewerAxis> axes;
        for(const auto* source_axes:{&view->mesh().axes,
                &view->transient_context_mesh().axes})
            for(const auto& axis:*source_axes)
                if(owners.contains(axis.reference.owner_id)&&
                   axis.reference.semantic_key.starts_with("origin:axis:"))
                    axes.push_back(axis);
        if(axes.size()!=3)throw std::runtime_error(std::string(phase)+
            ": placement does not display exactly one complete Origin frame");
        check(std::ranges::all_of(axes,[&](const auto& axis) {
            return std::hypot(axis.point.x-axes.front().point.x,
                axis.point.y-axes.front().point.y,
                axis.point.z-axes.front().point.z)<1e-6;
        }),"One-plane Origin axes do not share one point");
        return axes;
    };
    const auto verify_plane=[&](const kernel::FaceReference& face,
            const char* phase,bool require_normal_axis) {
        const auto expected=projection(face);
        const auto axes=current_frame(phase);
        check(std::hypot(axes.front().point.x-expected.x,
                axes.front().point.y-expected.y,
                axes.front().point.z-expected.z)<1e-6,
            "One-plane Origin is not the Body-Origin projection");
        const auto& support=face.surface->axis;
        const auto support_length=std::hypot(support.x,support.y,support.z);
        const bool aligned=std::ranges::any_of(axes,[&](const auto& axis) {
            const auto axis_length=std::hypot(axis.direction.x,
                axis.direction.y,axis.direction.z);
            return std::abs((axis.direction.x*support.x+
                axis.direction.y*support.y+axis.direction.z*support.z)/
                (axis_length*support_length))>1.-1e-6;
        });
        if(require_normal_axis&&!aligned) {
            std::string detail="One-plane frame has no axis aligned with support "+
                std::to_string(support.x)+","+std::to_string(support.y)+","+
                std::to_string(support.z);
            for(const auto& axis:axes)detail+=" ["+axis.reference.semantic_key+" "+
                std::to_string(axis.direction.x)+","+
                std::to_string(axis.direction.y)+","+
                std::to_string(axis.direction.z)+"]";
            const auto pending=dialog->pending_value().placement;
            detail+=" rotation "+std::to_string(pending.rotation_x)+","+
                std::to_string(pending.rotation_y)+","+
                std::to_string(pending.rotation_z)+" refs "+
                std::to_string(pending.references.size());
            throw std::runtime_error(detail);
        }
        return expected;
    };
    const auto assign_plane=[&](const kernel::FaceReference& face,
            const char* name,bool require_normal_axis) {
        document::ConstructionReference reference{{},face.owner_id,
            face.semantic_key,0,true};
        reference.picked_position=std::array{700.,-800.,900.};
        check(dialog->set_reference(0,std::move(reference),name),
            "One-plane Feature rejected an oblique plane");flush();
        return verify_plane(face,name,require_normal_axis);
    };
    const auto first=assign_plane(*planes[0],"first oblique plane",true);
    document::ConstructionReference front{{},body+":origin",
        "origin:plane:yz",0,true,"front",true};
    front.orientation_only=true;
    check(dialog->set_reference(3,front,"FRONT plane"),
        "One-plane Feature rejected its orientation plane");flush();
    const auto with_front=current_frame("orientation plane").front().point;
    check(std::hypot(with_front.x-first.x,with_front.y-first.y,
            with_front.z-first.z)<1e-6,
        "Orientation-only plane moved the one-plane Origin");
    const auto second=assign_plane(*planes[1],"replacement oblique plane",false);
    check(std::hypot(second.x-first.x,second.y-first.y,second.z-first.z)>1.,
        "One-plane replacement fixture planes have the same projection");
    const auto preview_placement=dialog->pending_value().placement;
    dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    check(!window.findChild<QWidget*>("featurePropertiesDialog"),
        "One-plane Feature OK did not close Properties");
    run("save");
    auto saved=document::PartDocument::load(file);
    const auto committed=saved.find_container(target.id)->placement;
    auto preview_definition=nlohmann::json(preview_placement);
    const auto committed_definition=nlohmann::json(committed);
    // The explicit calculation may refit the oblique analytic cap by a few
    // ulps. Check the frame numerically, while every authored reference,
    // side, correction, lock and orientation choice must remain exact.
    for(const char* key:{"x","y","z","rotation_x","rotation_y","rotation_z",
            "absolute_rotation_x","absolute_rotation_y","absolute_rotation_z"}) {
        check(std::abs(preview_definition.at(key).get<double>()-
            committed_definition.at(key).get<double>())<1e-9,
            "One-plane confirmation moved its preview frame");
        preview_definition[key]=committed_definition.at(key);
    }
    check(preview_definition==committed_definition,
        "One-plane placement definition was not persisted");
    run("undo");run("save");
    saved=document::PartDocument::load(file);
    check(saved.find_container(target.id)->placement.references.empty(),
        "One-plane placement Undo did not restore the unplaced Feature");
    run("redo");run("save");
    saved=document::PartDocument::load(file);
    check(saved.find_container(target.id)->placement==committed,
        "One-plane placement Redo did not restore the committed frame");
    run("close");
    check(window.open_document_path(QString::fromStdString(file.string())),
        "One-plane persisted fixture cannot reopen");flush();
    run("body.activate",{{"body",body}});
    row=find_row();check(row,"Reopened one-plane Feature tree row missing");
    window.show_tree_item_properties(row);flush();
    dialog=dynamic_cast<PrimitivePropertiesDialog*>(
        window.findChild<QWidget*>("featurePropertiesDialog"));
    check(dialog,"Reopened one-plane Feature editor missing");
    verify_plane(*planes[1],"reopened replacement plane",false);
    dialog->reject();flush();run("close");
}

static void verify_existing_feature_origin_replacement(QApplication& application,
    AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    const auto check=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    auto part=document::PartDocument::create_default();
    auto source_sketch=sketcher::Sketch::create_default();source_sketch.add_circle(0,0,300);
    auto source=document::PartDocument::create_feature_container(source_sketch.id);
    source.feature.sides[0].length=500;
    source.feature.sides[0].draft_angle_degrees=12;
    source_sketch.owner_container_id=source.id;
    auto target_sketch=sketcher::Sketch::create_default();
    // Deliberately open: a failed Modeling result must still replace its live
    // placement/profile presentation instead of retaining the previous frame.
    static_cast<void>(target_sketch.add_segment(-2,-2,2,2));
    auto target=document::PartDocument::create_feature_container(target_sketch.id);
    target.feature.type=document::FeatureType::Sketch;target.name="Existing placement preview";
    target_sketch.owner_container_id=target.id;
    part.history={source,target};part.sketches={source_sketch,target_sketch};
    document::BodyHistoryGraph graph;const auto body=graph.create_body("Origin replacement");
    graph.insert({document::PartHistoryKind::Feature,source.id});
    graph.insert({document::PartHistoryKind::Feature,target.id});part.set_body_history(graph);
    part.resolve_constructions();const kernel::OcctKernel kernel;
    auto calculated=kernel.evaluate_history(part.kernel_operations());
    const auto cylinder=std::ranges::find_if(calculated.back().mesh.original_references.triangle_references,[](const auto& face) {
        return face.surface&&face.surface->kind==kernel::SurfaceGeometry::Kind::Cone;
    });
    check(cylinder!=calculated.back().mesh.original_references.triangle_references.end(),
        "Existing-origin fixture conical placement face missing");
    const auto file=directory/("existing-origin-replacement-"+target.id+".prtz");
    part.save(file,calculated);
    check(window.open_document_path(QString::fromStdString(file.string())),
        "Existing-origin fixture cannot open");flush();
    const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
        const auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",args}}.dump()));
        check(result.ok,"Existing-origin fixture command failed");flush();
    };
    run("body.activate",{{"body",body}});
    auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
    for(QTreeWidgetItemIterator i(tree);*i;++i)
        if((*i)->data(0,Qt::UserRole).toString().toStdString()==target.id&&
           (*i)->data(0,Qt::UserRole+3)=="part-container"){row=*i;break;}
    check(row,"Existing Feature tree row missing");window.show_tree_item_properties(row);flush();
    auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));
    auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());
    check(dialog&&view,"Existing Feature placement editor missing");
    dialog->findChild<QComboBox*>("featureType")->setCurrentIndex(4);flush();
    const auto frame_axes=[&](const std::string& owner) {
        std::vector<kernel::ViewerAxis> result;
        for(const auto* axes:{&view->mesh().axes,&view->transient_context_mesh().axes})
            for(const auto& axis:*axes)
                if(axis.reference.owner_id==owner&&axis.reference.semantic_key.starts_with("origin:axis:"))
                    result.push_back(axis);
        return result;
    };
    const auto verify_single_frame=[&](PrimitivePropertiesDialog* edited,
            const char* phase) {
        const auto pending=edited->pending_value();
        const std::set<std::string> pending_owners{
            pending.id,pending.feature_id,pending.container_origin.id};
        std::vector<kernel::ViewerAxis> axes;
        for(const auto* source:{&view->mesh().axes,
                &view->transient_context_mesh().axes})
            for(const auto& axis:*source)
                if(pending_owners.contains(axis.reference.owner_id)&&
                   axis.reference.semantic_key.starts_with("origin:axis:"))
                    axes.push_back(axis);
        if(axes.size()!=3)throw std::runtime_error(std::string(phase)+
            ": old and pending Feature Origins are both visible");
        check(std::ranges::all_of(axes,[&](const auto& axis) {
            return std::hypot(axis.point.x-axes.front().point.x,
                axis.point.y-axes.front().point.y,
                axis.point.z-axes.front().point.z)<1e-6;
        }),"Feature Origin axes no longer share one current frame");
        std::size_t planes{};
        for(const auto* edges:{&view->mesh().edges,
                &view->transient_context_mesh().edges})
            planes+=std::ranges::count_if(*edges,[&](const auto& edge) {
                return pending_owners.contains(edge.reference.owner_id)&&
                    edge.reference.semantic_key.starts_with("origin:plane:");
            });
        check(planes==3,
            "Feature placement did not publish exactly one complete Origin plane frame");
        std::vector<kernel::ViewerPoint> points;
        for(const auto* source:{&view->mesh().points,&view->transient_context_mesh().points})
            for(const auto& point:*source)
                if(point.always_visible&&point.reference.semantic_key=="point"&&
                   pending_owners.contains(point.reference.owner_id))
                    points.push_back(point);
        if(points.size()!=1) {
            std::string detail="Existing Feature publishes "+std::to_string(points.size())+
                " visible Origin points";
            for(const auto& point:points)detail+=" ["+point.reference.owner_id+":"+
                point.reference.semantic_key+" @ "+std::to_string(point.position.x)+","+
                std::to_string(point.position.y)+","+std::to_string(point.position.z)+"]";
            throw std::runtime_error(detail);
        }
        check(frame_axes(body+":origin").size()==3,
            "Active Body Origin disappeared during Feature placement");
        return axes.front().point;
    };
    check(dialog->set_reference(0,{{},cylinder->owner_id,cylinder->semantic_key,0,true},"Cylinder"),
        "Existing Feature rejected the cylinder reference");flush();
    verify_single_frame(dialog,"first cylinder reference");
    document::ConstructionReference first_plane{{},body+":origin",
        "origin:plane:xy",0,true};
    first_plane.measured_offset=0.0;
    check(dialog->set_reference(1,first_plane,"First plane"),
        "Existing Feature rejected the first plane reference");flush();
    verify_single_frame(dialog,"first plane reference");
    document::ConstructionReference plane{{},body+":origin","origin:plane:yz",0,true};
    plane.measured_offset=253.149;
    check(dialog->set_reference(2,plane,"Second plane"),
        "Existing Feature rejected the second plane reference");flush();
    const auto before_offset_edit=verify_single_frame(
        dialog,"second plane reference");
    const auto before_offset_placement=dialog->pending_value().placement;
    auto* references=dialog->findChild<QTableWidget*>("primitiveReferenceTable");
    auto* offset=qobject_cast<QDoubleSpinBox*>(references->cellWidget(2,3));
    check(offset&&offset->isEnabled()&&!offset->isReadOnly(),
        "Existing Feature second-reference offset is not editable");
    check(dialog->set_inline_parameter_value(
            "placement:reference_offset:2",200.0),
        "View-style placement dimension edit was rejected");
    flush();const auto after_offset_edit=verify_single_frame(
        dialog,"inline-edited second-reference offset");
    const auto after_offset_placement=dialog->pending_value().placement;
    if(!(std::hypot(after_offset_edit.x-before_offset_edit.x,
            after_offset_edit.y-before_offset_edit.y,
            after_offset_edit.z-before_offset_edit.z)>1.0))
        throw std::runtime_error("Edited placement offset did not move the single pending Feature Origin [frame "+
            std::to_string(before_offset_edit.x)+","+std::to_string(before_offset_edit.y)+","+std::to_string(before_offset_edit.z)+" -> "+
            std::to_string(after_offset_edit.x)+","+std::to_string(after_offset_edit.y)+","+std::to_string(after_offset_edit.z)+"] [placement "+
            std::to_string(before_offset_placement.x)+","+std::to_string(before_offset_placement.y)+","+std::to_string(before_offset_placement.z)+" -> "+
            std::to_string(after_offset_placement.x)+","+std::to_string(after_offset_placement.y)+","+std::to_string(after_offset_placement.z)+"]");
    check(std::abs(dialog->pending_value().placement.references[2].offset-200.0)<1e-9,
        "Inline placement dimension did not reach the pending reference");
    dialog->reject();flush();

    // Reproduce the reported creation sequence as well.  The new Feature has
    // an empty owned Sketch and therefore remains incomplete while its first
    // placement references and numeric offset are being entered.  Every edit
    // must replace the previous transient frame; it must never append a second
    // copy of the same pending Feature Origin.
    auto* create=window.findChild<QAction*>("featurePrototypeAction");
    check(create&&create->isEnabled(),"New Feature command is unavailable in the fixture Body");
    create->trigger();flush();
    dialog=dynamic_cast<PrimitivePropertiesDialog*>(
        window.findChild<QWidget*>("featurePropertiesDialog"));
    check(dialog&&dialog->pending_value().feature.type==document::FeatureType::Modeling,
        "New Modeling Feature placement editor missing");
    const auto created_origin=dialog->pending_value().container_origin.id;
    // Confirm through the real View handler: set_reference() alone bypasses
    // the reference-confirmation scene publication that used to freeze a
    // second copy of the lightweight Origin in the base mesh.
    std::optional<QPointF> face_pixel;
    for(int y=12;y<view->height()-12&&!face_pixel;y+=8)
        for(int x=12;x<view->width()-12;x+=8) {
            const QPointF pixel(x,y);
            if(dialog->geometry().contains(view->mapTo(&window,pixel.toPoint())))continue;
            const auto candidates=view->selection_candidates_at(pixel);
            if(!candidates.empty()&&candidates.front().kind==viewer::CandidateKind::Face&&
                    candidates.front().owner_id==cylinder->owner_id&&
                    candidates.front().semantic_key==cylinder->semantic_key) {
                face_pixel=pixel;break;
            }
        }
    check(face_pixel.has_value(),"New Feature has no pickable conical face in the View");
    for(const auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
        QMouseEvent event(type,*face_pixel,QPointF(view->mapToGlobal(face_pixel->toPoint())),
            type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
            type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(view,&event);
    }
    flush();
    check(!dialog->pending_value().placement.references.empty()&&
            dialog->pending_value().placement.references.front().owner_id==cylinder->owner_id&&
            dialog->pending_value().placement.references.front().semantic_key==cylinder->semantic_key,
        "View click did not assign the offered conical face");
    auto previous_origin=verify_single_frame(dialog,"new Feature confirmed face in View");
    for(const double coordinate:{240.,-150.,80.}) {
        check(dialog->set_inline_parameter_value("placement:z",coordinate),
            "New Feature numeric Z placement is not editable");flush();
        const auto point=verify_single_frame(dialog,"new Feature repeated numeric placement");
        // Verify the actual displayed point against the analytic support,
        // independently of the preview generator and tessellation.
        const auto& surface=*cylinder->surface;
        const kernel::Vec3 delta{point.x-surface.origin.x,
            point.y-surface.origin.y,point.z-surface.origin.z};
        const double axial=delta.x*surface.axis.x+delta.y*surface.axis.y+
            delta.z*surface.axis.z;
        const double radial=std::hypot(delta.x-axial*surface.axis.x,
            delta.y-axial*surface.axis.y,delta.z-axial*surface.axis.z);
        check(std::abs(radial-(surface.radius+axial*std::tan(surface.semi_angle)))<1e-6,
            "Live Origin left its conical placement support");
        check(std::hypot(point.x-previous_origin.x,point.y-previous_origin.y,
                point.z-previous_origin.z)>1.,
            "Successive numeric edits did not move the live Origin");
        previous_origin=point;
        check(std::ranges::none_of(view->mesh().axes,[&](const auto& axis) {
            return axis.reference.owner_id==created_origin;
        }),"Lightweight Origin leaked into the base scene");
        std::size_t z_dimensions{};
        for(std::size_t index=0;;++index) {
            viewer::ViewerCandidate candidate;
            candidate.kind=viewer::CandidateKind::Dimension;
            candidate.geometry_index=index;
            const auto dimension=view->dimension_source(candidate);
            if(!dimension)break;
            if(dimension->reference.owner_id==dialog->pending_value().id&&
                    dimension->reference.semantic_key=="parameter:placement:z") {
                ++z_dimensions;
                if(std::abs(dimension->value-point.z)>=1e-7)
                    throw std::runtime_error("Placement Z dimension differs from live placement: expected="+
                        std::to_string(point.z)+" value="+std::to_string(dimension->value)+
                        " requested="+std::to_string(coordinate));
            }
        }
        check(z_dimensions==1,"Live placement must publish exactly one Z dimension");
    }
    check(dialog->set_reference(1,first_plane,"First plane"),
        "New Feature rejected the first plane reference");
    flush();verify_single_frame(dialog,"new Feature first plane reference");
    plane.measured_offset=253.149;
    check(dialog->set_reference(2,plane,"Second plane"),
        "New Feature rejected the second plane reference");
    const auto new_before_offset_edit=verify_single_frame(
        dialog,"new Feature second plane reference");
    check(dialog->set_inline_parameter_value(
            "placement:reference_offset:2",200.0),
        "New Feature placement offset edit was rejected");
    flush();const auto new_after_offset_edit=verify_single_frame(
        dialog,"new Feature inline-edited offset");
    check(std::hypot(new_after_offset_edit.x-new_before_offset_edit.x,
            new_after_offset_edit.y-new_before_offset_edit.y,
            new_after_offset_edit.z-new_before_offset_edit.z)>1.0,
        "New Feature placement offset did not replace the previous Origin frame");
    check(std::abs(dialog->pending_value().placement.references[2].offset-200.0)<1e-9,
        "New Feature inline placement dimension did not reach the pending reference");
    dialog->reject();flush();
    check(frame_axes(created_origin).empty(),
        "Cancelled new Feature left its transient Origin in the View");
    run("close");
}

// Exercises the public action, embedded Sketcher and one real native commit.
static void verify_feature_modeling(QApplication& application, AssemblyWorkspaceWindow& window,
                                   const std::filesystem::path& directory) {
    std::filesystem::create_directories(directory);
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FEATURE_MODELING_ONLY")){window.resize(1366,850);window.show();flush();}
    const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
        const auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",args}}.dump()));
        if(!result.ok)throw std::runtime_error(result.message);
        flush();return result;
    };
    const auto dialog=[&]{return dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));};
    const auto name="feature-ui-model-"+document::PartDocument::create_default().document_id;
    run("new",{{"type","part"},{"name",name}});
    window.findChild<QAction*>("featurePrototypeAction")->trigger();flush();
    check(dialog(),"Feature creation properties missing");
    dialog()->findChild<QDoubleSpinBox*>("featureSideValue0")->setValue(10);
    const auto pending=dialog()->pending_value();
    check(pending.name==QObject::tr("Tažení").toStdString()+" 01" && pending.feature.automatic_name==pending.name,
        "New Feature has no numbered automatic name");
    dialog()->findChild<QPushButton*>("featureSketchButton")->click();flush();
    check(!dialog(),"Feature Sketch action did not enter the editor");
    QEventLoop animation;QTimer::singleShot(950,&animation,&QEventLoop::quit);animation.exec();
    auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());
    check(view,"Feature editor has no View");
    auto camera=view->camera_state();camera[4]=50;camera[5]=camera[6]=0;camera[7]=50;view->set_camera_state(camera);flush();
    auto plane=sketcher::Sketch::create_default();
    const auto local=[&](QPointF p){const auto ray=view->ray_at(p);check(ray.has_value(),"Feature sketch ray missing");const auto hit=plane.intersect_ray(ray->first,ray->second);check(hit.has_value(),"Feature sketch plane not visible");return *hit;};
    const auto a=local({0,0}),b=local({100,0}),c=local({0,100});
    const double ux=(b[0]-a[0])/100,uy=(b[1]-a[1])/100,vx=(c[0]-a[0])/100,vy=(c[1]-a[1])/100,det=ux*vy-uy*vx;
    const auto screen=[&](double x,double y){return QPointF(((x-a[0])*vy-(y-a[1])*vx)/det,(ux*(y-a[1])-uy*(x-a[0]))/det);};
    const auto click=[&](QPointF p) {
        for(const auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,p,QPointF(view->mapToGlobal(p.toPoint())),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(view,&event);flush();
        }
    };
    window.findChild<QAction*>("sketchRectangleAction")->trigger();flush();
    click(screen(5,5));click(screen(15,13));
    window.findChild<QAction*>("finishSketchAction")->trigger();flush();
    check(dialog(),"Feature Sketcher did not return to the same properties");
    check(dialog()->pending_value().id==pending.id && dialog()->pending_value().feature.sides[0].length==10,
        "Feature Sketcher return changed identity or pending length");
    std::cout<<"New Feature rectangle wire edges="<<view->transient_edges().size()<<std::endl;
    check(!view->transient_edges().empty(),"New Feature lost its rectangle extrusion wire after Sketcher return");
    const auto wire_count=view->transient_edges().size();
    const auto preview_revision=run("documents").data;
    for(const double length:{17.,6.,10.}) {
        dialog()->findChild<QDoubleSpinBox*>("featureSideValue0")->setValue(length);flush();
        check(dialog()->pending_value().feature.sides[0].length==length,"Feature preview length is not editable");
        check(view->transient_edges().size()==wire_count,"Successive length edits lost the pending profile wire");
        double minimum=std::numeric_limits<double>::max(),maximum=std::numeric_limits<double>::lowest();
        for(const auto& edge:view->transient_edges())for(const auto& point:edge.points){minimum=std::min(minimum,point.z);maximum=std::max(maximum,point.z);}
        check(std::abs(minimum)<1e-7&&std::abs(maximum-length)<1e-7,"Pending wire does not satisfy the extrusion length");
        check(run("documents").data==preview_revision,"Wire preview changed the committed document");
    }
    dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    check(!dialog(),"Feature OK failed to create a solid from the drawn rectangle");
    run("save");
    const auto path=directory/(name+".prtz");
    std::vector<kernel::BodyResult> bodies;
    auto saved=document::PartDocument::load(path,&bodies);
    check(saved.find_container(pending.id) && saved.find_container(pending.id)->feature_kind==document::FeatureKind::Feature,
        "GUI created the wrong history kind");
    check(!bodies.empty() && std::abs(bodies.back().volume-800)<1e-3,"GUI Feature has incorrect rectangle volume");
    run("undo");run("redo");run("save");
    const auto restored=document::PartDocument::load(path,&bodies);
    check(restored.find_container(pending.id)->feature_id==pending.feature_id && std::abs(bodies.back().volume-800)<1e-3,
        "GUI Feature Undo/Redo lost identity or geometry");
    auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
    for(QTreeWidgetItemIterator i(tree);*i;++i)
        if((*i)->data(0,Qt::UserRole).toString().toStdString()==pending.id && (*i)->data(0,Qt::UserRole+3)=="part-container"){row=*i;break;}
    check(row,"Created Feature is absent from Tree");window.show_tree_item_properties(row);flush();
    check(dialog(),"Created Feature cannot reopen for editing");
    dialog()->findChild<QDoubleSpinBox*>("featureSideValue0")->setValue(17);
    dialog()->reject();flush();run("save");
    saved=document::PartDocument::load(path,&bodies);
    check(saved.find_container(pending.id)->feature.sides[0].length==10 && std::abs(bodies.back().volume-800)<1e-3,
        "Feature Cancel changed the committed definition or geometry");
    const auto tree_row=[&](const std::string& id) {
        QTreeWidgetItem* found{};
        for(QTreeWidgetItemIterator i(tree);*i;++i)
            if((*i)->data(0,Qt::UserRole).toString().toStdString()==id){found=*i;break;}
        check(found,"Feature placement Tree item missing");return found;
    };
    window.show_tree_item_properties(tree_row(pending.id));flush();
    auto* draft=dialog()->findChild<QDoubleSpinBox*>("featureSideDraft0");
    check(draft&&draft->isVisible(),"Extrusion draft field is missing");draft->setValue(3);flush();
    dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!dialog(),"Draft OK did not close properties");run("save");
    saved=document::PartDocument::load(path,&bodies);
    const double slope=std::tan(3*std::numbers::pi/180.),draft_volume=800-1800*slope+4000*slope*slope/3;
    check(saved.find_container(pending.id)->feature.sides[0].draft_angle_degrees==3&&std::abs(bodies.back().volume-draft_volume)<1e-3,
        "GUI draft did not persist the angle and calculated solid");
    view->fit_all();flush();window.grab().save(QString::fromStdString((directory/"feature-draft-ui.png").string()));
    window.show_tree_item_properties(tree_row(pending.id));flush();
    draft=dialog()->findChild<QDoubleSpinBox*>("featureSideDraft0");check(draft->value()==3,"Reopened draft lost its value");
    draft->setValue(-5);dialog()->reject();flush();run("save");
    saved=document::PartDocument::load(path,&bodies);
    check(saved.find_container(pending.id)->feature.sides[0].draft_angle_degrees==3&&std::abs(bodies.back().volume-draft_volume)<1e-3,
        "Draft Cancel changed committed geometry");
    run("undo");run("save");saved=document::PartDocument::load(path,&bodies);
    check(saved.find_container(pending.id)->feature.sides[0].draft_angle_degrees==0&&std::abs(bodies.back().volume-800)<1e-3,
        "Draft Undo did not restore the original extrusion");
    window.show_tree_item_properties(tree_row(pending.id));flush();
    auto* reference_table=dialog()->findChild<QTableWidget*>("primitiveReferenceTable");
    check(reference_table&&reference_table->rowCount()>0,"Feature has no shared reference entry");
    auto* item=reference_table->item(0,1);check(item,"Feature reference field missing");
    auto* entry=reference_table->viewport();
    const QPointF at(reference_table->visualItemRect(item).center());
    for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
        QMouseEvent event(type,at,QPointF(entry->mapToGlobal(at.toPoint())),Qt::LeftButton,
            type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(entry,&event);
    }
    flush();
    auto* origin=tree_row(saved.body_owner_for_object(pending.id)->origin().id);
    for(auto* parent=origin->parent();parent;parent=parent->parent())parent->setExpanded(true);
    tree->scrollToItem(origin);flush();
    const QPointF position(tree->visualItemRect(origin).center());
    for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
        QMouseEvent event(type,position,QPointF(tree->viewport()->mapToGlobal(position.toPoint())),Qt::LeftButton,
            type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(tree->viewport(),&event);
    }
    flush();
    check(dialog()->pending_value().placement.references.size()>=3,"Feature whole-Origin entry failed");
    check(dialog()->set_inline_parameter_value("placement:reference_offset:0",4),"Feature reference offset is not editable");
    flush();const auto placement=dialog()->pending_value().placement;
    dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    check(!dialog(),"Feature placed OK failed");run("save");
    saved=document::PartDocument::load(path,&bodies);
    check(saved.find_container(pending.id)->placement==placement,"Feature reference placement was not persisted");
    check(std::abs(bodies.back().volume-800)<1e-3,"Feature placement changed its volume");
    window.show_tree_item_properties(tree_row(pending.id));flush();
    check(dialog()->pending_value().placement.references==placement.references,"Feature reopen lost Origin references");
    dialog()->set_inline_parameter_value("placement:reference_offset:0",9);dialog()->reject();flush();run("save");
    saved=document::PartDocument::load(path,&bodies);
    check(saved.find_container(pending.id)->placement==placement,"Feature reference Cancel changed placement");
    window.show_parameter_dimensions(pending.id);flush();
    check(std::ranges::any_of(view->mesh().dimensions,[&](const auto& d){return d.reference.owner_id==pending.id&&d.reference.semantic_key=="parameter:side0_length";}),
        "Feature length dimension missing outside Properties");
    const auto draft_dimension=std::ranges::find_if(view->mesh().dimensions,[&](const auto& d){
        return d.reference.owner_id==pending.id&&d.reference.semantic_key=="parameter:side0_draft_angle";
    });
    check(draft_dimension==view->mesh().dimensions.end(),
        "Zero draft must not have a View annotation outside Properties");
    auto feature=*saved.find_container(pending.id);
    const auto& profile=*std::ranges::find(saved.sketches,feature.feature.sketch_id,&sketcher::Sketch::id);
    {
        auto axis = feature;
        axis.feature.type = document::FeatureType::Axis;
        for (const double offset : {-12., -0., 0., 12.}) {
            axis.feature.profile_plane_offset = offset;
            const auto cues = workspace_detail::feature_view_cues(axis, profile);
            const auto dimension = std::ranges::find_if(cues.dimensions.dimensions, [](const auto& value) {
                return value.reference.semantic_key == "parameter:profile_offset";
            });
            check(offset == 0 ? dimension == cues.dimensions.dimensions.end()
                : dimension != cues.dimensions.dimensions.end() && dimension->value == offset,
                "Axis offset cue lost its signed value or showed a zero");
        }
    }
    for(double angle:{-7.5,0.,-0.,5.}) {
        feature.feature.sides[0].draft_angle_degrees=angle;
        feature.feature.sides[1]=feature.feature.sides[0];
        feature.feature.symmetric=false;
        const auto cues=workspace_detail::feature_view_cues(feature,profile);
        for(int side=0;side<2;++side) {
            const auto key="parameter:side"+std::to_string(side)+"_draft_angle";
            const auto found=std::ranges::find_if(cues.dimensions.dimensions,[&](const auto& d){return d.reference.semantic_key==key;});
            if(angle==0) {
                check(found==cues.dimensions.dimensions.end(),"Zero draft annotation was not hidden");
                continue;
            }
            check(found!=cues.dimensions.dimensions.end()&&found->value==angle&&found->sweep_degrees==angle,
                "Draft annotation lost the signed angle or extrusion side");
            const auto a=kernel::dimension_unit(kernel::dimension_sub(found->line_first,found->witness_first));
            const auto b=kernel::dimension_unit(kernel::dimension_sub(found->line_second,found->witness_first));
            check(std::abs(kernel::dimension_dot(a,b)-std::cos(angle*std::numbers::pi/180.))<1e-9,
                "Draft annotation rays do not measure the authored angle");
            bool anchored=false;
            for(const auto& edge:profile.viewer_mesh().edges)if(!edge.construction)
                for(std::size_t i=1;i<edge.points.size();++i) {
                    const auto middle=kernel::dimension_scale(kernel::dimension_add(edge.points[i-1],edge.points[i]),.5);
                    if(kernel::dimension_dot(kernel::dimension_sub(middle,found->witness_first),
                                            kernel::dimension_sub(middle,found->witness_first))>1e-12)continue;
                    const auto tangent=kernel::dimension_unit(kernel::dimension_sub(edge.points[i],edge.points[i-1]));
                    anchored=std::abs(std::abs(kernel::dimension_dot(tangent,found->plane_normal))-1)<1e-9;
                }
            check(anchored,"Draft dimension is not attached perpendicular to a profile edge");
        }
    }
    const auto helper=[&](const auto& definition,const char* key) {
        const auto cues=workspace_detail::feature_view_cues(definition,profile);
        std::optional<kernel::ViewerDimension> result;
        for(const auto& value:cues.dimensions.dimensions)if(value.reference.semantic_key==key)result=value;
        return result;
    };
    for(const auto result_type:{document::ProfileResultType::Solid,document::ProfileResultType::Surface,document::ProfileResultType::Thin})
    for(double thickness:{0.,5.,1e-13}) {
        feature.feature.result_type=result_type;feature.feature.thin_thickness=thickness;
        const auto value=helper(feature,"parameter:thin_thickness");
        const bool visible=result_type==document::ProfileResultType::Thin&&thickness!=0.;
        check(value.has_value()==visible,"Thin thickness annotation visibility differs from the authored result");
        if(value)check(value->label_only&&value->unit_suffix=="mm"&&value->value==thickness,"Thin thickness lost its numeric value/unit/binding");
    }
    for(bool angular:{false,true})for(double correction:{0.,-0.,2.,-2.,1e-13}) {
        auto& side=feature.feature.sides[0];side.operation=angular?document::FeatureSideOperation::Revolution:document::FeatureSideOperation::Extrusion;
        side.extrusion_extent=document::EndCondition::UpTo;side.rotation_extent=document::FeatureRotationExtent::UpTo;
        side.up_to.length_correction=side.up_to.angle_correction_degrees=correction;
        const auto key=angular?"parameter:side0_up_to_angle_correction":"parameter:side0_up_to_length_correction";
        const auto value=helper(feature,key);check(value.has_value()==(correction!=0.),"Zero Up To correction is visible or a nonzero correction is hidden");
        if(value)check(value->label_only&&value->value==correction&&value->unit_suffix==(angular?"°":"mm"),"Up To helper changed its units or signed value");
        check(!saved.dimension_identifiers.identifier(feature.id,key).empty(),"Hidden zero correction lost its parameter identifier");
    }
}

// Work-plane display must be independent of whether a body profile exists yet.
static void verify_feature_empty_preview(QApplication& application, AssemblyWorkspaceWindow& window,
                                        const std::filesystem::path& directory) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
        const auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",args}}.dump()));
        if(!result.ok)throw std::runtime_error(result.message);
        flush();return result;
    };
    const auto dialog=[&]{return dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));};
    const auto name="feature-empty-ui-"+document::PartDocument::create_default().document_id;
    run("new",{{"type","part"},{"name",name}});
    auto* action=window.findChild<QAction*>("featurePrototypeAction");
    action->trigger();flush();check(dialog(),"Empty Feature properties missing");
    const auto pending=dialog()->pending_value();
    auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());
    check(view,"Empty Feature View missing");
    auto* plane=dialog()->findChild<QComboBox*>("featureProfilePlane");
    auto* offset=dialog()->findChild<QDoubleSpinBox*>("featureProfileOffset");
    check(plane&&offset,"Feature work-plane controls missing");
    const auto check_plane=[&](int axis,double value) {
        const kernel::ViewerEdge* border{};
        // A private empty profile uses the transient context channel while
        // keeping the calculated base scene intact.
        for(const auto* mesh:{&view->mesh(),&view->transient_context_mesh()})
            for(const auto& edge:mesh->edges)
                if(edge.reference.owner_id==pending.feature_id&&edge.reference.semantic_key=="border")border=&edge;
        check(border&&border->points.size()==5,"Empty Feature has no offset-plane border");
        for(const auto& point:border->points) {
            const double coordinate=axis==0?point.z:axis==1?point.y:point.x;
            check(std::abs(coordinate-value)<1e-7,"Feature plane/offset preview is stale before entering Sketcher");
        }
    };
    for(const double value:{3.5,-2.75,0.0}) {
        offset->setValue(value);flush();
        for(const int axis:{0,1,2,0}) {
            plane->setCurrentIndex(plane->findData(axis));flush();check_plane(axis,value);
        }
    }
    plane->setCurrentIndex(plane->findData(2));offset->setValue(-4);flush();check_plane(2,-4);
    window.grab().save(QString::fromStdString((directory/"feature-empty-plane-ui.png").string()));
    auto* add=dialog()->findChild<QPushButton*>("featureAdd");
    auto* cut=dialog()->findChild<QPushButton*>("featureSubtract");
    check(add->isChecked(),"New Feature must initially add material");
    add->click();dialog()->findChild<QCheckBox*>("featureOriginAxis")->setChecked(true);flush();
    check(!add->isChecked()&&!cut->isChecked()&&dialog()->pending_value().feature.sketch_only(),"Cannot choose origin axis without material");
    check_plane(2,-4);
    dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
    check(!dialog(),"Axis-only Feature OK incorrectly requires a closed profile");
    run("save");
    const auto path=directory/(name+".prtz");
    std::vector<kernel::BodyResult> bodies;
    auto saved=document::PartDocument::load(path,&bodies);
    const auto* feature=saved.find_container(pending.id);
    check(feature&&feature->feature.sketch_only()&&feature->feature.origin_centerline,"Axis-only Feature flags were not saved");
    check(!bodies.empty()&&std::abs(bodies.back().volume)<1e-10,"Axis-only Feature fabricated a solid");
    check(std::ranges::any_of(bodies.back().mesh.original_references.points,[](const auto& point){
        return point.reference.semantic_key.find("centerline:from:origin:")!=std::string::npos;
    }),"Axis-only Feature lost its origin references");
    check(saved.sketches.size()==1&&saved.sketches.front().plane==sketcher::SketchPlane::YZ&&
        !saved.sketches.front().plane_auto&&saved.sketches.front().plane_offset==-4,"Feature lost its work-plane choice on OK");
    run("undo");run("save");check(!document::PartDocument::load(path).find_container(pending.id),"Axis-only Feature Undo failed");
    run("redo");run("save");saved=document::PartDocument::load(path,&bodies);
    check(saved.find_container(pending.id)&&saved.find_container(pending.id)->feature.sketch_only(),"Axis-only Feature Redo failed");
    auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
    for(QTreeWidgetItemIterator it(tree);*it;++it)
        if((*it)->data(0,Qt::UserRole).toString().toStdString()==pending.id&&(*it)->data(0,Qt::UserRole+3)=="part-container"){row=*it;break;}
    check(row,"Axis-only Feature missing from Tree");window.show_tree_item_properties(row);flush();
    check(dialog(),"Axis-only Feature cannot reopen");
    add=dialog()->findChild<QPushButton*>("featureAdd");cut=dialog()->findChild<QPushButton*>("featureSubtract");
    check(!add->isChecked()&&!cut->isChecked()&&add->isEnabled()&&cut->isEnabled(),"Reopened axis-only Feature forces a material operation");
    add->click();check(!dialog()->pending_value().feature.sketch_only(),"Reopened Feature cannot re-enable material");
    dialog()->findChild<QComboBox*>("featureProfilePlane")->setCurrentIndex(0);
    dialog()->reject();flush();run("save");
    const auto cancelled=document::PartDocument::load(path);
    check(cancelled.find_container(pending.id)->feature==saved.find_container(pending.id)->feature&&
        cancelled.sketches.front().serialized()==saved.sketches.front().serialized(),"Cancel changed axis-only Feature or plane");
}

// Exercise an actual native axis/sketch through Properties, Sketcher and file cycles.
static void verify_feature_sketch_visibility(QApplication& application, AssemblyWorkspaceWindow& window,
                                            const std::filesystem::path& directory) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
        const auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",args}}.dump()));
        if(!result.ok)throw std::runtime_error(result.message);
        flush();return result;
    };
    const auto dialog=[&]{return dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));};
    auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());
    auto* tree=window.findChild<QTreeWidget*>("documentTree");
    auto* fit=window.findChild<QAction*>("fitViewAction");
    check(view&&tree&&fit,"Feature visibility controls missing");
    const bool type_transition_only=
        qEnvironmentVariableIsSet("ZIMA_VERIFY_FEATURE_TYPE_TRANSITION_ONLY");
    if(type_transition_only){window.resize(1366,850);window.show();flush();}
    for(const bool axis_only:{true,false}) {
        if(type_transition_only&&axis_only)continue;
        auto part=document::PartDocument::create_default();
        auto sketch=sketcher::Sketch::create_default();
        auto feature=document::PartDocument::create_feature_container(sketch.id);
        feature.name=QObject::tr("Tažení").toStdString()+" 001";feature.feature.automatic_name=feature.name;
        feature.feature.sides[0].operation=document::FeatureSideOperation::None;
        sketch.owner_container_id=feature.id;
        const auto axis=sketch.add_segment(120,70,240,70);sketch.set_segment_centerline(axis,true);
        sketch.set_geometry_visible_in_3d(axis,true);
        const auto hidden=sketch.add_segment(120,100,240,100);sketch.set_segment_centerline(hidden,true);
        sketch.set_geometry_visible_in_3d(hidden,false);
        std::vector<std::string> curves{axis};
        if(!axis_only) {
            const auto rectangle=sketch.add_rectangle(140,80,200,130);
            curves.insert(curves.end(),rectangle.begin(),rectangle.end());
        }
        part.history={feature};part.sketches={sketch};
        document::BodyHistoryGraph graph;const auto body=graph.create_body("Feature wire");
        graph.insert({document::PartHistoryKind::Feature,feature.id});part.set_body_history(graph);part.resolve_constructions();
        const kernel::OcctKernel kernel;
        const auto path=directory/(std::string(axis_only?"feature-axis-cycle-":"feature-sketch-cycle-")+feature.id+".prtz");
        part.save(path,kernel.evaluate_history(part.kernel_operations()));
        check(window.open_document_path(QString::fromStdString(path.string())),"Feature wire fixture cannot open");flush();
        run("body.activate",{{"body",body}});
        const auto original=document::PartDocument::load(path).sketches.front().serialized();
        const auto expect=[&](bool editing_sketch=false,double offset=0.) {
            for(const auto& id:curves) {
                const auto& edges=view->mesh().edges;
                const auto count=std::ranges::count_if(edges,[&](const auto& edge){return edge.reference.owner_id==sketch.id&&edge.reference.semantic_key=="segment:"+id;});
                check(count==1,"Feature axis/sketch is missing or duplicated during an editing transition");
                const auto& edge=*std::ranges::find_if(edges,[&](const auto& item){return item.reference.owner_id==sketch.id&&item.reference.semantic_key=="segment:"+id;});
                check(edge.points.size()==2&&!edge.infinite,"Feature wire lost finite endpoints");
                if(id==axis)check(edge.dash_dot,"Feature axis lost its role during an editing transition");
                for(const auto& point:edge.points)check(std::abs(point.z-offset)<1e-7,"Feature wire uses a stale work plane");
            }
            const auto hidden_count=std::ranges::count_if(view->mesh().edges,[&](const auto& edge){return edge.reference.owner_id==sketch.id&&edge.reference.semantic_key=="segment:"+hidden;});
            check(hidden_count==(editing_sketch?1:0),"Feature wire ignored its 3D visibility flag");
        };
        const auto fit_wire=[&] {
            auto camera=view->camera_state();camera[0]=1;camera[1]=camera[2]=camera[3]=0;
            camera[4]=.1f;camera[5]=500;camera[6]=-350;view->set_camera_state(camera);flush();
            fit->trigger();flush();const auto first=view->camera_state();
            check(first[4]>10&&first[4]<1000&&first[5]==0&&first[6]==0,"Fit View cannot frame an axis-only/sketch-only Feature");
            for(int repeat=0;repeat<3;++repeat){fit->trigger();flush();check(view->camera_state()==first,"Repeated Fit View changes the axis/sketch framing");}
            const auto upper=view->ray_at({0,0}),right=view->ray_at({double(view->width()),0}),lower=view->ray_at({0,double(view->height())});
            check(upper&&right&&lower,"Fit View rays missing");
            const double width=right->first.x-upper->first.x,height=lower->first.y-upper->first.y;
            check(std::abs(width)>1e-8&&std::abs(height)>1e-8,"Fit View has degenerate bounds");
            for(const auto& edge:view->mesh().edges)if(edge.reference.owner_id==sketch.id)
                for(const auto& point:edge.points) {
                    const double x=(point.x-upper->first.x)/width,y=(point.y-upper->first.y)/height;
                    check(x>.01&&x<.99&&y>.01&&y<.99,"Fit View clips the finite axis or sketch");
                }
        };
        const auto open_properties=[&] {
            QTreeWidgetItem* row{};
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==feature.id&&(*it)->data(0,Qt::UserRole+3)=="part-container"){row=*it;break;}
            check(row,"Feature wire row missing");window.show_tree_item_properties(row);flush();check(dialog(),"Feature wire properties missing");
        };
        expect();fit_wire();
        {
            QTreeWidgetItem* child{};
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==sketch.id &&
                (*it)->data(0,Qt::UserRole+3)=="part-sketch") {child=*it;break;}
            check(child,"Owned Sketch child missing");window.show_tree_item_properties(child);flush();
            auto* finish=window.findChild<QAction*>("finishSketchAction");
            check(finish&&finish->isEnabled(),"Owned Sketch tree entry did not enter its owner's Sketcher");
            finish->trigger();flush();check(dialog(),"Owned Sketch did not return to Feature properties");
            dialog()->reject();flush();run("save");
            check(document::PartDocument::load(path).sketches.front().serialized()==original,"Owned Sketch Cancel changed the saved profile");
            QEventLoop restore;QTimer::singleShot(950,&restore,&QEventLoop::quit);restore.exec();flush();
        }
        if(!axis_only) {
            const std::vector<int> types=type_transition_only?
                std::vector<int>{3}:std::vector<int>{0,1,2,3,4};
            for(int type:types) {
                open_properties();
                const auto inactive=dialog()->pending_value().feature;
                auto* selector=dialog()->findChild<QComboBox*>("featureType");
                check(selector&&selector->count()==10&&
                    selector->findData(static_cast<int>(document::FeatureType::Wrapping))>=0,
                    "Feature type selector is missing its complete current type set");
                selector->setCurrentIndex(type);flush();
                const auto pending=dialog()->pending_value();
                check(std::ranges::count_if(view->mesh().axes,[&](const auto& axis){return axis.reference.owner_id==pending.container_origin.id;})>=3,
                    "A Feature type omitted its full editing Origin");
                const char* prefixes[]={"Bod","Osa","Rovina","Skica","Tažení"};
                check(pending.name==QObject::tr(prefixes[type]).toStdString()+" 01" && pending.feature.automatic_name==pending.name,
                    "GUI type switch did not update its automatic name");
                check(pending.feature.sides==inactive.sides&&pending.feature.origin_centerline==inactive.origin_centerline&&
                      pending.feature.centroid_centerline==inactive.centroid_centerline&&
                      pending.feature.individual_centroid_centerlines==inactive.individual_centroid_centerlines,
                      "Type switch discarded inactive settings");
                check(dialog()->findChild<QGroupBox*>("featurePlaneGroup")->isVisible()==(type>=1),"Wrong work-plane/direction controls for Feature type");
                check(dialog()->findChild<QGroupBox*>("featureSketchGroup")->isVisible()==(type>=3),"Wrong Sketch controls for Feature type");
                check(dialog()->findChild<QGroupBox*>("featureResultGroup")->isVisible()==(type==4),"Wrong modeling controls for Feature type");
                check(dialog()->findChild<QCheckBox*>("featureOriginAxis")->isVisible()==(type==4)&&
                      dialog()->findChild<QCheckBox*>("featureCentroidAxis")->isVisible()==(type==4)&&
                      dialog()->findChild<QCheckBox*>("featureIndividualCentroidAxes")->isVisible()==(type==4),
                      "Datum type exposes optional path checkboxes");
                if(!type_transition_only)
                    check(dialog()->findChild<QCheckBox*>("featureSymmetric")->isVisible()==(type==1||type==4),"Wrong symmetry control for Feature type");
                const auto source_count=std::ranges::count_if(view->mesh().edges,[&](const auto& edge){return edge.reference.owner_id==sketch.id;});
                check((source_count>0)==(type>=3),"Feature type published the wrong source geometry");
                const auto point_owner=type<2 ? feature.id : pending.container_origin.id;
                const auto point=std::ranges::find_if(view->mesh().points,[&](const auto& p){
                    return p.reference.owner_id==point_owner&&
                        p.reference.semantic_key=="point";
                });
                check(point!=view->mesh().points.end()&&point->label==pending.name,"Feature name is missing at its origin");
                if(type==4) {
                    const auto* thin=dialog()->findChild<QComboBox*>("featureThinSide");
                    const auto* symmetric=dialog()->findChild<QCheckBox*>("featureSymmetric");
                    check(thin->mapTo(dialog(),QPoint(0,thin->height())).y()<=symmetric->mapTo(dialog(),QPoint()).y(),
                        "Result controls overlap the symmetry row");
                }
                if(type_transition_only&&type==3) {
                    dialog()->findChild<QPushButton*>("featureSketchButton")->click();flush();
                    QEventLoop animation;QTimer::singleShot(950,&animation,&QEventLoop::quit);animation.exec();
                    check(!dialog(),"Feature-to-Sketch transition did not enter Sketcher");
                    window.findChild<QAction*>("finishSketchAction")->trigger();flush();
                    check(dialog()&&dialog()->findChild<QComboBox*>("featureType")->currentIndex()==3,
                        "Feature-to-Sketch transition did not return to Sketch Properties");
                }
                window.grab().save(QString::fromStdString((directory/("feature-type-"+std::to_string(type)+"-ui.png")).string()));
                dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!dialog(),"Feature type cannot commit");
                run("save");const auto saved=document::PartDocument::load(path);
                check(saved.find_container(feature.id)->name==pending.name && saved.find_container(feature.id)->feature.automatic_name==pending.name,
                    "Save lost automatic Feature name");
                const char* icons[]={"point","axis","plane","sketch","sketch"};
                QTreeWidgetItem* typed_row{};
                for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==feature.id&&(*it)->data(0,Qt::UserRole+3)=="part-container"){typed_row=*it;break;}
                check(typed_row&&typed_row->text(0).contains(QString::fromStdString(pending.name)),"Tree did not update the Feature name");
                check(!typed_row->data(0,missing_reference_role).toBool(),
                    "Valid Feature-to-Sketch transition is red as unresolved in Tree");
                int sketch_rows=0,result_rows=0;
                for(int child=0;child<typed_row->childCount();++child) {
                    const auto role=typed_row->child(child)->data(0,Qt::UserRole+3).toString();
                    sketch_rows+=role=="part-sketch";
                    result_rows+=role=="part-container-entity";
                }
                check(sketch_rows==(type>=3?1:0)&&result_rows==(type>=3?0:1),
                    "Feature tree exposes an unused Sketch or duplicate Sketch result");
                check(typed_row->icon(0).pixmap(24,24).toImage()==resource_icon(icons[type]).pixmap(24,24).toImage(),
                    "Tree did not update its type-specific icon");
                check(static_cast<int>(saved.find_container(feature.id)->feature.type)==type&&
                    saved.find_container(feature.id)->placement.reference_valid&&
                    saved.sketches.front().serialized()==original,
                    "Type commit changed the owned Sketch or lost the selected type");
                run("undo");run("redo");run("save");
                check(static_cast<int>(document::PartDocument::load(path).find_container(feature.id)->feature.type)==type,"Type Undo/Redo failed");
                open_properties();check(dialog()->findChild<QComboBox*>("featureType")->currentIndex()==type,"Reopening lost Feature type");
                dialog()->findChild<QComboBox*>("featureType")->setCurrentIndex((type+1)%5);dialog()->reject();flush();run("save");
                check(static_cast<int>(document::PartDocument::load(path).find_container(feature.id)->feature.type)==type,"Cancel committed Feature type");
            }
        }
        if(type_transition_only)return;
        for(int cycle=0;cycle<3;++cycle) {
            open_properties();expect();fit_wire();
            auto* add=dialog()->findChild<QPushButton*>("featureAdd");
            check(add&&!add->isChecked(),"Sketch-only Feature reopened with Add enabled");
            add->click();flush();expect();
            check(!dialog()->pending_value().feature.sketch_only(),"Feature cannot enable a material operation");
            add->click();flush();expect();fit_wire();
            check(dialog()->pending_value().feature.sketch_only(),"Feature cannot return to sketch-only mode");
            dialog()->findChild<QDoubleSpinBox*>("featureProfileOffset")->setValue(7);flush();expect(false,7);
            dialog()->findChild<QDoubleSpinBox*>("featureProfileOffset")->setValue(0);flush();expect();
            dialog()->findChild<QPushButton*>("featureSketchButton")->click();flush();
            QEventLoop animation;QTimer::singleShot(950,&animation,&QEventLoop::quit);animation.exec();
            check(!dialog(),"Feature Sketcher entry failed");expect(true);fit_wire();
            window.findChild<QAction*>("finishSketchAction")->trigger();flush();check(dialog(),"Feature Sketcher return failed");expect();fit_wire();
            if(cycle==1)dialog()->reject();else dialog()->buttons()->button(QDialogButtonBox::Ok)->click();
            flush();check(!dialog(),"Feature wire properties did not close");expect();fit_wire();run("save");
            const auto saved=document::PartDocument::load(path);
            check(saved.sketches.front().serialized()==original,"Feature round trip changed native sketch geometry, IDs or flags");
        }
        window.grab().save(QString::fromStdString((directory/(axis_only?"feature-axis-cycle-ui.png":"feature-sketch-cycle-ui.png")).string()));
        run("close");check(window.open_document_path(QString::fromStdString(path.string())),"Feature wire cannot reopen from disk");flush();
        run("body.activate",{{"body",body}});expect();fit_wire();open_properties();expect();dialog()->reject();flush();expect();
    }
}

static void verify_sketch_context_conversion(QApplication& application, AssemblyWorkspaceWindow& window,
                                            const std::filesystem::path& directory) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
        const auto result=window.execute_console_command(QString::fromStdString(commands::Json{{"command",command},{"arguments",args}}.dump()));
        if(!result.ok)throw std::runtime_error(result.message);flush();
    };
    for(const auto operation:{document::FeatureSideOperation::Extrusion,document::FeatureSideOperation::Revolution,document::FeatureSideOperation::Twist}) {
        const bool rotation=operation==document::FeatureSideOperation::Revolution;
        const bool twist=operation==document::FeatureSideOperation::Twist;
        auto part=document::PartDocument::create_default();auto sketch=sketcher::Sketch::create_default();
        auto feature=document::PartDocument::create_feature_container(sketch.id);feature.feature.type=document::FeatureType::Sketch;
        feature.name="Authored profile";sketch.owner_container_id=feature.id;
        sketch.add_rectangle(10,10,30,30);const auto axis=sketch.add_segment(0,0,0,50);sketch.set_segment_centerline(axis,true);feature.feature.axis_segment_id=axis;
        part.history={feature};part.sketches={sketch};document::BodyHistoryGraph graph;const auto body=graph.create_body("Body");
        graph.insert({document::PartHistoryKind::Feature,feature.id});part.set_body_history(graph);part.resolve_constructions();
        const auto path=directory/(std::string(twist?"context-twist-":rotation?"context-rotation-":"context-extrusion-")+feature.id+".prtz");
        kernel::OcctKernel kernel;part.save(path,kernel.evaluate_history(part.kernel_operations()));
        check(window.open_document_path(QString::fromStdString(path.string())),"Context fixture failed to open");flush();run("body.activate",{{"body",body}});
        const auto open=[&](bool from_view=false) {
            auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row{};
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==feature.id&&(*it)->data(0,Qt::UserRole+3)=="part-container"){row=*it;break;}
            check(row,"Sketch Feature context row missing");for(auto* parent=row->parent();parent;parent=parent->parent())parent->setExpanded(true);
            tree->setCurrentItem(row);tree->scrollToItem(row);flush();bool found=false,wire_visibility=false;
            auto* canvas=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));std::optional<QPoint> hit;
            if(from_view) {
                canvas->set_standard_view(viewer::StandardView::Isometric);canvas->fit_all();flush();
                QEventLoop settle;QTimer::singleShot(950,&settle,&QEventLoop::quit);settle.exec();
                for(int y=10;y<canvas->height()-10&&!hit;y+=3)for(int x=10;x<canvas->width()-10&&!hit;x+=3) {
                    const auto candidates=canvas->selection_candidates_at(QPointF(x,y));
                    if(!candidates.empty()&&candidates.front().owner_id==feature.id)hit=QPoint(x,y);
                }
                check(hit.has_value(),"Sketch context has no selectable View target");
                for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                    QMouseEvent event(type,QPointF(*hit),QPointF(canvas->mapToGlobal(*hit)),Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(canvas,&event);flush();
                }
            }
            QTimer::singleShot(0,&window,[&]{
                auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
                wire_visibility=std::ranges::any_of(menu->actions(),[](const auto* action){return action->objectName()=="surfaceWireVisibilityAction";});
                for(auto* action:menu->actions())if(action->text()==QObject::tr(twist?"Krut":rotation?"Rotace":"Tažení")) {
                    found=true;menu->setActiveAction(action);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);return;
                }menu->close();
            });
            if(from_view) {
                QMouseEvent event(QEvent::MouseButtonPress,QPointF(*hit),QPointF(canvas->mapToGlobal(*hit)),Qt::RightButton,Qt::RightButton,Qt::NoModifier);
                QApplication::sendEvent(canvas,&event);
            }else tree->customContextMenuRequested(tree->visualItemRect(row).center());
            flush();check(found,"Sketch conversion shortcut missing");
            check(wire_visibility,"Standalone Sketch context lost its wire visibility action");
            auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));
            check(dialog&&dialog->pending_value().id==feature.id,"Shortcut did not edit the same Feature");
            const auto pending=dialog->pending_value();check(pending.feature.type==document::FeatureType::Modeling&&pending.feature.sketch_id==sketch.id,"Shortcut lost type or Sketch identity");
            check(pending.feature.sides[0].operation==operation,"Shortcut chose incorrect operation");
            return dialog;
        };
        open()->reject();flush();run("save");check(document::PartDocument::load(path).find_container(feature.id)->feature==feature.feature,"Shortcut Cancel modified Feature");
        open(true)->reject();flush();run("save");check(document::PartDocument::load(path).find_container(feature.id)->feature==feature.feature,"View shortcut Cancel modified Feature");
        open()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();run("save");
        auto saved=document::PartDocument::load(path);check(saved.history.size()==1&&saved.find_container(feature.id)->feature.type==document::FeatureType::Modeling&&saved.find_container(feature.id)->name==feature.name,"Shortcut commit replaced identity or authored name");
        check(saved.sketches.front().id==sketch.id,"Shortcut commit replaced Sketch");
        auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* result_row{};
        for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==feature.id&&
            (*it)->data(0,Qt::UserRole+3)=="part-container"){result_row=*it;break;}
        check(result_row,"Converted Feature context row missing");
        for(auto* parent=result_row->parent();parent;parent=parent->parent())parent->setExpanded(true);
        tree->scrollToItem(result_row);flush();bool menu_opened=false,wire_visibility=false;
        QTimer::singleShot(0,&window,[&] {
            auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
            menu_opened=true;wire_visibility=std::ranges::any_of(menu->actions(),[](const auto* action){return action->objectName()=="surfaceWireVisibilityAction";});
            menu->close();
        });
        tree->customContextMenuRequested(tree->visualItemRect(result_row).center());flush();
        check(menu_opened&&!wire_visibility,"Extrusion/Revolution context offers ineffective Sketch-wire Show/Hide");
        run("undo");run("save");check(document::PartDocument::load(path).find_container(feature.id)->feature.type==document::FeatureType::Sketch,"Shortcut Undo failed");
        run("redo");run("save");check(document::PartDocument::load(path).find_container(feature.id)->feature.type==document::FeatureType::Modeling,"Shortcut Redo failed");
    }
}
