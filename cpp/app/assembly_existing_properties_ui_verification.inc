// Included in the navigation verification's anonymous namespace.
template<class RenderFrame> void verify_existing_assembly_properties(QApplication& application,
        AssemblyWorkspaceWindow& window,viewer::MeshView& view,const RenderFrame& render_frame) {
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto fixture=QFileInfo(qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE")).canonicalFilePath();
    check(QDir::fromNativeSeparators(fixture).contains("/build/verification/",Qt::CaseInsensitive),
        "Existing Properties timing requires a private verification fixture");
    const auto flush=[&] {
        application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        application.processEvents();
        // Use the navigation benchmark's actual paint/frameSwapped barrier.
        // A repaint request alone can leave pending mesh uploads untimed.
        static_cast<void>(render_frame());
    };
    const auto run=[&](const char* command,commands::Json arguments=commands::Json::object()) {
        const auto setup=std::string_view(command).ends_with(".create")||
            std::string_view(command).ends_with(".insert");
        QElapsedTimer timer;timer.start();
        if(setup)std::cout<<"Assembly Properties fixture starting "<<command<<std::endl;
        const auto result=window.execute_console_command(QString::fromStdString(
            commands::Json{{"command",command},{"arguments",std::move(arguments)}}.dump()));
        if(!result.ok)throw std::runtime_error(std::string("Properties fixture command failed: ")+command);
        if(setup)std::cout<<"Assembly Properties fixture "<<command<<" ms="<<timer.nsecsElapsed()/1e6<<std::endl;
        return result.data;
    };
    auto* tree=window.findChild<QTreeWidget*>("documentTree");
    auto* tabs=window.findChild<QTabBar*>("documentTabs");
    check(tree&&tabs,"Existing Properties Tree/tabs unavailable");
    const auto top=tabs->tabData(tabs->currentIndex());
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_COMPONENT_PROPERTIES_ONLY")) {
        const auto components=run("component.list");
        check(!components.at("items").empty(),"Component Properties fixture is empty");
        const auto id=components.at("items").front().at("occurrence").template get<std::string>();
        const auto path=components.at("items").front().at("instance_path").template get<std::string>();
        const auto initial=run("component.get",{{"instance_path",path}});
        const auto camera=view.camera_state();const auto triangles=view.mesh().triangles.size();
        for(int repeat=0;repeat<3;++repeat)for(const auto finish:{QDialogButtonBox::Cancel,QDialogButtonBox::Ok}) {
            QTreeWidgetItem* row=nullptr;
            for(QTreeWidgetItemIterator it(tree);*it;++it)
                if((*it)->data(0,Qt::UserRole).toString().toStdString()==id &&
                        (*it)->data(0,Qt::UserRole+1).toString().toStdString()==path){row=*it;break;}
            check(row,"Component Properties fixture occurrence missing from Tree");
            const auto measure=[&](const char* action,auto operation) {
                QThreadPool::globalInstance()->waitForDone();
                const auto calculations=kernel::body_calculation_count.load();
                const auto publications=view.base_mesh_revision();
                const auto uploads=view.property("gpuMeshUploadCount").toULongLong();
                QElapsedTimer timer;timer.start();operation();flush();
                std::cout<<"Assembly existing Properties Component-"<<action<<" repeat="<<repeat
                    <<" ms="<<timer.nsecsElapsed()/1e6<<" scene_publications="<<view.base_mesh_revision()-publications
                    <<" gpu_uploads="<<view.property("gpuMeshUploadCount").toULongLong()-uploads<<std::endl;
                check(kernel::body_calculation_count.load()==calculations,"Component Properties calculated material");
            };
            measure("open",[&]{window.show_tree_item_properties(row);});
            QPointer<QDialog> dialog;
            for(auto* candidate:window.findChildren<QDialog*>())
                if(candidate->isVisible()&&candidate->findChild<QDialogButtonBox*>()) {
                    check(!dialog,"More than one Component editor is visible");dialog=candidate;
                }
            check(dialog,"Component Properties did not open");
            auto* button=dialog->findChild<QDialogButtonBox*>()->button(finish);
            check(button&&button->isEnabled(),"Component close action unavailable");
            measure(finish==QDialogButtonBox::Cancel?"cancel":"unchanged-ok",[&]{button->click();});
            check((!dialog||!dialog->isVisible())&&run("component.get",{{"instance_path",path}})==initial,
                "Component Properties changed the stored occurrence");
            check(view.camera_state()==camera&&view.mesh().triangles.size()==triangles,
                "Component Properties changed camera or material display");
        }
        std::cout<<"Assembly immediate Component Properties: six unchanged Cancel/OK cycles passed; fixture was not saved\n";
        return;
    }
    // Reuse a real, small Part from this Assembly. Add its immediate occurrence
    // and Pattern only to the unsaved in-memory verification document.
    std::map<std::string,std::size_t> faces;
    for(const auto& face:view.mesh().triangle_references)
        if(!face.instance_path.empty())++faces[face.instance_path];
    check(!faces.empty(),"Existing Properties fixture has no material occurrence");
    const auto path=std::ranges::min_element(faces,{},[](const auto& item){return item.second;})->first;
    check(window.open_component_source(path),"Cannot open Properties fixture Part");flush();
    const auto source=run("context").at("active_document").template get<std::string>();
    bool restored=false;
    for(int i=0;i<tabs->count();++i)if(tabs->tabData(i)==top){tabs->setCurrentIndex(i);restored=true;break;}
    check(restored,"Properties fixture owning Assembly tab missing");flush();
    const auto occurrence=run("component.insert",{{"source",source},{"name","Properties timing source"}})
        .at("occurrence").template get<std::string>();flush();
    const auto point=run("construction.create",{{"kind","point"},{"name","Properties timing Point"}})
        .at("construction").template get<std::string>();flush();
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FEATURE_WORK_PLANE_ORACLE")) {
        const auto inserted_path=assembly::InstancePath{}.child(occurrence).encoded();
        const auto& points=view.mesh().original_references.points;
        const auto support=std::ranges::find_if(points,[&](const auto& value) {
            return value.reference.instance_path==inserted_path&&!value.reference.semantic_key.starts_with("origin:");
        });
        check(support!=points.end(),"Work-plane oracle fixture has no native source point");
        const auto reference=support->reference;
        const auto assigned=run("construction.reference.set",{{"construction",point},{"index",0},
            {"reference",{{"owner",reference.owner_id},{"key",reference.semantic_key},{"instance_path",reference.instance_path}}}});
        check(assigned.at("reference_count")==1,"Work-plane oracle did not attach the preceding construction");flush();
    }
    auto* point_feature_action=window.findChild<QAction*>("featureShortcut0Action");
    check(point_feature_action&&point_feature_action->isEnabled(),"Point Feature fixture action unavailable");
    QElapsedTimer feature_open;feature_open.start();point_feature_action->trigger();flush();
    std::cout<<"Assembly Properties fixture Point Feature open ms="<<feature_open.nsecsElapsed()/1e6<<std::endl;
    check(!view.property("featureWorkPlaneOracleFailure").toBool(),"Feature work-plane comparison failed during preview");
    if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FEATURE_WORK_PLANE_ORACLE"))
        check(view.property("featureWorkPlaneOracleComparisons").toULongLong()>0,"Feature work-plane oracle did not run");
    QPointer<PrimitivePropertiesDialog> feature_editor;
    for(auto* candidate:window.findChildren<QDialog*>())
        if(candidate->isVisible())if(auto* primitive=dynamic_cast<PrimitivePropertiesDialog*>(candidate))feature_editor=primitive;
    check(feature_editor,"Point Feature fixture editor missing");
    const auto feature=feature_editor->pending_value().id;
    auto* feature_ok=feature_editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
    check(feature_ok&&feature_ok->isEnabled(),"Point Feature fixture cannot be confirmed");
    const bool datum_only=qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_DATUM_CONFIRMATION_ONLY");
    const auto material_digest=[&] {
        QCryptographicHash hash(QCryptographicHash::Sha256);
        static_assert(sizeof(kernel::Vec3)==3*sizeof(double));
        const auto& mesh=view.mesh();
        hash.addData(QByteArrayView(reinterpret_cast<const char*>(mesh.vertices.data()),mesh.vertices.size()*sizeof(kernel::Vec3)));
        hash.addData(QByteArrayView(reinterpret_cast<const char*>(mesh.triangles.data()),mesh.triangles.size()*sizeof(mesh.triangles.front())));
        const auto text=[&](std::string_view value) {
            const auto size=static_cast<quint64>(value.size());
            hash.addData(QByteArrayView(reinterpret_cast<const char*>(&size),sizeof(size)));
            hash.addData(QByteArrayView(value.data(),value.size()));
        };
        for(const auto& face:mesh.triangle_references) {
            text(face.owner_id);text(face.semantic_key);text(face.instance_path);
        }
        return hash.result();
    };
    const auto material_before=datum_only?material_digest():QByteArray{};
    const auto components_before=datum_only?run("component.list"):commands::Json{};
    const auto datum_calculations=kernel::body_calculation_count.load();
    std::cout<<"Assembly Properties fixture starting Point Feature confirmation"<<std::endl;
    QElapsedTimer feature_setup;feature_setup.start();feature_ok->click();flush();
    std::cout<<"Assembly Properties fixture Point Feature confirmation ms="<<feature_setup.nsecsElapsed()/1e6<<std::endl;
    check(!feature_editor||!feature_editor->isVisible(),"Point Feature fixture confirmation failed");
    if(datum_only) {
        auto components_after=run("component.list");
        check(components_after.at("revision").template get<std::uint64_t>()==
            components_before.at("revision").template get<std::uint64_t>()+1,
            "Datum confirmation did not create exactly one document transaction");
        // Creating a feature intentionally increments the document revision.
        // Compare every component field and the owner separately from that
        // command-result envelope, rather than expecting an unchanged document.
        auto before_components=components_before;
        before_components.erase("revision");components_after.erase("revision");
        const auto material_after=material_digest();
        if(kernel::body_calculation_count.load()!=datum_calculations||material_after!=material_before||
                components_after!=before_components)
            std::cerr<<"Datum verification: body_calculations="<<kernel::body_calculation_count.load()-datum_calculations
                <<" material_equal="<<(material_after==material_before)
                <<" component_changes="<<commands::Json::diff(before_components,components_after).dump()<<std::endl;
        check(kernel::body_calculation_count.load()==datum_calculations&&material_after==material_before&&
            components_after==before_components,"Datum confirmation changed component material, identities or placement");
        std::cout<<"Assembly datum confirmation: unchanged material coordinates, triangles, face/occurrence identities and component data; zero body calculations; fixture was not saved"<<std::endl;
        return;
    }
    const auto pattern=run("pattern.create",{{"source",occurrence},{"name","Properties timing Pattern"},
        {"linear",commands::Json::array({{{"axis","x"},{"count",2},{"spacing_mm",100}}})}})
        .at("object").template get<std::string>();flush();
    const auto camera=view.camera_state();const auto triangles=view.mesh().triangles.size();
    const auto snapshot=[&] {
        return commands::Json{{"documents",run("documents")},
            {"point",run("construction.get",{{"construction",point}})},
            {"feature",run("feature.get",{{"container",feature}})},
            {"pattern",run("pattern.get",{{"object",pattern}})},
            {"components",run("component.list")}};
    };
    const auto before=snapshot();
    const auto measure=[&](const std::string& name,auto operation) {
        QThreadPool::globalInstance()->waitForDone();
        const auto calculations=kernel::body_calculation_count.load();
        const auto publications=view.base_mesh_revision();
        const auto uploads=view.property("gpuMeshUploadCount").toULongLong();
        QElapsedTimer timer;timer.start();operation();flush();
        std::cout<<"Assembly existing Properties "<<name<<" ms="<<timer.nsecsElapsed()/1e6
            <<" scene_publications="<<view.base_mesh_revision()-publications
            <<" gpu_uploads="<<view.property("gpuMeshUploadCount").toULongLong()-uploads<<std::endl;
        check(kernel::body_calculation_count.load()==calculations,
            "Existing Properties opening/unchanged close calculated material");
    };
    const auto selected_object=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_PROPERTIES_OBJECT");
    for(const auto& [label,id]:std::array<std::pair<std::string,std::string>,4>{{
            {"Point",point},{"PointFeature",feature},{"Pattern",pattern},{"Component",occurrence}}}) {
        if(!selected_object.isEmpty()&&selected_object!=QString::fromStdString(label))continue;
        for(int repeat=0;repeat<2;++repeat)for(const auto finish:{QDialogButtonBox::Cancel,QDialogButtonBox::Ok}) {
            QTreeWidgetItem* row=nullptr;
            for(QTreeWidgetItemIterator it(tree);*it;++it)
                if((*it)->data(0,Qt::UserRole).toString().toStdString()==id){row=*it;break;}
            check(row,"Existing Properties object missing from Tree");
            measure(label+"-open",[&]{window.show_tree_item_properties(row);});
            QPointer<QDialog> dialog;
            for(auto* candidate:window.findChildren<QDialog*>())
                if(candidate->isVisible()&&candidate->findChild<QDialogButtonBox*>()) {
                    check(!dialog,"More than one Properties editor is visible");dialog=candidate;
                }
            check(dialog,"Existing Properties did not open an editor");
            if(label=="PointFeature"&&finish==QDialogButtonBox::Cancel&&
                    qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_POINT_FEATURE_PREVIEW")) {
                auto* primitive=dynamic_cast<PrimitivePropertiesDialog*>(dialog.data());
                check(primitive,"Point Feature editor has the wrong type");
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_POINT_FEATURE_MOUSE")) {
                    auto* table=primitive->findChild<QTableWidget*>("primitiveReferenceTable");
                    check(table&&table->item(0,1),"Point Feature mouse reference field missing");
                    const auto input_material=material_digest();
                    const auto input_publication=view.base_mesh_revision();
                    std::optional<viewer::ViewerCandidate> previous;
                    const auto mouse=[&](QWidget* target,QPointF pixel,Qt::MouseButton button) {
                        for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                            QMouseEvent event(type,pixel,QPointF(target->mapToGlobal(pixel.toPoint())),button,
                                type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
                            QApplication::sendEvent(target,&event);flush();
                        }
                    };
                    for(int replacement=0;replacement<2;++replacement) {
                        measure("PointFeature-reference-arm",[&] {
                            mouse(table->viewport(),table->visualItemRect(table->item(0,1)).center(),Qt::LeftButton);
                        });
                        std::optional<viewer::ViewerCandidate> selected;QPointF pixel;kernel::Vec3 expected;
                        // Discover an unobstructed native point outside the timed
                        // click. Do not change the user's camera to make it fit.
                        for(int y=15;y<view.height()&&!selected;y+=15)
                            for(int x=15;x<view.width()&&!selected;x+=15) {
                                const QPointF at(x,y);
                                if(dialog->rect().contains(dialog->mapFromGlobal(view.mapToGlobal(at.toPoint()))))continue;
                                if(const auto grip=view.placement_origin_handle_position();grip&&
                                        std::hypot(grip->x()-at.x(),grip->y()-at.y())<=15.*view.devicePixelRatioF())continue;
                                for(const auto& candidate:view.selection_candidates_at(at)) {
                                    if(candidate.kind!=viewer::CandidateKind::Vertex||candidate.instance_path.empty()||
                                            candidate.semantic_key.starts_with("origin:")||(previous&&candidate==*previous))continue;
                                    const auto support=view.candidate_point(candidate);if(!support)continue;
                                    selected=candidate;pixel=at;expected=support->position;break;
                                }
                            }
                        check(selected.has_value(),"Point Feature has no unobstructed native mouse support");
                        // Split the existing interaction without adding event
                        // flushes or worker waits between its phases.
                        const auto mouse_phase=[&](const char* name,auto operation) {
                            const auto publication=view.base_mesh_revision();
                            const auto uploads=view.property("gpuMeshUploadCount").toULongLong();
                            QElapsedTimer timer;timer.start();operation();
                            std::cout<<"Assembly existing Properties PointFeature-reference-"<<name
                                <<" ms="<<timer.nsecsElapsed()/1e6<<" scene_publications="<<view.base_mesh_revision()-publication
                                <<" gpu_uploads="<<view.property("gpuMeshUploadCount").toULongLong()-uploads<<std::endl;
                        };
                        measure("PointFeature-reference-mouse",[&] {
                            mouse_phase("hover",[&] {
                                QMouseEvent move(QEvent::MouseMove,pixel,QPointF(view.mapToGlobal(pixel.toPoint())),
                                    Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(&view,&move);flush();
                            });
                            mouse_phase("cycle",[&] {
                                const auto candidates=view.selection_candidates_at(pixel);
                                for(std::size_t n=0;n<candidates.size()&&view.hovered_candidate()!=selected;++n)
                                    mouse(&view,pixel,Qt::RightButton);
                            });
                            check(view.hovered_candidate()==selected,"Point Feature mouse candidate identity changed");
                            mouse_phase("confirm",[&]{mouse(&view,pixel,Qt::LeftButton);});
                        });
                        const auto placement=primitive->pending_value().placement;
                        check(placement.reference_valid&&placement.references.size()==1&&
                                placement.references.front().owner_id==selected->owner_id&&
                                placement.references.front().semantic_key==selected->semantic_key&&
                                placement.references.front().instance_path==selected->instance_path&&
                                std::hypot(placement.x-expected.x,placement.y-expected.y,placement.z-expected.z)<1e-8,
                            "Point Feature mouse confirmation changed exact reference identity or position");
                        check(view.base_mesh_revision()==input_publication&&material_digest()==input_material&&
                                snapshot()==before&&view.camera_state()==camera,
                            "Point Feature mouse confirmation rebuilt its input or changed the document/camera");
                        previous=selected;
                    }
                } else {
                    std::vector<kernel::ViewerPoint> supports;
                    for(const auto& support:view.mesh().original_references.points)
                        if(!support.reference.instance_path.empty()&&
                                !support.reference.semantic_key.starts_with("origin:")&&supports.size()<2)
                            supports.push_back(support);
                    check(supports.size()==2,"Point Feature placement supports are unavailable");
                    const auto input_material=material_digest();
                    for(const auto& support:supports) {
                        measure("PointFeature-reference-preview",[&] {
                            const auto& ref=support.reference;
                            check(primitive->set_reference(0,{ref.instance_path,ref.owner_id,ref.semantic_key},QStringLiteral("Point")),
                                "Point Feature rejected its placement reference");
                        });
                        const auto placement=primitive->pending_value().placement;
                        check(std::hypot(placement.x-support.position.x,placement.y-support.position.y,
                                placement.z-support.position.z)<1e-8,"Point Feature placement differs from its exact support");
                        check(material_digest()==input_material&&snapshot()==before,
                            "Point Feature preview changed rollback material or committed definitions");
                        check(view.camera_state()==camera,"Point Feature preview changed the camera");
                    }
                }
            }
            if(label=="Pattern"&&qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_PATTERN_PREVIEW")) {
                auto* spacing=dialog->findChild<QDoubleSpinBox*>("patternSpacing0");
                check(spacing&&spacing->isEnabled(),"Existing Pattern spacing is unavailable");
                const auto initial_spacing=spacing->value();
                for(const auto offset:{5.0,10.0,0.0}) {
                    measure("Pattern-spacing-preview",[&]{spacing->setValue(initial_spacing+offset);});
                    check(snapshot()==before,"Pattern preview changed committed definitions or dependencies");
                    check(view.camera_state()==camera,"Pattern preview changed the camera");
                }
            }
            auto* button=dialog->findChild<QDialogButtonBox*>()->button(finish);
            check(button&&button->isEnabled(),"Existing Properties close action unavailable");
            measure(label+(finish==QDialogButtonBox::Cancel?"-cancel":"-unchanged-ok"),[&]{button->click();});
            check(!dialog||!dialog->isVisible(),"Existing Properties close left its editor open");
            check(snapshot()==before,"Existing Properties changed definitions, revisions or dependency state");
            check(view.camera_state()==camera&&view.mesh().triangles.size()==triangles,
                "Existing Properties close changed the camera or material display");
        }
    }
    std::cout<<"Assembly existing Properties: "<<(selected_object.isEmpty()
        ?"Point, Point Feature, Pattern and Component":selected_object.toStdString())
        <<" Cancel/unchanged OK passed; fixture was not saved\n";
}
