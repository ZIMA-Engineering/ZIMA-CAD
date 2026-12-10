void verify_assembly_reference_scene(QApplication& application,
        zima::app::AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    using namespace zima;
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
        const auto result=window.execute_console_command(QString::fromStdString(commands::Json{
            {"command",command},{"arguments",std::move(args)}}.dump()));
        if(!result.ok)throw std::runtime_error(std::string(command)+": "+result.message);
        flush();return result.data;
    };
    run("new",{{"type","part"},{"name","reference-scene-source"}});
    test::gui_rectangular_profile(window,10,20,30);
    const auto source=run("context").at("active_document").get<std::string>();run("save");
    run("new",{{"type","assembly"},{"name","reference-scene"}});
    run("component.insert",{{"source",source}});
    auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));
    check(view,"Reference scene View missing");view->fit_all();flush();
    const auto paint=[&]{flush();check(!view->grabFramebuffer().isNull(),"Reference scene frame missing");flush();};
    const auto packet=[&]{kernel::BodyResult value;value.mesh=view->mesh();return document::serialize_body_result(value,false);};
    const auto click=[&](QWidget* target,QPointF pixel,Qt::MouseButton button) {
        for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,pixel,QPointF(target->mapToGlobal(pixel.toPoint())),button,
                type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(target,&event);flush();
        }
    };
    paint();const auto initial=packet();const auto calls=kernel::body_calculation_count.load();
    std::string committed_id;
    for(int cycle=0;cycle<3;++cycle) {
        const auto documents=run("documents");const auto camera=view->camera_state();
        const auto base=view->base_mesh_revision();
        window.findChild<QAction*>("featureShortcut2Action")->trigger();paint();
        auto* dialog=dynamic_cast<app::PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));
        check(dialog&&dialog->isVisible(),"Reference scene Plane editor missing");
        auto* table=dialog->findChild<QTableWidget*>("primitiveReferenceTable");
        check(table&&table->item(0,1),"Reference scene placement field missing");
        const auto pick=[&](const std::string& previous) {
            click(table->viewport(),table->visualItemRect(table->item(0,1)).center(),Qt::LeftButton);
            std::optional<QPointF> pixel;std::optional<viewer::ViewerCandidate> selected;
            kernel::Vec3 expected{};
            for(int y=8;y<view->height()&&!selected;y+=6)for(int x=8;x<view->width()&&!selected;x+=6) {
                for(const auto& candidate:view->selection_candidates_at(QPointF(x,y))) {
                    if(candidate.kind!=viewer::CandidateKind::Vertex||candidate.instance_path.empty()||
                            candidate.semantic_key.starts_with("origin:")||candidate.semantic_key==previous)continue;
                    const auto point=view->candidate_point(candidate);if(!point)continue;
                    selected=candidate;pixel=QPointF(x,y);expected=point->position;break;
                }
            }
            check(selected.has_value(),"Reference scene has no offered native point");
            QMouseEvent move(QEvent::MouseMove,*pixel,QPointF(view->mapToGlobal(pixel->toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(view,&move);flush();
            const auto candidates=view->selection_candidates_at(*pixel);
            for(std::size_t n=0;n<candidates.size()&&view->hovered_candidate()!=selected;++n)click(view,*pixel,Qt::RightButton);
            check(view->hovered_candidate()==selected,"Reference scene candidate cycle changed identity");
            click(view,*pixel,Qt::LeftButton);paint();
            const auto pending=dialog->pending_value();
            check(pending.placement.reference_valid&&pending.placement.references.size()==1,
                "Reference scene point did not resolve");
            const auto& reference=pending.placement.references.front();
            check(reference.owner_id==selected->owner_id&&reference.instance_path==selected->instance_path&&
                reference.semantic_key==selected->semantic_key,"Reference scene lost exact identity");
            check(std::hypot(pending.placement.x-expected.x,pending.placement.y-expected.y,pending.placement.z-expected.z)<1e-7,
                "Reference scene point placement differs from native support");
            const auto& context=view->transient_context_mesh();
            check(!context.axes.empty()&&std::ranges::all_of(context.axes,[&](const auto& axis){return
                std::hypot(axis.point.x-expected.x,axis.point.y-expected.y,axis.point.z-expected.z)<1e-7;}),
                "Reference scene retained an old Origin overlay");
            check(view->base_mesh_revision()==base&&packet()==initial,"Reference confirmation rebuilt or changed the base scene");
            return reference.semantic_key;
        };
        const auto first=pick({});static_cast<void>(pick(first));
        auto* eye=table->cellWidget(0,4)->findChild<QAbstractButton*>();check(eye&&eye->isEnabled(),"Reference inspection eye missing");
        eye->click();paint();eye->click();paint();
        check(packet()==initial&&view->base_mesh_revision()==base&&run("documents")==documents,
            "Reference inspection changed the base or document");
        if(cycle==2) {
            // A superseded base publication must invalidate command retention.
            view->set_mesh({},false);paint();
            dialog->set_reference_inspected(0,false);
        }
        committed_id=dialog->pending_value().id;
        dialog->findChild<QDialogButtonBox*>()->button(cycle==1?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();paint();
        if(cycle!=1) {
            check(packet()==initial&&run("documents")==documents&&view->camera_state()==camera,
                "Entered reference Cancel failed exact restoration");
            if(cycle==0)check(view->base_mesh_revision()==base,"Entered reference Cancel rebuilt the base");
        } else {
            const auto committed=packet();check(committed!=initial,"Plane OK did not publish its committed datum");
            run("save");const auto loaded=assembly::AssemblyDocument::load(directory/"reference-scene.asmz");
            check(loaded.find_cut(committed_id)&&loaded.find_cut(committed_id)->definition.placement.references.size()==1,
                "Native Assembly lost the placed Plane reference");
            run("undo");paint();check(packet()==initial,"Placed Plane Undo changed the original scene");
            run("redo");paint();check(packet()==committed,"Placed Plane Redo lost the exact scene");
            run("undo");paint();
        }
    }
    for(int populated=0;populated<2;++populated) {
        const auto before=packet();const auto documents=run("documents");
        const auto base=view->base_mesh_revision();const auto camera=view->camera_state();
        window.findChild<QAction*>("curve3DAction")->trigger();paint();
        app::ConstructionPropertiesDialog* curve=nullptr;
        for(auto* candidate:window.findChildren<QDialog*>())if(candidate->isVisible())
            if(auto* construction=dynamic_cast<app::ConstructionPropertiesDialog*>(candidate))curve=construction;
        check(curve&&curve->pending_value().kind==document::ConstructionKind::Curve3D,"Curve creation editor missing");
        check(view->base_mesh_revision()==base,"Empty new Curve republished unchanged Assembly geometry");
        const auto& points=view->mesh().original_references.points;
        const auto support=std::ranges::find_if(points,[](const auto& point) {
            return !point.reference.instance_path.empty()&&!point.reference.semantic_key.starts_with("origin:");
        });
        check(support!=points.end(),"Curve placement has no exact component support");
        const auto expected=support->position;const auto reference=support->reference;
        check(curve->set_reference(0,{reference.instance_path,reference.owner_id,reference.semantic_key},QStringLiteral("Point")),
            "Curve rejected its placement Point");paint();
        const auto pending=curve->pending_value();
        check(std::hypot(pending.origin.x-expected.x,pending.origin.y-expected.y,pending.origin.z-expected.z)<1e-6,
            "Curve Origin differs from the exact selected Point");
        check(view->base_mesh_revision()==base,"Empty Curve placement rebuilt the Assembly scene");
        if(populated) {
            auto first=document::create_owned_point(pending.id);first.origin={0,0,0};
            auto second=document::create_owned_point(pending.id);second.origin={21,17,13};
            curve->set_curve_point({},first);paint();curve->set_curve_point({},second);paint();
            check(curve->pending_value().curve_points.size()==2,
                "Curve failed transition from empty preview to owned Points");
            check(view->base_mesh_revision()>base,"Authored Curve did not return to its complete resolver");
            auto loaded=assembly::AssemblyDocument::load(directory/"reference-scene.asmz");
            loaded.constructions.push_back(curve->pending_value());loaded.resolve_constructions();
            const auto* resolved=loaded.find_construction(pending.id);
            check(resolved&&resolved->reference_valid&&resolved->curve_points.size()==2,
                "Authored Curve failed the complete Assembly reference oracle");
            const auto authored=curve->pending_value();
            for(std::size_t i=0;i<2;++i) {
                const auto& a=authored.curve_points[i];const auto& b=resolved->curve_points[i];
                check(a.id==b.id&&std::hypot(a.origin.x-b.origin.x,a.origin.y-b.origin.y,a.origin.z-b.origin.z)<1e-6,
                    "Curve owned Point frame changed when leaving lightweight preview");
            }
        }
        curve->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();paint();
        check(packet()==before&&run("documents")==documents&&view->camera_state()==camera,
            "Curve Cancel changed scene, document or camera");
    }
    for(int repeat=0;repeat<2;++repeat) {
        const auto before=packet();const auto documents=run("documents");
        const auto base=view->base_mesh_revision();
        window.findChild<QAction*>("patternAction")->trigger();paint();
        auto* dialog=window.findChild<QDialog*>("patternDialog");
        auto* placement=dynamic_cast<app::PlacementReferenceDialog*>(dialog);
        check(dialog&&dialog->isVisible()&&placement,"New Pattern placement editor missing");
        check(view->base_mesh_revision()==base,"New Pattern rebuilt its unchanged base");
        const auto& points=view->mesh().original_references.points;
        const auto support=std::ranges::find_if(points,[](const auto& point) {
            return !point.reference.instance_path.empty()&&!point.reference.semantic_key.starts_with("origin:");
        });
        check(support!=points.end(),"Pattern placement Point missing");
        const auto reference=support->reference;
        check(placement->set_reference(0,{reference.instance_path,reference.owner_id,reference.semantic_key},QStringLiteral("Point")),
            "Pattern rejected its exact placement Point");paint();
        check(view->base_mesh_revision()==base,"New Pattern placement republished the base");
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();paint();
        check(view->base_mesh_revision()==base&&packet()==before&&run("documents")==documents,
            "New Pattern Cancel rebuilt or changed the retained scene");
    }
    for(const auto* plane:{"XY","XZ","YZ"}) {
        const auto created=run("sketch.create",{{"name",std::string("layout-")+plane},{"plane",plane}});
        const auto sketch_id=created.at("sketch").get<std::string>();
        run("sketch.rectangle.create",{{"sketch",sketch_id},{"first",{10,20}},{"second",{30,40}}});
        run("save");paint();
        const auto loaded=assembly::AssemblyDocument::load(directory/"reference-scene.asmz");
        const auto actual_references=document::serialize_viewer_reference_geometry(view->mesh().original_references);
        auto native_geometry=loaded.build_scene().original_references;
        // Full publication exposes these exact derived segment points too.
        // Compare both packets at the same viewer boundary, including their IDs.
        kernel::append_edge_midpoints(native_geometry);
        const auto native_references=document::serialize_viewer_reference_geometry(native_geometry);
        if(actual_references!=native_references) {
            for(const auto& [name,value]:std::array<std::pair<const char*,commands::Json>,2>{{{"actual",actual_references},{"native",native_references}}}) {
                QFile output(QString::fromStdString(document::path_to_utf8(directory/(std::string("sketch-reference-")+name+".json"))));
                check(output.open(QIODevice::WriteOnly),"Cannot write private reference comparison");output.write(QByteArray::fromStdString(value.dump()));
            }
        }
        check(actual_references==native_references,
            "Standalone Sketch display changed the exact native Assembly reference packet");
        check(view->property("assemblyReferenceSceneDocument").toString().toStdString()==loaded.document_id,
            "Standalone Sketch prevented reuse of current native references");
        const auto before=packet();const auto documents=run("documents");const auto publication=view->base_mesh_revision();
        window.findChild<QAction*>("sketchAction")->trigger();paint();
        app::SketchPropertiesDialog* dialog{};
        for(auto* candidate:window.findChildren<QDialog*>())if(candidate->isVisible())
            if(auto* sketch=dynamic_cast<app::SketchPropertiesDialog*>(candidate))dialog=sketch;
        check(dialog,"New Sketch after authored layouts did not open");
        dialog->reject();paint();
        check(view->base_mesh_revision()==publication&&packet()==before&&run("documents")==documents,
            "Sketch Cancel after existing layouts changed the native scene or document");
    }
    check(kernel::body_calculation_count.load()==calls,"Reference preview lifecycle calculated material");
    std::cout<<"Assembly reference scene: actual point entry/replacement, inspection, exact overlays, Cancel, invalidated base, OK, native persistence and Undo/Redo passed\n";
}

void verify_assembly_failure_confirmation(QApplication& application,
        zima::app::AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    using namespace zima;
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
        const auto result=window.execute_console_command(QString::fromStdString(commands::Json{
            {"command",command},{"arguments",std::move(args)}}.dump()));
        if(!result.ok)throw std::runtime_error(std::string(command)+": "+result.message);
        flush();return result.data;
    };
    auto part=document::PartDocument::create_default();
    document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Confirmation source"));part.set_body_history(graph);
    auto box=test::rectangular_feature(part,{40,30,20});
    part.insert_history_entry(document::PartHistoryKind::Feature,box.id);part.history.push_back(box);
    kernel::OcctKernel engine;auto cache=workspace::calculate_part_with_resolved_references(engine,part);
    engine.ensure_body_properties(cache.back());
    check(std::abs(cache.back().volume-24000.)<1e-7,"Assembly failure fixture volume is incorrect");
    const auto source_file=directory/"confirmation-source.prtz";part.save(source_file,cache);
    auto owner=assembly::AssemblyDocument::create_default();owner.name="Confirmation GUI";
    owner.components.push_back(assembly::AssemblyDocument::create_part_occurrence("Target",part.document_id,source_file,cache.back()));
    auto sketch=sketcher::Sketch::create_default();static_cast<void>(sketch.add_rectangle(2,2,4,5));
    sketch.segments.erase(sketch.segments.begin());
    auto feature=document::PartDocument::create_feature_container(sketch.id);
    feature.combine_mode=document::CombineMode::Subtract;feature.feature.sides[0].length=5;
    sketch.owner_container_id=feature.id;
    // Load an existing unresolved material cut. New Assembly material authoring
    // remains forbidden; repairing existing definitions retains its own route.
    owner.cuts.push_back({feature,{owner.components.front().occurrence_id}});owner.sketches.push_back(sketch);
    owner.synchronize_history();workspace::calculate_resolved_assembly_cuts(engine,owner,false,nullptr,true);
    check(owner.components.front().calculated_source->calculation_errors.contains(feature.id),"Assembly failure fixture did not fail");
    const auto file=directory/"confirmation-gui.asmz";owner.save(file);
    run("open",{{"path",document::path_to_utf8(file)}});
    const auto get=[&]{return run("feature.get",{{"container",feature.id}});};
    const auto original=get();
    const auto current=[&]{return dynamic_cast<app::PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));};
    const auto edit=[&] {
        auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row=nullptr;
        for(QTreeWidgetItemIterator it(tree);*it;++it)
            if((*it)->data(0,Qt::UserRole).toString().toStdString()==feature.id){row=*it;break;}
        check(row,"Assembly failed cut Tree row missing");window.show_tree_item_properties(row);flush();
        check(current()&&current()->isVisible(),"Assembly failed cut Properties missing");return current();
    };
    for(const bool cancel:{true,false}) {
        auto* dialog=edit();
        auto* length=dialog->findChild<QDoubleSpinBox*>("featureSideValue0");
        check(length&&length->isEnabled(),"Assembly failed cut length is not editable");
        length->setValue(7);flush();
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(current()==dialog&&get()==original,
            "First Assembly failed OK closed Properties or changed history");
        auto* notice=dialog->findChild<QLabel*>("propertiesSubmitError");
        check(notice&&notice->isVisible()&&!notice->text().isEmpty(),
            "First Assembly failed OK omitted its error notice");
        if(cancel) {
            dialog->reject();flush();check(!current()&&get()==original,"Assembly failed Cancel changed the committed definition");
            continue;
        }
        length->setValue(8);flush();
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(current()==dialog&&get()==original&&notice->isVisible()&&!notice->text().isEmpty(),
            "Changed Assembly failed input reused an earlier acknowledgement");
        const auto failed_calls=kernel::body_calculation_count.load();
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        check(!current()&&kernel::body_calculation_count.load()==failed_calls,
            "Second unchanged Assembly failed OK recalculated or remained open");
    }
    const auto accepted=get();
    check(accepted.at("revision").get<int>()==original.at("revision").get<int>()+1,
        "Assembly failed OK did not create exactly one transaction");
    run("save");const auto reopened=assembly::AssemblyDocument::load(file);
    check(reopened.find_cut(feature.id)->definition.feature.sides[0].length==8,
        "Assembly failed native save lost the edited length");
    check(reopened.components.front().calculated_source->calculation_errors.contains(feature.id),
        "Assembly failed native save lost its error");
    auto measured=reopened.components.front().calculated_source.get();engine.ensure_body_properties(measured);
    check(std::abs(measured.volume-cache.back().volume)<1e-7,
        "Assembly failed native save changed its independently measured input volume");
    run("undo");check(get().at("parameters")==original.at("parameters"),"Assembly failed GUI Undo lost the input");
    run("redo");check(get().at("parameters")==accepted.at("parameters"),"Assembly failed GUI Redo lost the unresolved definition");
    std::cout<<"Assembly failed confirmation GUI: first OK, Cancel, changed parameters, unchanged second OK without calculation, native save and Undo/Redo passed\n";
}

