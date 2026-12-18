static int verify_imported_body_interaction(QApplication& application,zima::app::AssemblyWorkspaceWindow& window,
        const std::filesystem::path& directory) {
    using namespace zima;
    try {
        const auto check=[](bool value,const char* message){if(!value)throw std::runtime_error(message);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        window.resize(1100,850);window.show();flush();
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ADJACENCY_REUSE"))qputenv("ZIMA_CPP_VERIFY_GPU_UPLOAD","1");
        QTimer modal_errors;
        QObject::connect(&modal_errors,&QTimer::timeout,[&] {
            if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                std::cerr<<"Unexpected import GUI dialog: "<<box->text().toStdString()<<std::endl;box->reject();
            }
        });modal_errors.start(100);
        std::filesystem::create_directories(directory);
        const auto path=directory/"imported-body-preview.prtz";
        if(const auto source=qEnvironmentVariable("ZIMA_VERIFY_IMPORTED_BODY_FILE");!source.isEmpty())
            std::filesystem::copy_file(std::filesystem::u8path(source.toStdString()),path,std::filesystem::copy_options::overwrite_existing);
        else {
            kernel::OcctKernel kernel;kernel::StepProduct product;product.definition_id="preview-source";product.name="Import preview fixture";
            product.body=zima::test::profile_body(kernel,{10,20,30});
            const auto step=directory/"preview-source.step";kernel.export_step(product,step.string());
            auto imported=interchange::import_step_part(document::PartDocument::create_default(),{},step);
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_IMPORT_PLANE_VISIBILITY")){
                auto graph=imported.document.body_history;const auto active=graph.active_body_id();
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_IMPORT_BODY_FRAME")) {
                    auto body=*graph.find(active);
                    body.scope.placement=document::body_origin_attachment(imported.document.document_id,
                        document::Placement{100,-200,300,20,-30,40});
                    graph.update_body(std::move(body));
                }
                static_cast<void>(graph.create_body("Following empty Body"));graph.activate(active);imported.document.set_body_history(std::move(graph));
                imported.calculated=kernel.evaluate_history(imported.document.kernel_operations());
            }
            imported.document.save(path,imported.calculated);std::filesystem::remove(step);
        }
        QElapsedTimer load_timer;load_timer.start();
        std::vector<kernel::BodyResult> calculated;auto original=document::PartDocument::load(path,&calculated);
        std::cout<<"Imported native fixture load_ms="<<load_timer.nsecsElapsed()/1e6<<std::endl;
        const auto found=std::ranges::find_if(original.history,[](const auto& feature){return feature.feature_kind==document::FeatureKind::ImportedStep;});
        check(found!=original.history.end()&&!calculated.empty(),"Imported Body fixture is missing");
        const double original_volume=calculated.back().volume;
        check(!found->imported_step.topology.empty(),"Imported Body fixture lacks persisted STEP topology");
        const auto import_id=found->id;
        const auto* owner=original.body_owner_for_object(found->id);check(owner,"Import is outside its Body");
        const auto body_id=owner->scope.id;
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_IMPORT_FEATURE_PREVIEW")) {
            const auto translation=owner->scope.translation(),rotation=owner->scope.rotation_degrees();
            std::cout<<"Imported Body translation=["<<translation.x<<','<<translation.y<<','<<translation.z
                <<"] rotation=["<<rotation.x<<','<<rotation.y<<','<<rotation.z<<"]"<<std::endl;
        }
        const auto branch=calculated.back().body_boundaries.find(body_id);
        check(branch!=calculated.back().body_boundaries.end()&&!branch->second.empty(),"Import lacks local calculated packet");
        auto local=std::move(branch->second.back().mesh);
        const auto source_triangle_indices=calculated.back().mesh.triangles.size();
        // The oracle needs the complete local viewer packet and Body graph,
        // not another copy of every archive/branch during measured interaction.
        calculated.clear();
        load_timer.restart();
        check(window.open_document_path(QString::fromStdWString(path.wstring())),"Cannot open imported preview fixture");flush();
        std::cout<<"Imported document open_ms="<<load_timer.nsecsElapsed()/1e6<<std::endl;
        auto* import_tree=window.findChild<QTreeWidget*>("documentTree");check(import_tree,"Import Tree missing");
        QTreeWidgetItem* import_row=nullptr;
        for(QTreeWidgetItemIterator it(import_tree);*it;++it)
            if((*it)->data(0,Qt::UserRole).toString().toStdString()==import_id&&
                    (*it)->data(0,Qt::UserRole+3)=="part-container") {import_row=*it;break;}
        check(import_row&&!import_row->icon(0).isNull(),"Imported container format icon is missing");
        QTreeWidgetItem* geometry_row=nullptr;
        for(int i=0;i<import_row->childCount();++i)
            if(import_row->child(i)->data(0,Qt::UserRole+3)=="part-container-entity")geometry_row=import_row->child(i);
        check(geometry_row&&!geometry_row->icon(0).isNull()&&
            geometry_row->icon(0).pixmap(24,24).toImage()!=import_row->icon(0).pixmap(24,24).toImage(),
            "Imported content does not have a distinct geometry icon");
        const auto run=[&](const char* command){QElapsedTimer timer;timer.start();const auto result=window.execute_console_command(QString::fromStdString(nlohmann::json{{"command",command},{"arguments",nlohmann::json::object()}}.dump()));if(!result.ok)std::cerr<<"Imported GUI command failed: "<<command<<": "<<result.code<<": "<<result.message<<std::endl;check(result.ok,"Import GUI console action failed");flush();std::cout<<"Imported GUI command="<<command<<" ms="<<timer.nsecsElapsed()/1e6<<std::endl;};
        const auto dialog=[&]()->app::BodyPropertiesDialog* {
            for(auto* value:window.findChildren<QDialog*>())if(value->isVisible())if(auto* typed=dynamic_cast<app::BodyPropertiesDialog*>(value))return typed;return nullptr;
        };
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());check(view,"Import View missing");
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_IMPORT_FACE_EDIT")) {
            const auto before=window.execute_console_command("documents").data;
            const auto count=view->mesh().triangles.size();
            for(int pass=0;pass<3;++pass) {
                const bool accept=pass==2;
                QTreeWidgetItem* row=nullptr;
                for(QTreeWidgetItemIterator it(import_tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole+3)=="part-container-entity"&&
                        (*it)->data(0,Qt::UserRole+6).toString().toStdString()==import_id)row=*it;
                check(row,"Missing geometry row");
                for(auto* up=row->parent();up;up=up->parent())up->setExpanded(true);
                import_tree->scrollToItem(row);flush();
                QTimer::singleShot(0,&window,[&window]{
                    auto* menu=window.findChild<QMenu*>("importGeometryMenu");
                    if(!menu)return;
                    auto* edit=menu->findChild<QAction*>("editImportedFaces");
                    if(!edit||!edit->isEnabled()){menu->close();return;}
                    menu->setActiveAction(edit);
                    QKeyEvent key(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                    QApplication::sendEvent(menu,&key);
                });
                import_tree->customContextMenuRequested(import_tree->visualItemRect(row).center());flush();
                auto* editor=window.findChild<QDialog*>("importedFaceEditor");
                check(editor&&editor->isVisible(),"Imported geometry menu did not open the editor");
                auto* toolbar=window.findChild<QToolBar*>("toolsToolbar");
                auto* erase=editor->findChild<QAction*>("eraseImportedFace");
                auto* remove=toolbar&&erase?qobject_cast<QToolButton*>(toolbar->widgetForAction(erase)):nullptr;
                check(remove&&remove->isVisible()&&editor->parentWidget()==view&&editor->size()==QSize(140,64),
                    "Missing right-side Delete face or unexpected properties window");
                if(accept)remove->click();
                std::optional<QPointF> hit;
                for(int y=16;y<view->height()&&!hit;y+=16)for(int x=16;x<view->width()&&!hit;x+=16)
                    if(!view->selection_candidates_at(QPointF(x,y)).empty())hit=QPointF(x,y);
                check(hit.has_value(),"No face pick in editor");
                for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                    QMouseEvent e(type,*hit,*hit,*hit,Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(view,&e);flush();
                }
                if(!pass) {
                    const auto center=QPointF(view->rect().center());
                    for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease,QEvent::MouseButtonDblClick}) {
                        QMouseEvent event(type,center,center,center,Qt::MiddleButton,
                            type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::MiddleButton,Qt::NoModifier);
                        QApplication::sendEvent(view,&event);flush();
                        if(type==QEvent::MouseButtonRelease)check(window.findChild<QDialog*>("importedFaceEditor"),
                            "A short middle click closed the import editor");
                    }
                    check(!window.findChild<QDialog*>("importedFaceEditor")&&before==window.execute_console_command("documents").data,
                        "Middle confirmation without edits failed or changed the document");
                    continue;
                }
                if(!accept)remove->click();
                flush();
                check(view->mesh().triangles.size()<count,"Face preview did not remove triangles");
                check(before==window.execute_console_command("documents").data,"Preview changed document");
                auto* button=view->findChild<QToolButton*>(accept?"importFaceOk":"importFaceCancel");
                check(button&&button->isVisible()&&!button->icon().isNull()&&view->rect().contains(button->mapTo(view,button->rect().center())),
                    "Missing import confirmation");
                button->click();flush();
                check(!window.findChild<QDialog*>("importedFaceEditor")&&toolbar->actions().size()>2,"Editor remained open");
                check(accept?view->mesh().triangles.size()<count:view->mesh().triangles.size()==count,"Incorrect face edit completion");
            }
            check(window.execute_console_command("undo").ok,"Undo failed");flush();
            check(view->mesh().triangles.size()==count,"Undo did not restore import");
            std::cout<<"Imported face editor: Tree, selection, eraser, Cancel, OK and Undo passed\n";
            return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_IMPORT_NAVIGATION_ONLY")) {
            const auto state=window.execute_console_command("documents").data;
            const auto revision=view->base_mesh_revision();
            const auto camera=view->camera_state();
            QCursor::setPos(window.mapToGlobal(QPoint(5,5)));flush();
            std::size_t segments=0;
            for(const auto& edge:view->mesh().original_references.edges)
                if(edge.reference.owner_id==import_id&&edge.points.size()>1)segments+=edge.points.size()-1;
            std::cout<<"Import navigation original_edges="<<view->mesh().original_references.edges.size()<<" selected_segments="<<segments<<" triangles="<<source_triangle_indices/3<<std::endl;
            const auto capture=qEnvironmentVariable("ZIMA_VERIFY_IMPORT_NAVIGATION_CAPTURE");
            const auto compare=qEnvironmentVariable("ZIMA_VERIFY_IMPORT_NAVIGATION_COMPARE");
            for(const auto mode:{viewer::DisplayMode::Wire,viewer::DisplayMode::ShadedWithEdges,viewer::DisplayMode::Shaded}) {
                view->set_display_mode(mode);
                for(const bool selected:{false,true}) {
                    view->clear_selection();if(selected)view->confirm_container(import_id);
                    std::vector<double> samples;
                    for(int frame=-3;frame<20;++frame) {
                        auto next=camera;
                        const auto rotation=QQuaternion::fromAxisAndAngle(0,1,0,float(std::max(0,frame)*2))*QQuaternion(camera[0],camera[1],camera[2],camera[3]);
                        next[0]=rotation.scalar();next[1]=rotation.x();next[2]=rotation.y();next[3]=rotation.z();
                        view->set_camera_state(next);
                        QElapsedTimer timer;timer.start();const auto image=view->grabFramebuffer();
                        if(frame>=0)samples.push_back(timer.nsecsElapsed()/1e6);
                        check(!image.isNull(),"Navigation has no framebuffer");
                        if(frame==0||frame==19) {
                            const auto name=QString("/mode-%1-selected-%2-frame-%3.png").arg(int(mode)).arg(selected).arg(frame);
                            if(!capture.isEmpty()){QDir().mkpath(capture);check(image.save(capture+name),"Cannot capture navigation frame");}
                            if(!compare.isEmpty()) {
                                const auto a=image.convertToFormat(QImage::Format_RGBA8888),b=QImage(compare+name).convertToFormat(QImage::Format_RGBA8888);
                                check(a.size()==b.size(),"Navigation framebuffer changed size");
                                int maximum=0;std::size_t changed=0;
                                for(int y=0;y<a.height();++y)for(int x=0;x<a.width();++x){bool difference=false;for(int channel=0;channel<4;++channel){const auto delta=std::abs(int(a.constScanLine(y)[4*x+channel])-int(b.constScanLine(y)[4*x+channel]));maximum=std::max(maximum,delta);difference|=delta!=0;}changed+=difference;}
                                std::cout<<"Navigation frame "<<name.toStdString()<<" changed_pixels="<<changed<<" maximum_channel_difference="<<maximum<<std::endl;
                                // The existing retained/fresh GPU oracle uses
                                // the same one-channel rounding tolerance.
                                check(maximum<=1,"Navigation rendering differs from baseline beyond GPU channel rounding");
                            }
                        }
                    }
                    std::sort(samples.begin(),samples.end());
                    std::cout<<"Import navigation mode="<<int(mode)<<" selected="<<selected<<" viewport="<<view->width()<<'x'<<view->height()<<" samples="<<samples.size()<<" median_ms="<<samples[10]<<" p90_ms="<<samples[18]<<std::endl;
                    check(window.execute_console_command("documents").data==state&&view->base_mesh_revision()==revision,"Navigation changed the document or republished geometry");
                }
            }
            view->clear_selection();view->set_camera_state(camera);flush();
            return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_IMPORT_STORED_FEATURE")) {
            const auto target=std::ranges::find_if(original.history|std::views::reverse,[](const auto& feature){return feature.feature_kind==document::FeatureKind::Feature&&feature.feature.type==document::FeatureType::Modeling;});
            check(target!=original.history.rend(),"Import has no stored modeling Feature");
            check(activate_test_body(application,window,body_id),"Cannot activate stored Feature Body");flush();
            const auto state=window.execute_console_command("documents").data;
            QTreeWidgetItem* row{};auto* tree=window.findChild<QTreeWidget*>("documentTree");
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="part-container"&&(*it)->data(0,Qt::UserRole).toString().toStdString()==target->id){row=*it;break;}
            check(row,"Stored Feature has no Tree row");window.show_tree_item_properties(row);flush();
            auto* editor=dynamic_cast<app::PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));
            check(editor&&editor->isVisible(),"Stored Feature Properties did not open");
            kernel::ViewerMesh expected;expected.edges=original.body_document(body_id).feature_preview_edges(*target);
            expected=original.place_body_mesh(std::move(expected),body_id);
            check(!expected.edges.empty()&&view->transient_edges().size()==expected.edges.size(),"Stored Feature has no complete wire preview");
            for(std::size_t i=0;i<expected.edges.size();++i) {
                const auto& a=view->transient_edges()[i].points;const auto& b=expected.edges[i].points;
                check(a.size()==b.size(),"Stored Feature wire changed sampling");
                for(std::size_t j=0;j<a.size();++j)check(std::hypot(std::hypot(a[j].x-b[j].x,a[j].y-b[j].y),a[j].z-b[j].z)<1e-7,"Stored Feature wire left its persisted Body frame");
            }
            std::cout<<"Stored Feature "<<target->name<<" wire_edges="<<expected.edges.size()<<" Properties and Body frame passed"<<std::endl;
            editor->reject();flush();check(window.execute_console_command("documents").data==state,"Stored Feature Cancel changed its document");return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_IMPORT_EXTRUSION_ONLY")) {
            qputenv("ZIMA_CPP_VERIFY_GPU_UPLOAD","1");view->setProperty("forceMeshUpload",true);view->repaint();flush();
            if(!qEnvironmentVariableIsSet("ZIMA_VERIFY_IMPORTED_BODY_FILE")) {
                const auto original_mesh=view->mesh();auto changed=original_mesh;
                check(!changed.vertices.empty(),"GPU invalidation fixture is empty");
                changed.vertices.front().x=0.;view->set_mesh(std::move(changed),false);view->repaint();flush();
                auto uploads=view->property("gpuMeshUploadCount").toULongLong();changed=view->mesh();
                changed.vertices.front().x=-0.;view->set_mesh(std::move(changed),false);view->repaint();flush();
                check(view->property("gpuMeshUploadCount").toULongLong()==uploads+1,"Signed-zero GPU input change failed to invalidate reuse");
                uploads=view->property("gpuMeshUploadCount").toULongLong();changed=view->mesh();
                changed.vertices.front().x=1.;view->set_mesh(std::move(changed),false);view->repaint();flush();
                check(view->property("gpuMeshUploadCount").toULongLong()==uploads+1,"Changed geometry failed to invalidate GPU reuse");
                view->set_mesh(original_mesh,false);view->repaint();flush();
            }
            check(activate_test_body(application,window,body_id),"Cannot activate imported Body for Extrusion");flush();
            const auto feature_dialog=[&]()->app::PrimitivePropertiesDialog* {
                for(auto* value:window.findChildren<QDialog*>())if(value->isVisible())
                    if(auto* typed=dynamic_cast<app::PrimitivePropertiesDialog*>(value))return typed;
                return nullptr;
            };
            const auto open=[&] {
                QElapsedTimer timer;timer.start();
                auto* action=window.findChild<QAction*>(qEnvironmentVariableIsSet("ZIMA_VERIFY_IMPORT_FEATURE_PREVIEW")
                    ? "featurePrototypeAction" : "extrusionAction");
                check(action&&action->isEnabled(),"Extrusion is unavailable in imported Body");action->trigger();flush();
                check(feature_dialog(),"Extrusion over import did not open");
                check(view->mesh().triangles.size()>=source_triangle_indices,"Extrusion hid imported context");
                std::cout<<"Imported Feature open_ms="<<timer.nsecsElapsed()/1e6<<std::endl;
            };
            open();feature_dialog()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_IMPORT_PLANE_VISIBILITY")){
                const auto state=window.execute_console_command("documents").data;const auto camera=view->camera_state();open();
                for(int row=2;row>=0;--row){auto* table=feature_dialog()->findChild<QTableWidget*>("primitiveReferenceTable");auto* indicator=table?table->cellWidget(row,0):nullptr;auto* remove=indicator?indicator->findChild<QPushButton*>():nullptr;if(remove&&remove->isVisible())remove->click();flush();}
                auto* table=feature_dialog()->findChild<QTableWidget*>("primitiveReferenceTable");check(table,"Extrusion reference table missing");table->cellClicked(0,1);flush();
                std::optional<QPointF> hit;viewer::ViewerCandidate offered;std::size_t offered_index{};
                std::unordered_set<std::string> cut_planes;
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_IMPORT_DRAWN_CUT"))
                    for(const auto& face:local.original_references.triangle_references)
                        if(face.owner_id==import_id&&face.surface&&face.surface->kind==kernel::SurfaceGeometry::Kind::Plane)
                            cut_planes.insert(face.semantic_key);
                for(int y=16;y<view->height()&&!hit;y+=16)for(int x=16;x<view->width()&&!hit;x+=16){const auto candidates=view->selection_candidates_at({double(x),double(y)});const auto face=std::ranges::find_if(candidates,[&](const auto& candidate){return candidate.kind==viewer::CandidateKind::Face&&candidate.owner_id==import_id&&(!qEnvironmentVariableIsSet("ZIMA_VERIFY_IMPORT_DRAWN_CUT")||cut_planes.contains(candidate.semantic_key));});if(face!=candidates.end()){hit=QPointF(x,y);offered=*face;offered_index=static_cast<std::size_t>(face-candidates.begin());}}
                check(hit.has_value(),"No imported face can be entered for Extrusion");
                std::optional<kernel::Vec3> clicked_scene_point;
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_IMPORT_FEATURE_PREVIEW")) {
                    const auto ray=view->ray_at(*hit);check(ray.has_value(),"First STEP reference has no View ray");
                    clicked_scene_point=app::confirmed_face_hit(view->candidate_face_triangles(offered),ray->first,ray->second);
                    check(clicked_scene_point.has_value(),"First STEP reference has no hit on the offered face");
                }
                QMouseEvent move(QEvent::MouseMove,*hit,*hit,*hit,Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&move);flush();
                for(std::size_t index=0;index<offered_index;++index){QMouseEvent press(QEvent::MouseButtonPress,*hit,*hit,*hit,Qt::RightButton,Qt::RightButton,Qt::NoModifier);QMouseEvent release(QEvent::MouseButtonRelease,*hit,*hit,*hit,Qt::RightButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&press);QApplication::sendEvent(view,&release);flush();}
                check(view->offered_candidate()==offered,"Extrusion did not offer the exact imported face");
                auto* workspace_status=window.findChild<QLabel*>("workspaceState");
                const auto hovered_reference_status=workspace_status
                    ? workspace_status->text() : QString{};
                const auto* imported_feature=original.find_container(import_id);
                check(workspace_status && imported_feature &&
                        hovered_reference_status.contains(
                            QString::fromStdString(original.name)) &&
                        hovered_reference_status.contains(
                            QString::fromStdString(imported_feature->name)) &&
                        hovered_reference_status.count(QStringLiteral(" — "))>=2,
                    "Placement hover status does not identify Part, feature and face");
                QElapsedTimer reference_timer;reference_timer.start();
                QMouseEvent press(QEvent::MouseButtonPress,*hit,*hit,*hit,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);QMouseEvent release(QEvent::MouseButtonRelease,*hit,*hit,*hit,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&press);QApplication::sendEvent(view,&release);flush();
                std::cout<<"Imported face confirmation_ms="<<reference_timer.nsecsElapsed()/1e6<<std::endl;
                const auto pending=feature_dialog()->pending_value();check(!pending.placement.references.empty()&&pending.placement.references.front().owner_id==offered.owner_id,"Extrusion lost the clicked source identity");
                const auto short_reference_label=table->item(0,1)
                    ? table->item(0,1)->text() : QString{};
                check(short_reference_label.startsWith(QStringLiteral("1. ")) &&
                        !short_reference_label.contains(QStringLiteral(" — ")) &&
                        hovered_reference_status.endsWith(
                            short_reference_label.sliced(3)),
                    "Placement field does not keep the short numbered geometry label");
                const auto verify_placement_dimensions=[&](const document::Placement* solved=nullptr) {
                    auto value=feature_dialog()->pending_value();
                    if(solved)value.placement=*solved;
                    const auto dimensions=document::container_placement_dimensions(value.id,value.placement,local.original_references);
                    const auto rotation=owner->scope.rotation_degrees(),translation=owner->scope.translation();
                    const auto point=[&](kernel::Vec3 p) {
                        // Independent Rz * Ry * Rx, including nonidentity Body rotations.
                        constexpr double radians=std::numbers::pi/180.;
                        const auto rotate=[](double& a,double& b,double angle){const auto first=a;a=first*std::cos(angle)-b*std::sin(angle);b=first*std::sin(angle)+b*std::cos(angle);};
                        rotate(p.y,p.z,rotation.x*radians);rotate(p.z,p.x,rotation.y*radians);rotate(p.x,p.y,rotation.z*radians);
                        return kernel::Vec3{p.x+translation.x,p.y+translation.y,p.z+translation.z};
                    };
                    const auto close=[](kernel::Vec3 a,kernel::Vec3 b){return std::hypot(std::hypot(a.x-b.x,a.y-b.y),a.z-b.z)<1e-7;};
                    std::size_t checked{};
                    for(const auto& expected:dimensions) {
                        if(std::abs(expected.value)<=1e-12)continue;
                        // Profile commands publish live dimensions through the
                        // lightweight overlay so placement edits do not upload
                        // the complete STEP body again. Resolve the reference
                        // through the View's common dimension contract instead
                        // of inspecting only its persisted base packet.
                        view->confirm_reference(expected.reference.owner_id,
                            expected.reference.semantic_key,
                            expected.reference.instance_path,
                            viewer::CandidateKind::Dimension);
                        const auto dimension_candidate=view->confirmed_candidate();
                        check(dimension_candidate.has_value()&&
                            dimension_candidate->kind==viewer::CandidateKind::Dimension,
                            "Placement dimension disappeared from the first-reference preview");
                        const auto source=view->dimension_source(*dimension_candidate);
                        check(source.has_value(),"Placement dimension has no authored display source");
                        const auto actual_value=view->candidate_dimension_value(
                            *dimension_candidate);
                        // The viewer may arrange annotation lines around model
                        // bounds. Its witnesses and pre-layout source must use
                        // the same Body frame as the selected support.
                        const bool matches=actual_value.has_value()&&
                            std::abs(*actual_value-expected.value)<1e-7&&
                            close(source->witness_first,point(expected.witness_first))&&
                            close(source->witness_second,point(expected.witness_second))&&
                            close(source->line_first,point(expected.line_first))&&
                            close(source->line_second,point(expected.line_second));
                        if(!matches) {
                            std::cerr.precision(17);
                            std::cerr<<"Imported dimension mismatch key="<<expected.reference.semantic_key
                                <<" expected_value="<<expected.value<<" actual_value="<<actual_value.value_or(-1)<<std::endl;
                            const auto report=[&](const char* label,kernel::Vec3 actual,kernel::Vec3 expected_point) {
                                const auto target=point(expected_point);
                                std::cerr<<label<<" actual=["<<actual.x<<','<<actual.y<<','<<actual.z
                                    <<"] expected=["<<target.x<<','<<target.y<<','<<target.z<<']'<<std::endl;
                            };
                            report("witness_first",source->witness_first,expected.witness_first);
                            report("witness_second",source->witness_second,expected.witness_second);
                            report("line_first",source->line_first,expected.line_first);
                            report("line_second",source->line_second,expected.line_second);
                        }
                        check(matches,"Placement dimension uses a different Body frame from its selected reference");
                        view->clear_selection();
                        ++checked;
                    }
                    return checked;
                };
                verify_placement_dimensions();
                std::cout<<"First reference placement=["<<pending.placement.x<<','<<pending.placement.y<<','<<pending.placement.z<<"] extent handles="<<view->extent_manipulators().size()<<std::endl;
                for(const auto& handle:view->extent_manipulators())
                    std::cout<<"Extent origin=["<<handle.origin.x<<','<<handle.origin.y<<','<<handle.origin.z<<"] direction=["<<handle.direction.x<<','<<handle.direction.y<<','<<handle.direction.z<<"] length="<<handle.length<<std::endl;
                const auto capture=qEnvironmentVariable("ZIMA_VERIFY_IMPORT_PLANE_CAPTURE");if(!capture.isEmpty()){view->repaint();flush();check(window.grab().save(capture),"Cannot capture imported Extrusion plane");}
                const auto visible_edge=[&](const auto& predicate)->const kernel::ViewerEdge* {
                    const auto base=std::ranges::find_if(view->mesh().edges,predicate);
                    if(base!=view->mesh().edges.end())return &*base;
                    const auto& overlay=view->transient_context_mesh().edges;
                    const auto transient=std::ranges::find_if(overlay,predicate);
                    return transient==overlay.end()?nullptr:&*transient;
                };
                const auto plane=visible_edge([&](const auto& edge){return edge.reference.owner_id==pending.feature_id&&edge.reference.semantic_key=="border";});
                if(!plane){
                    std::cerr<<"Missing work plane: selected="<<offered.owner_id<<':'<<offered.semantic_key<<" pending="<<pending.id<<" feature="<<pending.feature_id<<" refs="<<pending.placement.references.size()<<std::endl;
                    for(const auto& reference:pending.placement.references)std::cerr<<"Plane reference "<<reference.owner_id<<':'<<reference.semantic_key<<" role="<<reference.orientation_role<<" orientation="<<reference.orientation_drives_rotation<<std::endl;
                    for(const auto& edge:view->mesh().edges)if(edge.reference.semantic_key=="border")std::cerr<<"Other plane border "<<edge.reference.owner_id<<std::endl;
                    for(const auto& edge:view->transient_context_mesh().edges)if(edge.reference.semantic_key=="border")std::cerr<<"Other transient plane border "<<edge.reference.owner_id<<std::endl;
                    for(auto* label:feature_dialog()->findChildren<QLabel*>())if(!label->text().isEmpty())std::cerr<<"Plane properties label "<<label->text().toStdString()<<std::endl;
                }
                check(plane&&plane->points.size()==5,"Extrusion work plane has no visible border carrier");
                const auto plane_reference=plane->reference;
                const auto initial_border=plane->points;
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_IMPORT_FEATURE_PREVIEW")) {
                    const kernel::Vec3 center{(initial_border[0].x+initial_border[2].x)/2,
                        (initial_border[0].y+initial_border[2].y)/2,(initial_border[0].z+initial_border[2].z)/2};
                    check(!view->extent_manipulators().empty(),"First STEP support lost its extent handle");
                    for(const auto& handle:view->extent_manipulators())
                        check(std::hypot(std::hypot(handle.origin.x-center.x,handle.origin.y-center.y),
                            handle.origin.z-center.z)<1e-7,"First STEP extent is displaced from its resolved work plane");
                    const auto& handle=view->extent_manipulators().front();
                    auto expected_origin=*clicked_scene_point;
                    const auto& scene_faces=view->mesh().original_references.triangle_references;
                    const auto support=std::ranges::find_if(scene_faces,[&](const auto& face){return face.owner_id==offered.owner_id&&face.semantic_key==offered.semantic_key&&face.instance_path==offered.instance_path;});
                    if(support!=scene_faces.end()&&support->surface&&support->surface->kind==kernel::SurfaceGeometry::Kind::Plane) {
                        // The approved one-plane contract projects the owning
                        // Body Origin; only curved supports retain the pick seed.
                        const auto origin=owner->scope.translation();
                        const auto& surface=*support->surface;const auto n=surface.axis;
                        const auto distance=((surface.origin.x-origin.x)*n.x+(surface.origin.y-origin.y)*n.y+(surface.origin.z-origin.z)*n.z)/(n.x*n.x+n.y*n.y+n.z*n.z);
                        expected_origin={origin.x+distance*n.x,origin.y+distance*n.y,origin.z+distance*n.z};
                    }
                    check(std::hypot(handle.origin.x-expected_origin.x,
                        handle.origin.y-expected_origin.y,handle.origin.z-expected_origin.z)<1e-5,
                        "First STEP extent disagrees with its planar Origin projection or curved pick seed");
                }
                const auto& geometry=view->mesh().original_references;
                const auto source_plane=std::ranges::find_if(geometry.triangle_references,[&](const auto& value){return value.owner_id==offered.owner_id&&value.semantic_key==offered.semantic_key&&value.instance_path==offered.instance_path;});
                check(source_plane!=geometry.triangle_references.end(),"Clicked imported face has no persisted source geometry");
                const auto triangle=static_cast<std::size_t>(source_plane-geometry.triangle_references.begin());
                const auto first=geometry.vertices.at(geometry.triangles.at(triangle*3)),second=geometry.vertices.at(geometry.triangles.at(triangle*3+1)),third=geometry.vertices.at(geometry.triangles.at(triangle*3+2));
                const kernel::Vec3 a{second.x-first.x,second.y-first.y,second.z-first.z},b{third.x-first.x,third.y-first.y,third.z-first.z};
                kernel::Vec3 normal{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};const auto length=std::hypot(std::hypot(normal.x,normal.y),normal.z);check(length>1e-12,"Imported support plane is degenerate");normal={normal.x/length,normal.y/length,normal.z/length};
                kernel::Vec3 equation_origin=first;
                if(source_plane->surface){
                    const auto& surface=*source_plane->surface;
                    if(surface.kind==kernel::SurfaceGeometry::Kind::Plane){equation_origin=surface.origin;normal=surface.axis;}
                    else {
                        equation_origin={(initial_border[0].x+initial_border[2].x)/2,(initial_border[0].y+initial_border[2].y)/2,(initial_border[0].z+initial_border[2].z)/2};
                        const kernel::Vec3 delta{equation_origin.x-surface.origin.x,equation_origin.y-surface.origin.y,equation_origin.z-surface.origin.z};const auto axial=delta.x*surface.axis.x+delta.y*surface.axis.y+delta.z*surface.axis.z;
                        normal={delta.x-axial*surface.axis.x,delta.y-axial*surface.axis.y,delta.z-axial*surface.axis.z};const auto radial=std::hypot(std::hypot(normal.x,normal.y),normal.z);
                        const auto slope=surface.kind==kernel::SurfaceGeometry::Kind::Cone?std::tan(surface.semi_angle):0.;check(radial>1e-12&&std::abs(radial-surface.radius-axial*slope)<1e-7,"Tangent work-plane origin left its exact analytic support");
                        normal={normal.x/radial-slope*surface.axis.x,normal.y/radial-slope*surface.axis.y,normal.z/radial-slope*surface.axis.z};const auto norm=std::hypot(std::hypot(normal.x,normal.y),normal.z);normal={normal.x/norm,normal.y/norm,normal.z/norm};
                    }
                }
                const kernel::Vec3 u{initial_border[1].x-initial_border[0].x,initial_border[1].y-initial_border[0].y,initial_border[1].z-initial_border[0].z},v{initial_border[2].x-initial_border[1].x,initial_border[2].y-initial_border[1].y,initial_border[2].z-initial_border[1].z};
                const auto orientation=(u.y*v.z-u.z*v.y)*normal.x+(u.z*v.x-u.x*v.z)*normal.y+(u.x*v.y-u.y*v.x)*normal.z;const auto offset_sign=orientation<0?-1.:1.;
                for(const double offset:{0.,3.,-2.,0.}){
                    if(pending.feature_kind==document::FeatureKind::Feature)
                        check(feature_dialog()->set_inline_parameter_value("profile_offset",offset),"Feature profile offset is not editable");
                    else feature_dialog()->set_profile_offset_and_forward_length(offset,10);
                    flush();const auto border=visible_edge([&](const auto& edge){return edge.reference==plane_reference;});check(border&&border->points.size()==5,"Successive offset edits lost the work plane identity");
                    verify_placement_dimensions();
                    for(const auto& point:border->points){const auto distance=(point.x-equation_origin.x)*normal.x+(point.y-equation_origin.y)*normal.y+(point.z-equation_origin.z)*normal.z;check(std::abs(distance-offset_sign*offset)<1e-7,"Work plane border does not satisfy its independent signed source equation");}
                    if(pending.feature_kind==document::FeatureKind::Feature) {
                        const auto& points=border->points;
                        const kernel::Vec3 center{(points[0].x+points[2].x)/2,
                            (points[0].y+points[2].y)/2,(points[0].z+points[2].z)/2};
                        for(const auto& handle:view->extent_manipulators())
                            check(std::hypot(std::hypot(handle.origin.x-center.x,handle.origin.y-center.y),
                                handle.origin.z-center.z)<1e-7,"Successive offset edits displaced the extent handle");
                    }
                    check(window.execute_console_command("documents").data==state,"Transient plane edit changed the document");
                }
                if(pending.feature_kind==document::FeatureKind::Feature) {
                    const auto revision=view->base_mesh_revision();
                    for(const double length:{25.,75.,50.}) {
                        check(feature_dialog()->set_inline_parameter_value("side0_length",length),"Feature length is not editable");flush();
                        check(view->extent_manipulators().size()==1&&view->extent_manipulators().front().length==length,
                            "Successive length edits did not update the placed extent");
                        check(view->base_mesh_revision()==revision&&window.execute_console_command("documents").data==state,
                            "Length-only preview republished the base mesh or changed the document");
                    }
                }
                // A first face click can legitimately produce only zero
                // placement values. Exercise a nonzero dimension explicitly
                // instead of depending on which face the View offers first.
                const auto offset_plane=std::ranges::find_if(local.original_references.triangle_references,
                    [&](const auto& face){return face.owner_id==offered.owner_id&&face.semantic_key==offered.semantic_key&&
                        face.surface&&face.surface->kind==kernel::SurfaceGeometry::Kind::Plane;});
                if(offset_plane!=local.original_references.triangle_references.end())for(const double offset:{2.5,0.}) {
                    // Pending numeric values are solver inputs, not necessarily
                    // its complete output along free coordinates. Predict this
                    // one-plane solution from the input before editing, using
                    // the exact independent signed plane projection equation.
                    auto expected=feature_dialog()->pending_value().placement;
                    expected.references.front().offset=offset;
                    const auto& surface=*offset_plane->surface;
                    const auto length=std::hypot(surface.axis.x,surface.axis.y,surface.axis.z);
                    check(length>1e-12,"Imported offset plane has no normal");
                    // Offset follows the authored face side, which may be
                    // reversed relative to its analytic surface's axis.
                    const auto sign=surface.reversed?-1.:1.;
                    const kernel::Vec3 n{sign*surface.axis.x/length,sign*surface.axis.y/length,sign*surface.axis.z/length};
                    const auto delta=offset-((expected.x-surface.origin.x)*n.x+
                        (expected.y-surface.origin.y)*n.y+(expected.z-surface.origin.z)*n.z);
                    expected.x+=delta*n.x;expected.y+=delta*n.y;expected.z+=delta*n.z;
                    check(feature_dialog()->set_inline_parameter_value("placement:reference_offset:0",offset),
                        "First imported reference offset is not editable");flush();
                    const auto checked=verify_placement_dimensions(&expected);
                    if(offset!=0)check(checked>0,"Nonzero imported reference offset has no visible dimension");
                }
                check(window.execute_console_command("documents").data==state,
                    "Imported reference offset preview changed the document");
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_IMPORT_MULTIPLE_REFERENCES")) {
                    for(std::size_t row=1;row<3;++row) {
                        const auto value=feature_dialog()->pending_value();
                        std::optional<document::ConstructionReference> next;
                        for(const auto& face:local.original_references.triangle_references) {
                            if(face.owner_id!=import_id||!face.surface||face.surface->kind!=kernel::SurfaceGeometry::Kind::Plane)continue;
                            document::ConstructionReference reference;reference.owner_id=face.owner_id;reference.semantic_key=face.semantic_key;
                            reference.supports_offset=true;
                            if(std::ranges::any_of(value.placement.references,[&](const auto& existing){return existing.owner_id==reference.owner_id&&existing.semantic_key==reference.semantic_key;}))continue;
                            bool well_conditioned=true;
                            std::vector<kernel::Vec3> normals;
                            for(const auto& existing:value.placement.references) {
                                if(existing.orientation_only)continue;
                                const auto support=std::ranges::find_if(local.original_references.triangle_references,[&](const auto& candidate){return candidate.owner_id==existing.owner_id&&candidate.semantic_key==existing.semantic_key;});
                                if(support==local.original_references.triangle_references.end()||!support->surface)continue;
                                normals.push_back(support->surface->axis);
                                const auto a=support->surface->axis,b=face.surface->axis;
                                if(std::abs(a.x*b.x+a.y*b.y+a.z*b.z)>.9)well_conditioned=false;
                            }
                            if(normals.size()>=2) {
                                const auto a=normals[0],b=normals[1],c=face.surface->axis;
                                if(std::abs((a.y*b.z-a.z*b.y)*c.x+(a.z*b.x-a.x*b.z)*c.y+(a.x*b.y-a.y*b.x)*c.z)<.1)well_conditioned=false;
                            }
                            if(!well_conditioned)continue;
                            auto proposed=value.placement.references;proposed.push_back(reference);
                            const kernel::Vec3 origin{value.placement.x,value.placement.y,value.placement.z};
                            if(document::point_constraint_remaining_dof(proposed,local.original_references,origin)!=2-int(row))continue;
                            reference.measured_offset=document::measure_placement_reference_offset(reference,local.original_references,origin);
                            next=std::move(reference);break;
                        }
                        check(next.has_value(),"Import has no independent next planar reference");
                        check(feature_dialog()->set_reference(row,*next,QString::fromStdString(next->semantic_key)),"Cannot enter another independent STEP face");flush();
                        verify_placement_dimensions();
                        for(const double offset:{0.,3.,-2.,0.}) {
                            check(feature_dialog()->set_inline_parameter_value("placement:reference_offset:"+std::to_string(row),offset),"Reference offset is not editable");flush();
                            verify_placement_dimensions();
                            const auto resolved=feature_dialog()->pending_value();
                            const auto& reference=resolved.placement.references.at(row);
                            const auto face=std::ranges::find_if(local.original_references.triangle_references,[&](const auto& candidate){return candidate.owner_id==reference.owner_id&&candidate.semantic_key==reference.semantic_key;});
                            check(face!=local.original_references.triangle_references.end()&&face->surface,"Reference lost its original STEP plane");
                            const auto& surface=*face->surface;const auto p=kernel::Vec3{resolved.placement.x,resolved.placement.y,resolved.placement.z};
                            const auto distance=(p.x-surface.origin.x)*surface.axis.x+(p.y-surface.origin.y)*surface.axis.y+(p.z-surface.origin.z)*surface.axis.z;
                            check(std::abs(std::abs(distance)-std::abs(offset))<1e-7,"Reference offset disagrees with its independent source plane equation");
                            check(window.execute_console_command("documents").data==state,"Additional reference preview changed the document");
                        }
                    }
                }
                std::cout<<"Imported Extrusion plane reference="<<offered.semantic_key<<" border=";for(const auto& point:initial_border)std::cout<<'['<<point.x<<','<<point.y<<','<<point.z<<']';std::cout<<std::endl;
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_IMPORT_DRAWN_FEATURE")) {
                    const auto draft=feature_dialog()->pending_value();
                    const auto border=visible_edge([&](const auto& edge){return edge.reference==plane_reference;});
                    check(border,"Drawn Feature lost its work plane");
                    const auto points=border->points;
                    sketcher::Sketch plane=sketcher::Sketch::create_default();
                    plane.plane_reference_owner_id="independent-view-plane";
                    plane.resolved_origin={(points[0].x+points[2].x)/2,(points[0].y+points[2].y)/2,(points[0].z+points[2].z)/2};
                    const auto unit=[](kernel::Vec3 p){const auto n=std::hypot(std::hypot(p.x,p.y),p.z);return kernel::Vec3{p.x/n,p.y/n,p.z/n};};
                    plane.resolved_x_axis=unit({points[1].x-points[0].x,points[1].y-points[0].y,points[1].z-points[0].z});
                    plane.resolved_y_axis=unit({points[2].x-points[1].x,points[2].y-points[1].y,points[2].z-points[1].z});
                    const auto x=plane.resolved_x_axis,y=plane.resolved_y_axis;
                    plane.resolved_normal={x.y*y.z-x.z*y.y,x.z*y.x-x.x*y.z,x.x*y.y-x.y*y.x};
                    feature_dialog()->findChild<QPushButton*>("featureSketchButton")->click();flush();
                    check(!feature_dialog(),"Imported Feature did not enter Sketcher");
                    QEventLoop animation;QTimer::singleShot(950,&animation,&QEventLoop::quit);animation.exec();flush();
                    const bool cut=qEnvironmentVariableIsSet("ZIMA_VERIFY_IMPORT_DRAWN_CUT");
                    if(cut) {
                        // Zoom to the selected support while preserving the
                        // Sketcher's ordinary perpendicular camera orientation.
                        // Draw around the actual face hit: the projected Body
                        // Origin need not lie inside that face's trimmed domain.
                        const kernel::Vec3 delta{clicked_scene_point->x-plane.resolved_origin.x,
                            clicked_scene_point->y-plane.resolved_origin.y,clicked_scene_point->z-plane.resolved_origin.z};
                        const auto cx=delta.x*x.x+delta.y*x.y+delta.z*x.z;
                        const auto cy=delta.x*y.x+delta.y*y.y+delta.z*y.z;
                        view->fit_points({plane.world_point(cx-20,cy-20),plane.world_point(cx+20,cy-20),
                            plane.world_point(cx+20,cy+20),plane.world_point(cx-20,cy+20)});flush();
                    }
                    const auto click=[&](QPointF p) {
                        for(const auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                            QMouseEvent event(type,p,QPointF(view->mapToGlobal(p.toPoint())),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                                type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                            QApplication::sendEvent(view,&event);flush();
                        }
                    };
                    const QPointF first_click=cut?QPointF(view->width()*.5-35,view->height()*.5-25):
                        QPointF(view->width()*.45,view->height()*.45);
                    const QPointF second_click=first_click+(cut?QPointF(70,50):QPointF(95,65));
                    std::array<kernel::Vec3,2> corners;
                    for(int i=0;i<2;++i) {
                        const auto ray=view->ray_at(i?second_click:first_click);check(ray.has_value(),"Imported Sketch has no View ray");
                        const auto p=plane.intersect_ray(ray->first,ray->second);check(p.has_value(),"Imported Sketch ray misses its plane");
                        corners[i]=plane.world_point((*p)[0],(*p)[1]);
                    }
                    window.findChild<QAction*>("sketchRectangleAction")->trigger();flush();click(first_click);click(second_click);
                    std::vector<kernel::Vec3> authored;
                    for(const auto& edge:view->mesh().edges)if(edge.reference.owner_id==draft.feature.sketch_id&&edge.reference.semantic_key.starts_with("segment:"))
                        authored.insert(authored.end(),edge.points.begin(),edge.points.end());
                    check(authored.size()>=8,"Imported Sketcher did not expose its drawn rectangle");
                    for(const auto p:authored)check(std::abs((p.x-plane.resolved_origin.x)*plane.resolved_normal.x+(p.y-plane.resolved_origin.y)*plane.resolved_normal.y+(p.z-plane.resolved_origin.z)*plane.resolved_normal.z)<1e-5,"Drawn Sketch left the independent STEP support plane");
                    window.findChild<QAction*>("finishSketchAction")->trigger();flush();
                    check(feature_dialog()&&feature_dialog()->pending_value().id==draft.id,"Imported Sketch did not return to its pending Feature");
                    check(view->transient_edges().size()==16,"Imported Feature lost its drawn rectangle wire");
                    // Snapping can legitimately move the raw ray intersection.
                    // Compare with the actual authored Sketcher points instead.
                    for(const auto corner:authored)check(std::ranges::any_of(view->transient_edges(),[&](const auto& edge){return std::ranges::any_of(edge.points,[&](const auto& p){return std::hypot(std::hypot(p.x-corner.x,p.y-corner.y),p.z-corner.z)<1e-5;});}),"Imported wire left the authored Sketch plane");
                    for(const double length:{25.,75.,50.}) {
                        feature_dialog()->findChild<QDoubleSpinBox*>("featureSideValue0")->setValue(length);flush();
                        check(view->transient_edges().size()==16,"Length editing lost imported profile wire");
                        double maximum=0;
                        for(const auto& edge:view->transient_edges())for(const auto p:edge.points)maximum=std::max(maximum,std::abs((p.x-plane.resolved_origin.x)*plane.resolved_normal.x+(p.y-plane.resolved_origin.y)*plane.resolved_normal.y+(p.z-plane.resolved_origin.z)*plane.resolved_normal.z));
                        check(std::abs(maximum-length)<1e-5,"Imported wire length does not match its independent work-plane equation");
                    }
                    if(cut) {
                        feature_dialog()->findChild<QPushButton*>("featureSubtract")->click();
                        feature_dialog()->findChild<QCheckBox*>("featureSymmetric")->setChecked(false);
                        double reach=1+std::hypot(plane.resolved_origin.x,plane.resolved_origin.y,plane.resolved_origin.z);
                        const auto translation=owner->scope.translation();
                        reach+=std::hypot(translation.x,translation.y,translation.z);
                        double radius{};
                        for(const auto p:local.vertices)radius=std::max(radius,std::hypot(p.x,p.y,p.z));
                        reach+=radius;
                        for(int side=0;side<2;++side) {
                            feature_dialog()->findChild<QComboBox*>(QString("featureSideMode%1").arg(side))->setCurrentIndex(1);
                            feature_dialog()->findChild<QComboBox*>(QString("featureSideEnd%1").arg(side))->setCurrentIndex(0);
                            feature_dialog()->findChild<QDoubleSpinBox*>(QString("featureSideValue%1").arg(side))->setValue(reach);
                        }
                        flush();
                        const auto cut_definition=feature_dialog()->pending_value();
                        check(cut_definition.combine_mode==document::CombineMode::Subtract,"Imported cut is not subtractive");
                        QElapsedTimer timer;timer.start();
                        feature_dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                        std::cout<<"Imported cut OK_ms="<<timer.nsecsElapsed()/1e6<<std::endl;
                        if(feature_dialog())for(auto* label:feature_dialog()->findChildren<QLabel*>())
                            if(!label->text().isEmpty())std::cerr<<"Cut dialog: "<<label->text().toStdString()<<std::endl;
                        check(!feature_dialog(),"Imported cut did not calculate and commit on its first OK");
                        run("save");
                        std::vector<kernel::BodyResult> cut_bodies;
                        const auto saved=document::PartDocument::load(path,&cut_bodies);
                        const auto* feature=saved.find_container(draft.id);
                        check(feature&&feature->combine_mode==document::CombineMode::Subtract&&
                            feature->placement.references==cut_definition.placement.references,
                            "Imported cut lost its operation or exact placement references");
                        check(saved.history.size()==original.history.size()+1&&!cut_bodies.empty()&&
                            cut_bodies.back().calculation_errors.empty(),"Imported cut saved an unresolved result");
                        const auto digest=[](const kernel::BodyResult& body) {
                            // Hash the complete lossless packed packet. Expanding
                            // every repeated exact surface just for this oracle
                            // used tens of GB on the representative imported Part.
                            document::CacheStorageSources sources;
                            auto packet=document::serialize_body_result(body,false,true,nullptr,true,&sources);
                            const auto text=document::pack_cache_storage(std::move(packet),&sources).dump();
                            return QCryptographicHash::hash(QByteArrayView(text.data(),static_cast<qsizetype>(text.size())),
                                QCryptographicHash::Sha256);
                        };
                        const auto expected=digest(cut_bodies.back());cut_bodies.clear();
                        const auto same_sketches=[](const auto& a,const auto& b) {
                            return a.size()==b.size()&&std::equal(a.begin(),a.end(),b.begin(),
                                [](const auto& first,const auto& second){return first.serialized_json()==second.serialized_json();});
                        };
                        run("undo");run("save");
                        const auto undone=document::PartDocument::load(path);
                        check(undone.history==original.history&&same_sketches(undone.sketches,original.sketches),
                            "Imported cut Undo did not restore the authored input");
                        run("redo");run("save");
                        std::vector<kernel::BodyResult> redone_bodies;
                        const auto redone=document::PartDocument::load(path,&redone_bodies);
                        check(redone.history==saved.history&&same_sketches(redone.sketches,saved.sketches)&&
                            !redone_bodies.empty()&&digest(redone_bodies.back())==expected,
                            "Imported cut Redo/reopen changed the complete result or authored definition");
                        run("close");timer.restart();
                        check(window.open_document_path(QString::fromStdWString(path.wstring())),"Cannot reopen imported cut");flush();
                        std::cout<<"Imported cut reopen_ms="<<timer.nsecsElapsed()/1e6<<std::endl;
                        const auto capture=qEnvironmentVariable("ZIMA_VERIFY_IMPORT_CUT_CAPTURE");
                        if(!capture.isEmpty())check(window.grab().save(capture),"Cannot capture imported cut");
                        // Ordinary editing may defer costly adaptive analysis.
                        // Verify material independently after the timed UI/IO
                        // actions without changing the saved pending-analysis state.
                        auto measured=redone_bodies.back();kernel::OcctKernel analysis_kernel;
                        timer.restart();analysis_kernel.ensure_body_properties(measured);
                        std::cout<<"Imported cut explicit_analysis_ms="<<timer.nsecsElapsed()/1e6
                            <<" volume_before="<<original_volume<<" volume_after="<<measured.volume<<std::endl;
                        check(measured.physical_properties_current&&measured.volume>0&&measured.volume<original_volume,
                            "Imported cut did not remove a proper subset of the original material");
                        std::cout<<"Imported drawn cut, exact references, material removal, Undo/Redo and native reopen passed"<<std::endl;
                        return 0;
                    }
                    feature_dialog()->reject();flush();check(window.execute_console_command("documents").data==state,"Imported draft Cancel committed a transaction");
                    std::cout<<"Imported drawn profile wire, repeated lengths and Cancel passed"<<std::endl;return 0;
                }
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_IMPORT_EMPTY_FEATURE_OK")) {
                    QElapsedTimer timer;timer.start();
                    feature_dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                    std::cout<<"Empty Feature OK ms="<<timer.nsecsElapsed()/1e6
                        <<" dialog_open="<<(feature_dialog()!=nullptr)<<std::endl;
                    if(feature_dialog()) {
                        check(window.execute_console_command("documents").data==state,"Rejected empty Feature changed the document");
                        feature_dialog()->reject();flush();return 0;
                    }
                    run("save");
                    std::vector<kernel::BodyResult> saved_bodies;
                    const auto saved=document::PartDocument::load(path,&saved_bodies);
                    check(saved.find_container(pending.id),"Accepted empty Feature was not persisted");
                    std::cout<<"Empty Feature saved; errors="<<(saved_bodies.empty()?0:saved_bodies.back().calculation_errors.size())<<std::endl;
                    run("close");
                    check(window.open_document_path(QString::fromStdWString(path.wstring())),"Cannot reopen saved empty Feature");flush();
                    QTreeWidgetItem* row{};
                    {
                        auto* tree=window.findChild<QTreeWidget*>("documentTree");
                        for(QTreeWidgetItemIterator it(tree);*it;++it)
                            if((*it)->data(0,Qt::UserRole+3)=="part-container" &&
                                (*it)->data(0,Qt::UserRole).toString().toStdString()==pending.id) {row=*it;break;}
                    }
                    check(row,"Saved empty Feature has no Tree row");
                    std::cout<<"Opening saved empty Feature Properties"<<std::endl;
                    window.show_tree_item_properties(row);flush();
                    check(feature_dialog(),"Saved empty Feature Properties did not open");
                    feature_dialog()->reject();flush();return 0;
                }
                feature_dialog()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();check(view->camera_state()==camera&&window.execute_console_command("documents").data==state,"Plane inspection changed document or camera");return 0;
            }
            const auto packet=[&] {
                kernel::BodyResult value;value.mesh=view->mesh();
                const auto bytes=QByteArray::fromStdString(document::serialize_body_result(value,false).dump());
                return QCryptographicHash::hash(bytes,QCryptographicHash::Sha256);
            };
            const auto expected=packet();const auto state=window.execute_console_command("documents").data;
            const auto camera=view->camera_state();
            const auto* undo=window.findChild<QAction*>("undoAction");const auto* redo=window.findChild<QAction*>("redoAction");
            const bool can_undo=undo->isEnabled(),can_redo=redo->isEnabled();
            for(int trial=0;trial<3;++trial) {
                const auto uploads=view->property("gpuMeshUploadCount").toULongLong();
                const auto before=view->base_mesh_revision();QElapsedTimer timer;timer.start();open();
                const auto opening=timer.nsecsElapsed()/1e6;const auto opened_revision=view->base_mesh_revision();
                const auto opened_uploads=view->property("gpuMeshUploadCount").toULongLong();
                timer.restart();feature_dialog()->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
                const auto closing=timer.nsecsElapsed()/1e6;
                check(!feature_dialog()&&view->camera_state()==camera&&packet()==expected,"Extrusion Cancel did not restore imported scene/camera");
                check(window.execute_console_command("documents").data==state&&undo->isEnabled()==can_undo&&redo->isEnabled()==can_redo,
                    "Extrusion Cancel changed document or Undo/Redo");
                std::cout<<"Imported Extrusion trial="<<trial<<" open_ms="<<opening<<" cancel_ms="<<closing
                    <<" open_publications="<<opened_revision-before<<" close_publications="<<view->base_mesh_revision()-opened_revision
                    <<" open_uploads="<<opened_uploads-uploads<<" close_uploads="<<view->property("gpuMeshUploadCount").toULongLong()-opened_uploads<<std::endl;
            }
            // Compare retained GPU data against an explicitly invalidated full
            // upload of the exact same final scene, without resetting picking,
            // annotation layout or any other scene state through set_mesh().
            QEventLoop settled;QTimer::singleShot(700,&settled,&QEventLoop::quit);settled.exec();flush();
            view->repaint();flush();const auto retained=view->grabFramebuffer();
            const auto retained_digest=view->property("gpuMeshUploadDigest").toByteArray();
            qputenv("ZIMA_CPP_VERIFY_GPU_UPLOAD","1");view->setProperty("forceAdjacencyBuild",true);view->setProperty("forceMeshUpload",true);
            view->repaint();flush();const auto fresh=view->grabFramebuffer();
            view->setProperty("forceAdjacencyBuild",false);
            const auto fresh_digest=view->property("gpuMeshUploadDigest").toByteArray();
            std::cout<<"GPU upload digest retained="<<retained_digest.constData()<<" fresh="<<fresh_digest.constData()<<std::endl;
            check(!retained_digest.isEmpty()&&retained_digest==fresh_digest,"Reused GPU buffers differ from a fresh preparation");
            const auto a=retained.convertToFormat(QImage::Format_RGBA8888);
            const auto b=fresh.convertToFormat(QImage::Format_RGBA8888);
            check(a.size()==b.size(),"Fresh upload changed framebuffer dimensions");
            int maximum_channel_difference=0;std::size_t changed_pixels=0;
            for(int y=0;y<a.height();++y)for(int x=0;x<a.width();++x) {
                bool changed=false;
                for(int channel=0;channel<4;++channel) {
                    const int difference=std::abs(int(a.constScanLine(y)[4*x+channel])-int(b.constScanLine(y)[4*x+channel]));
                    changed|=difference!=0;maximum_channel_difference=std::max(maximum_channel_difference,difference);
                }
                changed_pixels+=changed;
            }
            std::cout<<"GPU frame comparison changed_pixels="<<changed_pixels<<" maximum_channel_difference="<<maximum_channel_difference<<std::endl;
            if(maximum_channel_difference>1) {
                retained.save(QString::fromStdWString((directory/"extrusion-retained.png").wstring()));
                fresh.save(QString::fromStdWString((directory/"extrusion-fresh.png").wstring()));
                std::cerr<<"Fresh upload packet equal="<<(packet()==expected)<<" camera equal="<<(view->camera_state()==camera)<<std::endl;
            }
            // Upload bytes are bit-exact above. The desktop GL framebuffer can
            // round a few antialiased channels by one 8-bit level after upload.
            check(maximum_channel_difference<=1,"Reused GPU geometry differs from a fresh upload");
            qunsetenv("ZIMA_CPP_VERIFY_GPU_UPLOAD");
            std::cout<<"Imported Extrusion context, exact Cancel packet, camera and transaction checks passed\n";
            return 0;
        }
        bool prior_scene_reuse_checked=false;
        const auto check_preview=[&] {
            check(dialog(),"Imported Body editor missing");
            auto pending=original;auto graph=pending.body_history;graph.update_body(dialog()->pending_value());pending.set_body_history(graph);
            const auto expected=pending.place_body_mesh(local,body_id);
            check(view->mesh().vertices.size()>=expected.vertices.size()&&view->mesh().triangles.size()>=expected.triangles.size(),"Imported Body disappeared or was reduced during placement");
            check(std::equal(expected.vertices.begin(),expected.vertices.end(),view->mesh().vertices.begin()),"Pending Body geometry does not follow the resolved placement");
            check(std::equal(expected.triangles.begin(),expected.triangles.end(),view->mesh().triangles.begin()),"Pending Body lost topology/triangle order");
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ADJACENCY_REUSE")) {
                view->repaint();flush();const auto retained=view->grabFramebuffer();
                const auto digest=view->property("gpuMeshUploadDigest").toByteArray();
                check(!digest.isEmpty(),"Body adjacency digest is missing");
                const auto camera=view->camera_state();
                view->setProperty("forceAdjacencyBuild",true);view->setProperty("forceMeshUpload",true);
                view->repaint();flush();const auto fresh=view->grabFramebuffer();
                check(view->property("gpuMeshUploadDigest").toByteArray()==digest,"Body reused adjacency differs from complete GPU preparation");
                view->setProperty("forceAdjacencyBuild",false);
                const auto before_reuse=view->property("gpuAdjacencyReuseCount").toULongLong();
                view->setProperty("forceMeshUpload",true);view->repaint();flush();
                check(view->property("gpuAdjacencyReuseCount").toULongLong()>before_reuse,"Verified adjacency did not reuse its identical actual inputs");
                check(view->property("gpuMeshUploadDigest").toByteArray()==digest&&view->camera_state()==camera,
                    "Body adjacency reuse changed exact GPU data or camera");
                if(!prior_scene_reuse_checked) {
                    auto original_mesh=view->mesh();
                    kernel::ViewerMesh other;
                    other.vertices={{0,0,0},{1,0,0},{0,1,0}};other.triangles={0,1,2};
                    other.triangle_references.push_back({"other-scene","face",""});
                    view->set_mesh(std::move(other),false);view->repaint();flush();
                    const auto restores=view->property("gpuAdjacencyCachedRestoreCount").toULongLong();
                    view->set_mesh(std::move(original_mesh),false);view->repaint();flush();
                    check(view->property("gpuAdjacencyCachedRestoreCount").toULongLong()==restores+1,
                        "Returning to a prior scene rebuilt identical adjacency");
                    check(view->property("gpuMeshUploadDigest").toByteArray()==digest&&view->camera_state()==camera,
                        "Prior-scene adjacency reuse changed exact GPU bytes or camera");
                    prior_scene_reuse_checked=true;
                }
                const auto a=retained.convertToFormat(QImage::Format_RGBA8888),b=fresh.convertToFormat(QImage::Format_RGBA8888);
                check(a.size()==b.size(),"Body adjacency comparison dimensions differ");
                int maximum=0;
                for(int y=0;y<a.height();++y)for(int x=0;x<a.width()*4;++x)
                    maximum=std::max(maximum,std::abs(int(a.constScanLine(y)[x])-int(b.constScanLine(y)[x])));
                check(maximum<=1,"Body adjacency reuse changed the rendered geometry");
                std::cout<<"Body adjacency verified full GPU bytes; reuse="<<view->property("gpuAdjacencyReuseCount").toULongLong()
                    <<" build="<<view->property("gpuAdjacencyBuildCount").toULongLong()<<" maximum_channel_difference="<<maximum<<std::endl;
            }
        };
        const auto check_committed_geometry=[&](const document::Placement& placement) {
            auto expected_document=original;auto graph=expected_document.body_history;
            auto body=*graph.find(body_id);body.scope.placement=placement;graph.update_body(body);
            expected_document.set_body_history(std::move(graph));
            const auto expected=expected_document.place_body_mesh(local,body_id);
            check(view->mesh().vertices.size()>=expected.vertices.size()&&view->mesh().triangles.size()>=expected.triangles.size(),
                "Committed imported Body lost geometry");
            check(std::equal(expected.vertices.begin(),expected.vertices.end(),view->mesh().vertices.begin())&&
                std::equal(expected.triangles.begin(),expected.triangles.end(),view->mesh().triangles.begin())&&
                std::equal(expected.triangle_references.begin(),expected.triangle_references.end(),view->mesh().triangle_references.begin()),
                "Committed imported Body world geometry or face identity differs from independent placement");
        };
        const auto show_properties=[&] {
            auto* tree=window.findChild<QTreeWidget*>("documentTree");check(tree,"Import Tree missing");
            QTreeWidgetItem* row=nullptr;
            for(QTreeWidgetItemIterator it(tree);*it;++it)
                if((*it)->data(0,Qt::UserRole).toString().toStdString()==body_id){row=*it;break;}
            check(row,"Imported Body Tree row missing");window.show_tree_item_properties(row);flush();
        };
        const auto open=[&]{show_properties();check_preview();};
        if(!qEnvironmentVariableIsSet("ZIMA_VERIFY_IMPORT_PLACEMENT_ONLY")) {
        open();const auto before_camera=view->camera_state();
        for(double offset:{3.,7.,-2.,0.}) {
            QElapsedTimer preview_timer;preview_timer.start();
            check(dialog()->set_inline_parameter_value("placement:reference_offset:0",offset),"Body offset not editable");flush();
            std::cout<<"Imported Body offset="<<offset<<" preview_ms="<<preview_timer.nsecsElapsed()/1e6<<std::endl;check_preview();
            check(view->camera_state()==before_camera,"Body placement changed the camera");
        }
        check(dialog()->set_inline_parameter_value("placement:rotation_z",15),"Body rotation not editable");flush();check_preview();
        window.grab().save(QString::fromStdWString((directory/"imported-body-moved.png").wstring()));
        std::cout<<"Imported Body complete preview passed"<<std::endl;
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_IMPORT_PREVIEW_ONLY")) {
            QElapsedTimer cancel_timer;cancel_timer.start();dialog()->reject();flush();
            std::cout<<"Imported Body preview Cancel ms="<<cancel_timer.nsecsElapsed()/1e6<<std::endl;return 0;
        }
        dialog()->reject();flush();check_committed_geometry(owner->scope.placement);run("save");check(document::PartDocument::load(path).body_history==original.body_history,"Body Cancel changed persistence");
        std::cout<<"Imported Body Cancel/save passed"<<std::endl;
        open();auto* undo=window.findChild<QAction*>("undoAction");const bool before_undo=undo->isEnabled();
        dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!dialog()&&undo->isEnabled()==before_undo,"Unchanged Body OK added an Undo transaction");
        std::cout<<"Imported Body unchanged OK passed"<<std::endl;
        open();check(dialog()->set_inline_parameter_value("placement:reference_offset:0",5),"Body edit failed");flush();check_preview();
        const auto accepted=dialog()->pending_value().scope.placement;
        QElapsedTimer commit_timer;commit_timer.start();
        dialog()->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!dialog(),"Imported Body OK failed");
        std::cout<<"Imported Body changed OK ms="<<commit_timer.nsecsElapsed()/1e6<<std::endl;check_committed_geometry(accepted);run("save");
        check(document::PartDocument::load(path).body_history.find(body_id)->scope.placement==accepted,"Imported Body placement did not persist");
        std::cout<<"Imported Body changed OK/save passed"<<std::endl;
        run("undo");check_committed_geometry(owner->scope.placement);run("save");check(document::PartDocument::load(path).body_history.find(body_id)->scope.placement==owner->scope.placement,"Body placement Undo failed");
        std::cout<<"Imported Body Undo/save passed"<<std::endl;
        run("redo");check_committed_geometry(accepted);run("save");check(document::PartDocument::load(path).body_history.find(body_id)->scope.placement==accepted,"Body placement Redo failed");
        std::cout<<"Imported Body Redo/save passed"<<std::endl;
        run("close");check(window.open_document_path(QString::fromStdWString(path.wstring())),"Cannot reopen moved import");flush();
        check_committed_geometry(accepted);show_properties();check(dialog(),"Cannot edit reopened import");check_preview();dialog()->reject();flush();
        }
        auto* tree=window.findChild<QTreeWidget*>("documentTree");
        bool created=false;
        QTimer::singleShot(0,&window,[&] {
            auto* menu=window.findChild<QMenu*>("partActivationMenu");
            if(!menu)return;
            auto* action=menu->findChild<QAction*>("createBodyFromPartAction");
            if(!action||!action->isEnabled()){menu->close();return;}
            created=true;menu->setActiveAction(action);
            QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(menu,&enter);
        });
        tree->customContextMenuRequested(tree->visualItemRect(zima::app::model_tree_root(tree)).center());flush();
        check(created&&dialog(),"Cannot create a Body for imported-face placement");
        // Closing/reopening a document may replace its widget. Always exercise
        // the current visible View, rather than an earlier tab's widget.
        for(auto* widget:window.findChildren<QOpenGLWidget*>())if(widget->isVisible())
            if(auto* current=dynamic_cast<viewer::MeshView*>(widget))view=current;
        for(int i=2;i>=0;--i) {
            auto* table=dialog()->findChild<QTableWidget*>("bodyReferenceTable");
            check(table&&table->cellWidget(i,0),"Imported-face placement section missing");
            auto* remove=table->cellWidget(i,0)->findChild<QPushButton*>();
            check(remove&&remove->isVisible(),"Cannot clear the initial Origin reference");remove->click();flush();
        }
        std::optional<QPointF> hit;viewer::ViewerCandidate offered;std::size_t offered_index{};
        std::cout<<"Import placement View visible="<<view->isVisible()<<" triangles="<<view->mesh().triangles.size()/3<<std::endl;
        window.grab().save(QString::fromStdWString((directory/"import-placement-input.png").wstring()));
        const auto pick_point=qEnvironmentVariable("ZIMA_VERIFY_IMPORT_PICK_POINT").split(',');
        if(pick_point.size()==2) {
            const QPointF point(pick_point[0].toDouble(),pick_point[1].toDouble());
            // Re-arm the input synchronously, without pumping pointer events:
            // clearing default references above may already warm the picker.
            auto* table=dialog()->findChild<QTableWidget*>("bodyReferenceTable");
            const auto arming=std::chrono::steady_clock::now();
            table->cellClicked(0,1);
            std::cout<<"Imported-face reference entry ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-arming).count()<<std::endl;
            const auto before=std::chrono::steady_clock::now();
            const auto candidates=view->selection_candidates_at(point);
            std::cout<<"Imported-face first picker ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-before).count()<<std::endl;
            const auto face=std::ranges::find_if(candidates,[&](const auto& value){return value.kind==viewer::CandidateKind::Face&&value.owner_id==import_id;});
            check(face!=candidates.end(),"Fixed import pick point did not offer a face");
            hit=point;offered=*face;offered_index=static_cast<std::size_t>(face-candidates.begin());
        }
        // A large model and the internal Properties window can occupy different
        // quadrants after save/reopen. Search the complete visible viewport;
        // the common picker itself excludes points covered by the dialog.
        for(int y=16;y<view->height()&&!hit;y+=16)
            for(int x=16;x<view->width()&&!hit;x+=16) {
                const auto candidates=view->selection_candidates_at(QPointF(x,y));
                const auto face=std::ranges::find_if(candidates,[&](const auto& value){return value.kind==viewer::CandidateKind::Face&&value.owner_id==import_id;});
                if(face!=candidates.end())
                    {hit=QPointF(x,y);offered=*face;offered_index=static_cast<std::size_t>(face-candidates.begin());}
            }
        if(!hit) {
            std::set<std::string> owners;
            for(const auto& face:view->mesh().triangle_references)owners.insert(face.owner_id);
            std::cerr<<"Import placement expected="<<import_id<<" triangles="<<view->mesh().triangles.size()/3
                <<" face owners="<<nlohmann::json(owners).dump()<<std::endl;
            window.grab().save(QString::fromStdWString((directory/"import-placement-missing.png").wstring()));
        }
        check(hit.has_value(),"Imported face cannot be offered for Body placement");
        std::cout<<"Imported-face pick point="<<hit->x()<<","<<hit->y()<<" identity="<<offered.semantic_key<<std::endl;
        const auto expected_candidates=view->selection_candidates_at(*hit);
        std::cout<<"Imported-face ordered candidate count="<<expected_candidates.size()<<std::endl;
        const auto start=std::chrono::steady_clock::now();
        for(int i=0;i<20;++i)check(view->selection_candidates_at(*hit)==expected_candidates,"Warm placement changed the ordered candidate list");
        std::cout<<"Imported-face warm placement picker mean ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/20<<std::endl;
        const auto revision=view->base_mesh_revision();
        view->set_mesh(view->mesh(),false);
        check(view->base_mesh_revision()!=revision,"Republished scene retained its validation revision");
        check(view->selection_candidates_at(*hit)==expected_candidates,"Fresh placement validation changed the ordered candidate list");
        std::cout<<"Imported-face scene revision: fresh and cached candidate lists match\n";
        const auto filter=view->candidate_filter();std::size_t filter_calls=0;
        std::size_t first_calls=0;
        view->set_candidate_filter([&](const auto& candidate){
            ++filter_calls;
            if(candidate==expected_candidates.front())++first_calls;
            return filter(candidate);
        });
        static_cast<void>(view->selection_candidates_at(*hit));const auto one_pass=filter_calls;filter_calls=first_calls=0;
        QMouseEvent move(QEvent::MouseMove,*hit,*hit,*hit,Qt::NoButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(view,&move);flush();
        // Hover stops at the first eligible visible face. Only RMB asks for all alternatives.
        check(first_calls==1&&filter_calls<=one_pass&&view->offered_candidate()==expected_candidates.front(),
            "Hover repeated the first pick, exceeded a full pass or changed the first offer");
        view->set_candidate_filter(filter);QApplication::sendEvent(view,&move);flush();
        for(std::size_t i=0;i<offered_index;++i) {
            QMouseEvent right_press(QEvent::MouseButtonPress,*hit,*hit,*hit,Qt::RightButton,Qt::RightButton,Qt::NoModifier);
            QMouseEvent right_release(QEvent::MouseButtonRelease,*hit,*hit,*hit,Qt::RightButton,Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(view,&right_press);QApplication::sendEvent(view,&right_release);flush();
        }
        check(view->offered_candidate()==offered,"RMB did not cycle to the exact offered face");
        QEventLoop settled;QTimer::singleShot(700,&settled,&QEventLoop::quit);settled.exec();flush();
        view->repaint();flush();const auto cold=view->grabFramebuffer();
        const auto cold_camera=view->camera_state();view->repaint();flush();const auto warm=view->grabFramebuffer();
        if(warm!=cold) {
            cold.save(QString::fromStdWString((directory/"face-cold.png").wstring()));
            warm.save(QString::fromStdWString((directory/"face-warm.png").wstring()));
            std::cerr<<"Face frame camera equal="<<(cold_camera==view->camera_state())<<std::endl;
        }
        const auto a=cold.convertToFormat(QImage::Format_RGBA8888),b=warm.convertToFormat(QImage::Format_RGBA8888);
        check(a.size()==b.size(),"Cached face highlight changed framebuffer dimensions");
        int maximum=0;
        for(int y=0;y<a.height();++y)for(int x=0;x<a.width()*4;++x)
            maximum=std::max(maximum,std::abs(int(a.constScanLine(y)[x])-int(b.constScanLine(y)[x])));
        // Desktop GL may round antialiased channels by one 8-bit level on
        // successive identical frames. Candidate identity remains exact above.
        check(maximum<=1,"Cached face highlight changed its displayed boundary");
        QMouseEvent press(QEvent::MouseButtonPress,*hit,*hit,*hit,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease,*hit,*hit,*hit,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
        const auto confirming=std::chrono::steady_clock::now();
        const auto confirmation_revision=view->base_mesh_revision();
        QApplication::sendEvent(view,&press);QApplication::sendEvent(view,&release);flush();
        std::cout<<"Imported-face confirmation ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-confirming).count()<<std::endl;
        const auto publications=view->base_mesh_revision()-confirmation_revision;
        std::cout<<"Imported-face confirmation scene publications="<<publications<<std::endl;
        check(publications==1,"Body reference confirmation must publish exactly one complete scene");
        const auto selected=dialog()->pending_value().scope.placement.references;
        check(std::ranges::any_of(selected,[&](const auto& ref){return ref.owner_id==offered.owner_id&&ref.semantic_key==offered.semantic_key&&ref.instance_path==offered.instance_path;}),"Imported-face click did not accept the offered identity");
        dialog()->reject();flush();
        std::cout<<"Imported-face GUI: warm identity, single hover pass, cached highlight and exact click identity passed\n";
        if(!qEnvironmentVariableIsSet("ZIMA_VERIFY_IMPORT_PLACEMENT_ONLY"))
            std::cout<<"Imported Body GUI: complete geometry, successive offsets/rotation, unchanged OK, Cancel, commit, Undo/Redo and reopen passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