int verify_assembly_command_scene(QApplication& application,
        zima::app::AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    using namespace zima;
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
        const auto result=window.execute_console_command(QString::fromStdString(commands::Json{
            {"command",command},{"arguments",std::move(args)}}.dump()));
        if(!result.ok)throw std::runtime_error(std::string(command)+": "+result.message);
        flush();return result.data;
    };
    window.resize(1280,900);window.show();flush();
    run("new",{{"type","part"},{"name","command-source"}});
    const auto source_created=test::gui_rectangular_profile(window,10,20,30);
    check(source_created.ok,"Command source fixture failed");
    const auto source_feature=source_created.data.at("container").get<std::string>();
    const auto source=run("context").at("active_document").get<std::string>();run("save");
    run("new",{{"type","assembly"},{"name","command-scene"}});
    const auto assembly_id=run("context").at("active_document").get<std::string>();
    const auto occurrence=run("component.insert",{{"source",source}}).at("occurrence").get<std::string>();
    window.findChild<QAction*>("featureShortcut0Action")->trigger();flush();
    auto* created=dynamic_cast<app::PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));
    check(created&&created->isVisible(),"Command scene Point Feature creation missing");
    const auto feature=created->pending_value().id;
    created->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
    window.finish_parameter_dimensions();flush();
    // Capture the native support fixture before the final scene publication.
    // Save may refresh physical metadata and invalidate the scene-generation
    // stamp; Pattern creation below publishes that resulting current state.
    run("save");
    const auto pattern=run("pattern.create",{{"source",occurrence},
        {"linear",commands::Json::array({{{"axis","x"},{"count",2},{"spacing_mm",40}}})}}).at("object").get<std::string>();
    const auto occurrence_path=assembly::InstancePath{{occurrence}}.encoded();
    const auto pattern_path=assembly::InstancePath{{pattern}}.encoded();
    auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));
    check(view,"Command scene View missing");
    const auto paint=[&]{flush();check(!view->grabFramebuffer().isNull(),"Command scene frame missing");flush();};
    const auto packet=[&]{kernel::BodyResult value;value.mesh=view->mesh();return document::serialize_body_result(value,false);};
    const auto edit=[&](const std::string& id) {
        auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row=nullptr;
        for(QTreeWidgetItemIterator it(tree);*it;++it)
            if((*it)->data(0,Qt::UserRole).toString().toStdString()==id){row=*it;break;}
        check(row,"Command scene editor Tree row missing");window.show_tree_item_properties(row);paint();
        for(auto* candidate:window.findChildren<QDialog*>())
            if(candidate->isVisible()&&candidate->findChild<QDialogButtonBox*>())return candidate;
        throw std::runtime_error("Command scene Properties missing");
    };
    const auto reference_document=assembly::AssemblyDocument::load(directory/"command-scene.asmz");
    auto full_placement_geometry=reference_document.build_drawing_scene().original_references;
    workspace::append_reference_geometry(full_placement_geometry,reference_document.origin_viewer_mesh().original_references);
    workspace::append_reference_geometry(full_placement_geometry,reference_document.construction_viewer_mesh().original_references);
    paint();const auto initial=packet();const auto documents=run("documents");
    const auto triangles=view->mesh().triangles.size();
    const auto camera=view->camera_state();auto calls=kernel::body_calculation_count.load();
    const auto point_input_restores=view->property("pointPropertiesInputRestoreCount").toULongLong();
    const auto pattern_input_restores=view->property("patternPropertiesInputRestoreCount").toULongLong();
    for(const auto& id:{feature,pattern})for(int repeat=0;repeat<2;++repeat)
        for(const auto finish:{QDialogButtonBox::Cancel,QDialogButtonBox::Ok}) {
            const auto restores=view->property("preparedSceneRestoreCount").toULongLong();
            const auto opening_uploads=view->property("gpuMeshUploadCount").toULongLong();
            const auto opening_adjacency=view->property("gpuAdjacencyBuildCount").toULongLong();
            const auto prepared_inputs=view->property("preparedAssemblyInputReuseCount").toULongLong();
            const auto reused_inputs=view->property("pointPropertiesInputRestoreCount").toULongLong();
            const auto reused_patterns=view->property("patternPropertiesInputRestoreCount").toULongLong();
            const auto publication=view->base_mesh_revision();auto* dialog=edit(id);
            const auto restored_input=view->property("pointPropertiesInputRestoreCount").toULongLong()-reused_inputs+
                view->property("patternPropertiesInputRestoreCount").toULongLong()-reused_patterns;
            check(restored_input<=1,"Command input was restored more than once during opening");
            if(restored_input)check(view->property("gpuMeshUploadCount").toULongLong()==opening_uploads,
                "Retained command input opening uploaded material again");
            check(view->base_mesh_revision()>publication,"Existing command did not publish its rollback scene");
            if(id==feature) {
                check(view->property("preparedAssemblyInputReuseCount").toULongLong()==prepared_inputs+1-restored_input,
                    "Point Feature did not consume exactly one fresh or retained input");
                if(restored_input)check(view->property("gpuMeshUploadCount").toULongLong()==opening_uploads,
                    "Retained Point input opening uploaded material again");
                check(view->mesh().triangles.size()<triangles&&
                        std::ranges::all_of(view->mesh().triangle_references,[&](const auto& face) {return face.instance_path==occurrence_path;})&&
                        std::ranges::all_of(view->mesh().original_references.points,[&](const auto& point) {
                            return point.reference.instance_path.empty()||point.reference.instance_path==occurrence_path;
                        }),"Point Feature rollback retained a downstream Pattern or its references");
                check(view->property("gpuMeshUploadCount").toULongLong()<=opening_uploads+1,
                    "Point Feature opening uploaded its rollback material more than once");
                auto* tree=window.findChild<QTreeWidget*>("documentTree");
                bool edited_row=false,downstream_row=false;
                for(QTreeWidgetItemIterator it(tree);*it;++it) {
                    const auto row_id=(*it)->data(0,Qt::UserRole).toString().toStdString();
                    const auto role=(*it)->data(0,Qt::UserRole+3).toString();
                    if(row_id==feature&&role=="assembly-cut")
                        edited_row|=(*it)->background(0).color()==QColor("#00C8F0");
                    if(row_id==pattern&&role=="assembly-occurrence")
                        downstream_row|=(*it)->font(0).italic()&&(*it)->foreground(0).color()==QColor(125,125,125);
                }
                check(edited_row&&downstream_row,"Point Feature Tree did not expose its edit/history boundary");
                if(repeat==0&&finish==QDialogButtonBox::Cancel) {
                    const auto reused=view->grabFramebuffer();
                    view->setProperty("forceMeshUpload",true);paint();
                    check(view->grabFramebuffer()==reused,"Borrowed upload differs from a fresh exact upload");
                }
                if(finish==QDialogButtonBox::Cancel) {
                    auto* primitive=dynamic_cast<app::PrimitivePropertiesDialog*>(dialog);
                    check(primitive,"Point Feature preview editor missing");
                    const auto input=packet();const auto input_publication=view->base_mesh_revision();
                    const QPersistentModelIndex input_root(tree->model()->index(0,0));
                    std::vector<kernel::ViewerPoint> supports;
                    for(const auto& point:view->mesh().original_references.points)
                        if(!point.reference.instance_path.empty()&&!point.reference.semantic_key.starts_with("origin:")&&supports.size()<2)
                            supports.push_back(point);
                    check(supports.size()==2,"Point Feature preview supports missing");
                    for(const auto& support:supports) {
                        const auto& ref=support.reference;
                        check(primitive->set_reference(0,{ref.instance_path,ref.owner_id,ref.semantic_key},QStringLiteral("Point")),
                            "Existing Point Feature rejected its placement Point");paint();
                        const auto& p=primitive->pending_value().placement;
                        check(p.reference_valid&&std::hypot(p.x-support.position.x,p.y-support.position.y,p.z-support.position.z)<1e-8,
                            "Existing Point Feature violates its exact placement equations");
                        const auto& context=view->transient_context_mesh();
                        check(!context.axes.empty()&&std::ranges::all_of(context.axes,[&](const auto& axis) {
                            return std::hypot(axis.point.x-p.x,axis.point.y-p.y,axis.point.z-p.z)<1e-8;
                        }),"Existing Point Feature retained an obsolete Origin");
                        check(view->base_mesh_revision()==input_publication&&packet()==input,
                            "Point Feature placement rebuilt its unchanged rollback input");
                        check(input_root.isValid(),"Point reference replacement rebuilt its unchanged Tree");
                    }
                    if(repeat==0) {
                        const auto face=std::ranges::find_if(full_placement_geometry.triangle_references,[&](const auto& value) {
                            return value.instance_path==occurrence_path && static_cast<bool>(value.surface);
                        });
                        check(face!=full_placement_geometry.triangle_references.end(),"Point offset test has no exact face support");
                        document::ConstructionReference plane_reference{
                            face->instance_path,face->owner_id,face->semantic_key,0.,true};
                        const auto previous_placement=primitive->pending_value().placement;
                        plane_reference.measured_offset=document::measure_placement_reference_offset(
                            plane_reference,full_placement_geometry,
                            {previous_placement.x,previous_placement.y,previous_placement.z});
                        check(plane_reference.measured_offset.has_value(),"Point face replacement has no measured offset");
                        check(primitive->set_reference(0,plane_reference,QStringLiteral("Face")),
                            "Point Feature rejected an exact face support");paint();
                        auto* offset_lock=primitive->findChild<QAction*>("valueLock:placement:reference_offset:0");
                        check(offset_lock&&offset_lock->isChecked(),"Point face replacement lost its offset lock");
                        offset_lock->trigger();paint();
                        for(const double distance:{-4.,2.,0.}) {
                            const auto before_offset=primitive->pending_value().placement;
                            auto* table=primitive->findChild<QTableWidget*>("primitiveReferenceTable");
                            auto* offset=table?qobject_cast<QDoubleSpinBox*>(table->cellWidget(0,3)):nullptr;
                            check(offset&&offset->isEnabled()&&!offset->isReadOnly(),"Point face offset editor missing");
                            offset->setValue(distance);paint();
                            const auto actual=primitive->pending_value().placement;
                            auto expected=actual;
                            check(actual.reference_valid&&document::resolve_point_placement(expected,full_placement_geometry)&&
                                    actual.references.front().offset==distance&&
                                    std::hypot(actual.x-expected.x,actual.y-expected.y,actual.z-expected.z)<1e-8&&
                                    std::hypot(actual.rotation_x-expected.rotation_x,actual.rotation_y-expected.rotation_y,
                                        actual.rotation_z-expected.rotation_z)<1e-8,
                                "Point face offset differs from resolution with complete source geometry");
                            check(std::abs(std::hypot(actual.x-before_offset.x,actual.y-before_offset.y,actual.z-before_offset.z)-
                                    std::abs(distance-before_offset.references.front().offset))<1e-8,
                                "Planar Point offset did not move by its authored distance");
                            check(view->base_mesh_revision()==input_publication&&packet()==input&&input_root.isValid()&&
                                    run("documents")==documents,"Point offset edit changed its input, Tree or committed document");
                        }
                        const auto& ref=supports.back().reference;
                        check(primitive->set_reference(0,{ref.instance_path,ref.owner_id,ref.semantic_key},QStringLiteral("Point")),
                            "Point Feature could not restore its vertex after offset edits");paint();
                    }
                    auto* name=primitive->findChild<QLineEdit*>("featureName");
                    check(name,"Point Feature name field missing");const auto original_name=name->text();
                    name->setText(QStringLiteral("Renamed reference Point"));paint();
                    bool renamed=false;
                    for(QTreeWidgetItemIterator it(tree);*it;++it)
                        if((*it)->data(0,Qt::UserRole).toString().toStdString()==feature&&
                                (*it)->data(0,Qt::UserRole+3).toString()=="assembly-cut")
                            renamed=(*it)->text(0)==name->text();
                    check(renamed&&!input_root.isValid(),"Point rename retained obsolete Tree labels");
                    name->setText(original_name);paint();
                    primitive->set_reference_inspected(0,true);paint();
                    primitive->set_reference_inspected(0,false);paint();
                    check(packet()==input&&run("documents")==documents,"Point reference inspection changed its input or document");
                    if(repeat==0) {
                        auto* table=primitive->findChild<QTableWidget*>("primitiveReferenceTable");
                        check(table&&table->item(0,1),"Point Feature reference field missing");
                        const auto click=[&](QWidget* target,QPointF pixel,Qt::MouseButton button) {
                            for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                                QMouseEvent event(type,pixel,QPointF(target->mapToGlobal(pixel.toPoint())),button,
                                    type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
                                QApplication::sendEvent(target,&event);flush();
                            }
                        };
                        click(table->viewport(),table->visualItemRect(table->item(0,1)).center(),Qt::LeftButton);
                        std::optional<viewer::ViewerCandidate> selected;QPointF pixel;kernel::Vec3 expected;
                        for(int y=8;y<view->height()&&!selected;y+=6)for(int x=8;x<view->width()&&!selected;x+=6)
                            for(const auto& candidate:view->selection_candidates_at(QPointF(x,y))) {
                                check(candidate.instance_path!=pattern_path,"Downstream Pattern offered as a Point reference");
                                if(candidate.kind!=viewer::CandidateKind::Vertex||candidate.instance_path!=occurrence_path||
                                        candidate.semantic_key.starts_with("origin:"))continue;
                                const auto point=view->candidate_point(candidate);if(!point)continue;
                                selected=candidate;pixel=QPointF(x,y);expected=point->position;break;
                            }
                        check(selected.has_value(),"Point Feature View offers no native support");
                        QMouseEvent move(QEvent::MouseMove,pixel,QPointF(view->mapToGlobal(pixel.toPoint())),
                            Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&move);flush();
                        const auto candidates=view->selection_candidates_at(pixel);
                        for(std::size_t n=0;n<candidates.size()&&view->hovered_candidate()!=selected;++n)click(view,pixel,Qt::RightButton);
                        check(view->hovered_candidate()==selected,"Point Feature reference cycle changed identity");
                        click(view,pixel,Qt::LeftButton);paint();
                        const auto p=primitive->pending_value().placement;
                        check(p.reference_valid&&p.references.size()==1&&p.references.front().semantic_key==selected->semantic_key&&
                                std::hypot(p.x-expected.x,p.y-expected.y,p.z-expected.z)<1e-8,
                            "Point Feature did not preserve the exact support selected in the View");
                        const auto& ref=supports.back().reference;
                        check(primitive->set_reference(0,{ref.instance_path,ref.owner_id,ref.semantic_key},QStringLiteral("Point")),
                            "Point Feature could not restore its last preview reference");paint();
                        check(view->base_mesh_revision()==input_publication&&packet()==input,
                            "Point Feature mouse reference entry rebuilt the rollback input");
                    }
                    const auto retained_frame=view->grabFramebuffer();
                    kernel::BodyResult expected_context;expected_context.mesh=view->transient_context_mesh();
                    // Invalidating the base must force a fresh rollback even
                    // when the pending placement values themselves are equal.
                    view->set_mesh({},false);
                    const auto& ref=supports.back().reference;
                    check(primitive->set_reference(0,{ref.instance_path,ref.owner_id,ref.semantic_key},QStringLiteral("Point")),
                        "Point Feature could not republish its input");paint();
                    kernel::BodyResult actual_context;actual_context.mesh=view->transient_context_mesh();
                    check(view->property("preparedAssemblyInputReuseCount").toULongLong()==prepared_inputs+1-restored_input,
                        "Point Feature reused a consumed native input after invalidation");
                    const auto actual_packet=packet();
                    const auto actual_frame=view->grabFramebuffer();
                    const auto expected_context_json=document::serialize_body_result(expected_context,false);
                    const auto actual_context_json=document::serialize_body_result(actual_context,false);
                    if(actual_packet!=input||actual_frame!=retained_frame||actual_context_json!=expected_context_json) {
                        std::ofstream(directory/"point-retained-input.json")<<input.dump(2);
                        std::ofstream(directory/"point-fresh-input.json")<<actual_packet.dump(2);
                        std::ofstream(directory/"point-retained-context.json")<<expected_context_json.dump(2);
                        std::ofstream(directory/"point-fresh-context.json")<<actual_context_json.dump(2);
                        retained_frame.save(QString::fromStdString((directory/"point-retained-frame.png").string()));
                        actual_frame.save(QString::fromStdString((directory/"point-fresh-frame.png").string()));
                    }
                    check(actual_packet==input,"Fresh Point rollback input differs from retained preview");
                    check(actual_context_json==expected_context_json,"Fresh Point rollback context differs from retained preview");
                    check(actual_frame==retained_frame,"Fresh Point rollback image differs from retained preview");
                }
            }
            if(id==pattern) {
                check(view->mesh().triangles.size()<triangles,
                    "Pattern Properties retained the final generated material");
                if(repeat!=0||finish==QDialogButtonBox::Ok)
                    check(view->property("gpuAdjacencyBuildCount").toULongLong()==opening_adjacency,
                        "Prepared restore discarded the previous rollback connectivity");
                auto* copy=dynamic_cast<app::DerivedCopyDialog*>(dialog);
                auto* spacing=dialog->findChild<QDoubleSpinBox*>("patternSpacing0");
                check(copy&&spacing&&spacing->isEnabled(),"Existing Pattern preview controls missing");
                const auto input=packet();const auto input_publication=view->base_mesh_revision();
                const auto input_uploads=view->property("gpuMeshUploadCount").toULongLong();
                const auto wire=view->transient_edges();
                check(!wire.empty(),"Existing Pattern has no authored wire preview");
                for(const double distance:{45.0,55.0,40.0}) {
                    spacing->setValue(distance);paint();
                    check(view->base_mesh_revision()==input_publication&&packet()==input&&
                            view->property("gpuMeshUploadCount").toULongLong()==input_uploads,
                        "Pattern spacing rebuilt or altered its unchanged rollback input");
                    const auto& changed=view->transient_edges();
                    check(changed.size()==wire.size(),"Pattern spacing changed preview edge count");
                    for(std::size_t edge=0;edge<wire.size();++edge) {
                        check(changed[edge].points.size()==wire[edge].points.size(),"Pattern spacing changed preview point count");
                        for(std::size_t point=0;point<wire[edge].points.size();++point) {
                            const auto& a=wire[edge].points[point];const auto& b=changed[edge].points[point];
                            check(std::hypot(b.x-a.x-(distance-40.0),b.y-a.y,b.z-a.z)<1e-8,
                                "Pattern spacing preview does not match the independent linear translation");
                        }
                    }
                    check(run("documents")==documents,"Pattern preview modified the committed document");
                }
                if(repeat==0&&finish==QDialogButtonBox::Cancel) {
                    const auto& points=view->mesh().original_references.points;
                    std::vector<kernel::ViewerPoint> supports;
                    for(const auto& point:points)if(!point.reference.instance_path.empty()&&
                            !point.reference.semantic_key.starts_with("origin:")&&supports.size()<2)
                        supports.push_back(point);
                    check(supports.size()==2,"Pattern replacement supports missing");
                    for(const auto& support:supports) {
                        const auto& ref=support.reference;
                        check(copy->set_reference(0,{ref.instance_path,ref.owner_id,ref.semantic_key},QStringLiteral("Point")),
                            "Existing Pattern rejected its placement Point");paint();
                        check(view->base_mesh_revision()==input_publication&&packet()==input,
                            "Pattern placement reference rebuilt its unchanged input");
                        const auto& p=copy->pending.placement;
                        check(std::hypot(p.x-support.position.x,p.y-support.position.y,p.z-support.position.z)<1e-8,
                            "Pattern Origin did not follow its exact replacement support");
                        check(!view->transient_context_mesh().points.empty(),"Pattern Origin preview disappeared");
                    }
                    auto* mode=copy->findChild<QComboBox*>("patternMode");
                    auto* count=copy->findChild<QSpinBox*>("patternCircularCount");
                    auto* full=copy->findChild<QCheckBox*>("patternFullCircle");
                    auto* angle=copy->findChild<QDoubleSpinBox*>("patternAngle");
                    check(mode&&count&&full&&angle,"Circular Pattern controls missing");
                    mode->setCurrentIndex(1);count->setValue(3);full->setChecked(false);angle->setValue(90);paint();
                    check(view->base_mesh_revision()==input_publication&&packet()==input,
                        "Circular Pattern preview rebuilt its unchanged input");
                    const auto& circular=view->transient_edges();
                    // The circular preview adds its authored axis before the
                    // two copies. Check their 90/180-degree rotations directly.
                    check(circular.size()==2*wire.size()+1,"Circular Pattern preview edge count changed");
                    const auto& p=copy->pending.placement;
                    for(std::size_t edge=0;edge<wire.size();++edge)for(std::size_t point=0;point<wire[edge].points.size();++point) {
                        const auto a=wire[edge].points[point];
                        const auto x=a.x-40-p.x,y=a.y-p.y;
                        const auto& first=circular[1+edge].points.at(point);
                        const auto& second=circular[1+wire.size()+edge].points.at(point);
                        check(std::hypot(first.x-(p.x-y),first.y-(p.y+x),first.z-a.z)<1e-8&&
                                std::hypot(second.x-(p.x-x),second.y-(p.y-y),second.z-a.z)<1e-8,
                            "Circular Pattern preview violates its independent rotation equations");
                    }
                    const auto retained_frame=view->grabFramebuffer();
                    const auto retained_context=view->transient_context_mesh();
                    view->set_mesh({},false);copy->changed();paint();
                    check(packet()==input&&view->grabFramebuffer()==retained_frame,
                        "Fresh Pattern rollback differs from retained preview");
                    kernel::BodyResult expected_context,actual_context;
                    expected_context.mesh=retained_context;actual_context.mesh=view->transient_context_mesh();
                    check(document::serialize_body_result(expected_context,false)==document::serialize_body_result(actual_context,false),
                        "Fresh Pattern rollback changed its exact Origin preview");
                    // Its Origin must also be a real pickable input when the
                    // circular axis field is armed, not just a painted cue.
                    copy->request_input(app::DerivedCopyDialog::plane_field);paint();
                    std::optional<viewer::ViewerCandidate> axis;QPointF axis_pixel;
                    for(int y=8;y<view->height()&&!axis;y+=6)for(int x=8;x<view->width()&&!axis;x+=6)
                        for(const auto& candidate:view->selection_candidates_at(QPointF(x,y)))
                            if(candidate.kind==viewer::CandidateKind::Axis&&candidate.owner_id==copy->pending.container_origin.id) {
                                axis=candidate;axis_pixel=QPointF(x,y);break;
                            }
                    check(axis.has_value(),"Existing Pattern Origin axis is not selectable in the View");
                    const auto click=[&](Qt::MouseButton button) {
                        for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                            QMouseEvent event(type,axis_pixel,QPointF(view->mapToGlobal(axis_pixel.toPoint())),button,
                                type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
                            QApplication::sendEvent(view,&event);flush();
                        }
                    };
                    QMouseEvent move(QEvent::MouseMove,axis_pixel,QPointF(view->mapToGlobal(axis_pixel.toPoint())),
                        Qt::NoButton,Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(view,&move);flush();
                    const auto candidates=view->selection_candidates_at(axis_pixel);
                    for(std::size_t n=0;n<candidates.size()&&view->hovered_candidate()!=axis;++n)click(Qt::RightButton);
                    check(view->hovered_candidate()==axis,"Pattern axis cycle changed its offered identity");
                    click(Qt::LeftButton);paint();
                    check(copy->derived_copy.reference.owner_id==axis->owner_id&&
                            copy->derived_copy.reference.semantic_key==axis->semantic_key,
                        "Pattern did not store the Origin axis selected in the View");
                }
            }
            const auto uploads=view->property("gpuMeshUploadCount").toULongLong();
            dialog->findChild<QDialogButtonBox*>()->button(finish)->click();paint();
            check(view->property("preparedSceneRestoreCount").toULongLong()==restores+1+restored_input,
                "Unchanged command did not restore its prepared scene");
            check(view->property("gpuMeshUploadCount").toULongLong()==uploads,
                "Unchanged command close uploaded geometry again");
            check(packet()==initial&&run("documents")==documents&&view->camera_state()==camera,
                "Unchanged command restore changed exact scene, document or camera");
        }
    check(view->property("pointPropertiesInputRestoreCount").toULongLong()>point_input_restores,
        "Repeated unchanged Point Properties never reused their exact input");
    check(view->property("patternPropertiesInputRestoreCount").toULongLong()>pattern_input_restores,
        "Repeated unchanged Pattern Properties never reused their exact input");
    {
        auto* dialog=edit(feature);
        auto* type=dialog->findChild<QComboBox*>("featureType");
        check(type&&type->isEnabled(),"Point Feature type control missing");
        type->setCurrentIndex(type->findData(static_cast<int>(document::FeatureType::Sketch)));paint();
        auto* sketch_button=dialog->findChild<QPushButton*>("featureSketchButton");
        check(sketch_button&&sketch_button->isVisible(),"Reference Sketch transition unavailable");
        sketch_button->click();paint();
        check(window.active_sketch_for_test(),"Point-to-Sketch transition did not enter its private Sketch");
        check(view->mesh().triangles.size()<triangles&&
                std::ranges::none_of(view->mesh().triangle_references,[&](const auto& face) {return face.instance_path==pattern_path;}),
            "Owned Sketch transition restored downstream Assembly material");
        window.findChild<QAction*>("finishSketchAction")->trigger();paint();
        QPointer<QDialog> returned;
        for(auto* candidate:window.findChildren<QDialog*>())
            if(candidate->isVisible()&&candidate->findChild<QDialogButtonBox*>())returned=candidate;
        check(returned&&!window.active_sketch_for_test(),"Owned Sketch did not return to Properties");
        returned->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();paint();
        check(packet()==initial&&run("documents")==documents,"Cancelling the Sketch transition changed the document or scene");
        view->set_camera_state(camera);paint();
        const auto reused=view->property("pointPropertiesInputRestoreCount").toULongLong();
        dialog=edit(feature);
        check(view->property("pointPropertiesInputRestoreCount").toULongLong()==reused,
            "Point Properties reused an input after a different Sketch session");
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();paint();
    }
    {
        auto* dialog=edit(feature);
        const auto restores=view->property("preparedSceneRestoreCount").toULongLong();
        // A later preview can need different upload inputs. Return the borrowed
        // original buffers before replacing them, then verify exact Cancel.
        view->set_mesh({},false);paint();
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();paint();
        check(view->property("preparedSceneRestoreCount").toULongLong()==restores+1&&packet()==initial,
            "Replacing a borrowed preview destroyed the retained original scene");
    }
    {
        auto* dialog=dynamic_cast<app::PrimitivePropertiesDialog*>(edit(feature));
        check(dialog,"Changed Point Feature editor missing");
        const auto support=std::ranges::find_if(view->mesh().original_references.points,[](const auto& point) {
            return !point.reference.instance_path.empty()&&!point.reference.semantic_key.starts_with("origin:");
        });
        check(support!=view->mesh().original_references.points.end(),"Changed Point support missing");
        const auto ref=support->reference;
        check(dialog->set_reference(0,{ref.instance_path,ref.owner_id,ref.semantic_key},QStringLiteral("Point")),
            "Changed Point reference rejected");paint();
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();paint();
        const auto changed_point=packet();check(changed_point!=initial,"Changed Point did not commit");run("save");
        const auto loaded=assembly::AssemblyDocument::load(directory/"command-scene.asmz");
        const auto* cut=loaded.find_cut(feature);
        check(cut&&cut->definition.placement.references.size()==1&&
                cut->definition.placement.references.front().owner_id==ref.owner_id&&
                cut->definition.placement.references.front().semantic_key==ref.semantic_key,
            "Native Assembly lost the changed Point reference identity");
        run("undo");paint();check(packet()==initial,"Point Feature Undo changed its original input");
        run("redo");paint();check(packet()==changed_point,"Point Feature Redo lost its reference");
        run("undo");paint();
    }
    {
        auto* dialog=dynamic_cast<app::PrimitivePropertiesDialog*>(edit(feature));
        check(dialog,"Point Feature invalidation editor missing");
        // The real command guard forbids source mutation during private editing.
        // Exercise that rejection, then change the source between edit sessions.
        const auto input=packet();const auto documents=run("documents");
        const auto rejected=window.execute_console_command(QString::fromStdString(commands::Json{
            {"command","component.set"},{"arguments",{{"instance_path",occurrence_path},{"visible",false}}}}.dump()));
        paint();check(!rejected.ok&&packet()==input&&run("documents")==documents&&dialog->isVisible(),
            "Rejected source mutation changed the private Point input or document");
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();paint();
        check(packet()==initial,"Point Cancel failed after a rejected source mutation");
        run("component.set",{{"instance_path",occurrence_path},{"visible",false}});paint();
        const auto hidden=packet();check(hidden!=initial,"Source visibility edit had no effect");
        dialog=dynamic_cast<app::PrimitivePropertiesDialog*>(edit(feature));
        check(dialog&&view->mesh().triangles.empty(),
            "Point Feature reused a superseded document generation or displayed hidden input material");
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();paint();
        check(packet()==hidden,"Point Cancel restored an obsolete visible component");
        run("undo");paint();check(packet()==initial,"Point invalidation changed the source's ordinary Undo");
    }
    for(const auto& source_edit_target:{feature,pattern}) {
        const auto* restore_property=source_edit_target==feature?"pointPropertiesInputRestoreCount":"patternPropertiesInputRestoreCount";
        auto* point_dialog=edit(source_edit_target);
        point_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();paint();
        check(kernel::body_calculation_count.load()==calls,"Point lifecycle calculated material before the explicit source edit");
        run("activate",{{"document",source}});
        run("feature.set",{{"container",source_feature},{"parameters",test::feature_profile_parameters(18,true)}});
        const auto source_calls=kernel::body_calculation_count.load();
        check(source_calls>calls,"Source geometry edit did not calculate its changed material");
        run("activate",{{"document",assembly_id}});paint();
        view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));
        check(view,"Assembly View missing after source editing");
        const auto current=packet();check(current!=initial,"Unsaved source geometry did not reach the Assembly");
        const auto reused=view->property(restore_property).toULongLong();
        point_dialog=edit(source_edit_target);
        check(view->property(restore_property).toULongLong()==reused,
            "Command input survived an actual source geometry change");
        double largest_z{};
        for(const auto& p:view->mesh().vertices)largest_z=std::max(largest_z,std::abs(p.z));
        check(std::abs(largest_z-18)<1e-8,"Command rollback uses the previous source height");
        point_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();paint();
        check(packet()==current&&kernel::body_calculation_count.load()==source_calls,
            "Point Cancel restored stale source material or implicitly recalculated it");
        run("activate",{{"document",source}});run("undo");
        run("activate",{{"document",assembly_id}});paint();
        view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));
        check(view&&packet()==initial,"Source Undo failed to restore the current Assembly geometry");
        calls=kernel::body_calculation_count.load();
    }
    auto* dialog=edit(pattern);const auto restores=view->property("preparedSceneRestoreCount").toULongLong();
    auto* spacing=dialog->findChild<QDoubleSpinBox*>("patternSpacing0");
    check(spacing&&spacing->isEnabled(),"Pattern spacing editor missing");spacing->setValue(55);paint();
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();paint();
    check(view->property("preparedSceneRestoreCount").toULongLong()==restores&&packet()!=initial,
        "Changed Pattern restored an obsolete full-history scene");
    const auto changed=packet();run("undo");paint();check(packet()==initial,"Pattern Undo changed original scene");
    run("redo");paint();check(packet()==changed,"Pattern Redo lost changed scene");run("save");
    run("close",{{"discard",true}});run("open",{{"path",document::path_to_utf8(directory/"command-scene.asmz")}});paint();
    check(packet()==changed,"Native Assembly reopen changed the edited Pattern scene");
    {
        const auto nested_source=run("context").at("active_document").get<std::string>();
        run("new",{{"type","assembly"},{"name","point-history-outer"}});
        const auto parent=run("component.insert",{{"source",nested_source}}).at("occurrence").get<std::string>();
        const auto passive=run("component.insert",{{"source",source}}).at("occurrence").get<std::string>();
        const auto parent_path=assembly::InstancePath{{parent}}.encoded();
        const auto passive_path=assembly::InstancePath{{passive}}.encoded();
        const auto nested_input_path=assembly::InstancePath{{parent,occurrence}}.encoded();
        run("component.activate",{{"instance_path",parent_path}});paint();
        const auto nested_before=packet();const auto nested_documents=run("documents");
        const auto nested_camera=view->camera_state();const auto nested_triangles=view->mesh().triangles.size();
        auto* nested_dialog=edit(feature);
        std::set<std::string> paths;
        for(const auto& face:view->mesh().triangle_references)paths.insert(std::string(face.instance_path));
        check(view->mesh().triangles.size()<nested_triangles&&paths==std::set<std::string>{nested_input_path,passive_path},
            "Nested Point rollback retained downstream material or lost passive outer context");
        nested_dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();paint();
        check(packet()==nested_before&&run("documents")==nested_documents&&view->camera_state()==nested_camera,
            "Nested Point Cancel changed its outer Assembly, document or camera");
    }
    check(kernel::body_calculation_count.load()==calls,"Command scene lifecycle calculated material");
    std::cout<<"Assembly command scene: eight real rollback/restore cycles, no close uploads, exact packets, changed Pattern, Undo/Redo and native reopen passed\n";
    verify_assembly_reference_scene(application,window,directory);
    verify_assembly_failure_confirmation(application,window,directory);
    return 0;
}
