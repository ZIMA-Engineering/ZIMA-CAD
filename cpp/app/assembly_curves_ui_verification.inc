static int verify_assembly_curves_ui(QApplication& application,AssemblyWorkspaceWindow& window) {
    try {
        const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        const auto click=[&](QWidget* widget,QPointF point,Qt::MouseButton button=Qt::LeftButton) {
            for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,point,QPointF(widget->mapToGlobal(point.toPoint())),button,type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(widget,&event);flush();
            }
        };
        const auto path=std::filesystem::path(qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_CURVE_MODEL").toStdWString());
        const auto original=assembly::AssemblyDocument::load(path);
        window.resize(1440,1000);window.show();check(window.open_document_path(QString::fromStdWString(path.wstring())),"Cannot open Assembly curves fixture");flush();
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QWidget*>("modelWorkspace"));auto* tree=window.findChild<QTreeWidget*>("documentTree");check(view&&tree,"Assembly curves View/Tree missing");
        const auto editor=[&]()->PrimitivePropertiesDialog* {for(auto* child:window.findChildren<QDialog*>())if(auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(child);dialog&&dialog->isVisible())return dialog;return nullptr;};
        const auto state=[&]{return window.execute_console_command("documents").data;};
        const auto before=state();const auto calls=kernel::body_calculation_count.load();
        for(const auto* name:{"assemblyProjectCurveAction","assemblyWrapCurveAction"}) {
            auto* action=window.findChild<QAction*>(name);check(action&&action->isEnabled()&&!action->icon().isNull(),"Assembly curve command missing");action->trigger();flush();check(editor(),"Assembly curve creation did not open");
            check(!editor()->findChild<QListWidget*>("assemblyCutTargets")->isVisible(),"Reference curve offers material target components");
            auto* output=editor()->findChild<QComboBox*>(std::string_view(name)=="assemblyWrapCurveAction"?"wrappingOutput":"projectionOutput");
            check(output&&output->currentIndex()==0&&!output->model()->flags(output->model()->index(1,0)).testFlag(Qt::ItemIsEnabled),"Assembly curve offers material conversion");
            auto* coordinate=editor()->findChild<QDoubleSpinBox*>("primitiveTranslation");
            check(coordinate&&coordinate->isEnabled(),"Assembly curve placement coordinate missing");
            coordinate->setValue(7.);flush();
            const auto dimensions=[&] {
                std::vector<kernel::ViewerDimension> values;
                for(std::size_t i=0;;++i) {
                    viewer::ViewerCandidate candidate;candidate.kind=viewer::CandidateKind::Dimension;candidate.geometry_index=i;
                    const auto value=view->dimension_source(candidate);if(!value)break;
                    if(value->reference.owner_id==editor()->pending_value().id)values.push_back(*value);
                }
                return values;
            };
            const auto retained=dimensions();
            check(retained.size()==1&&retained.front().value==7.,"Assembly curve placement dimension missing");
            // A new base publication invalidates retention. The ordinary full
            // scene path must still publish the same command-owned dimension.
            view->set_mesh(view->mesh(),false);view->set_transient_dimensions({});
            coordinate->setValue(8.);flush();coordinate->setValue(7.);flush();
            check(dimensions()==retained,"Assembly curve lost its dimension after base publication");
            editor()->reject();flush();check(state()==before,"Cancelled Assembly curve created history");
        }
        check(kernel::body_calculation_count.load()==calls,"Opening reference curve commands calculated geometry");
        for(const auto& cut:original.cuts)if(assembly::is_reference_curve_feature(cut.definition)) {
            const auto id=cut.definition.id;const bool wrap=cut.definition.feature.type==document::FeatureType::Wrapping;
            const auto target=wrap?cut.definition.feature.wrapping.target->reference:cut.definition.feature.projection.targets.front().reference;
            const auto row=[&]()->QTreeWidgetItem* {for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="assembly-cut"&&(*it)->data(0,Qt::UserRole).toString().toStdString()==id)return *it;return nullptr;};
            check(row(),"Reference curve Tree row missing");window.show_tree_item_properties(row());flush();check(editor(),"Reference curve Properties missing");
            auto* table=editor()->findChild<QTableWidget*>(wrap?"wrappingTarget":"projectionTargets");check(table,"Curve target table missing");
            for(auto* ancestor=table->parentWidget();ancestor;ancestor=ancestor->parentWidget())if(auto* scroll=qobject_cast<QScrollArea*>(ancestor))scroll->ensureWidgetVisible(table);
            flush();click(table->viewport(),table->visualItemRect(table->item(0,2)).center());view->fit_all();flush();
            std::optional<QPointF> position;
            for(int y=24;y<view->height()-24&&!position;y+=8)for(int x=24;x<view->width()-24&&!position;x+=8) {
                QPointF pixel(x,y);for(const auto& candidate:view->selection_candidates_at(pixel))
                    if(candidate.kind==viewer::CandidateKind::Face&&candidate.owner_id==target.owner_id&&candidate.semantic_key==target.semantic_key&&candidate.instance_path==target.instance_path){position=pixel;break;}
            }
            check(position.has_value(),"Exact component face not offered for Assembly curve");
            QMouseEvent move(QEvent::MouseMove,*position,QPointF(view->mapToGlobal(position->toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&move);flush();
            for(std::size_t i=0;i<view->selection_candidates_at(*position).size();++i) {
                const auto offered=view->offered_candidate();if(offered&&offered->owner_id==target.owner_id&&offered->semantic_key==target.semantic_key&&offered->instance_path==target.instance_path)break;
                click(view,*position,Qt::RightButton);
            }
            click(view,*position);flush();
            const auto pending=editor()->pending_value();const auto selected=wrap?pending.feature.wrapping.target->reference:pending.feature.projection.targets.front().reference;
            check(selected==target,"View selection changed source occurrence identity");
            check(!view->transient_edges().empty(),"Assembly curve has no draft wire preview");
            table->cellWidget(0,3)->findChild<QToolButton*>()->click();flush();
            editor()->reject();flush();check(state()==before&&kernel::body_calculation_count.load()==calls,"Reference selection/Cancel calculated or committed geometry");
            window.show_tree_item_properties(row());flush();check(editor(),"Reference curve reopening failed");
            editor()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            if(editor())throw std::runtime_error("Reference curve unchanged OK: "+editor()->findChild<QLabel*>("featureValidationError")->text().toStdString());
            check(state()==before&&kernel::body_calculation_count.load()==calls,"Reference curve unchanged OK recalculated or committed");
        }
        // A new top-level Point retains the exact base packet while its private
        // marker moves. Exercise both the retained and invalidated paths.
        auto point_original=assembly::AssemblyDocument::create_default();
        point_original.components=original.components;point_original.dependencies=original.dependencies;
        const auto point_source=path.parent_path()/("point-source-"+point_original.document_id+".asmz");
        point_original.save(point_source);
        check(window.open_document_path(QString::fromStdWString(point_source.wstring())),"Cannot open Point component fixture");flush();
        check(view->property("assemblyReferenceSceneDocument").toString()==QString::fromStdString(point_original.document_id),
            "Ordinary Assembly did not expose a current reference scene");
        const auto point_before=state();
        const auto point_editor=[&]()->ConstructionPropertiesDialog* {
            for(auto* child:window.findChildren<QDialog*>())
                if(auto* dialog=dynamic_cast<ConstructionPropertiesDialog*>(child);dialog&&dialog->isVisible())return dialog;
            return nullptr;
        };
        auto* point_action=window.findChild<QAction*>("constructionPointAction");
        check(point_action&&point_action->isEnabled(),"Assembly Point command missing");
        check(view->mesh().dimensions.empty(),"Point retention fixture has visible dimensions");
        const auto camera=view->camera_state();const auto triangles=view->mesh().triangles;
        std::string committed_point, committed_marker;
        for(int pass=0;pass<3;++pass) {
            const auto source_refreshes=view->property("sourceRefreshCount").toULongLong();
            const auto publication=view->base_mesh_revision();
            point_action->trigger();flush();auto* point=point_editor();check(point,"Point Properties did not open");
            const auto id=point->construction_id();const auto marker=point->pending_value().container_origin.id;
            check(view->base_mesh_revision()==publication,"Point opening republished unchanged material");
            check(view->transient_context_mesh().points.size()==1,"Point preview duplicates existing constructions");
            auto* x=point->findChild<QDoubleSpinBox*>("constructionX");
            auto* y=point->findChild<QDoubleSpinBox*>("constructionY");
            auto* z=point->findChild<QDoubleSpinBox*>("constructionZ");
            check(x&&y&&z&&x->isEnabled()&&y->isEnabled()&&z->isEnabled(),"Free Point coordinates unavailable");
            for(const auto position:{kernel::Vec3{11,-9,5},kernel::Vec3{24,-13,7}}) {
                x->setValue(position.x);y->setValue(position.y);z->setValue(position.z);flush();
                const auto& points=view->transient_context_mesh().points;
                check(points.size()==1&&points.front().reference.owner_id==marker&&points.front().position==position,
                    "Point overlay does not follow exact repeated coordinate edits");
                check(view->base_mesh_revision()==publication,"Point coordinate edit rebuilt unchanged material");
            }
            if(pass==0) {
                auto* table=point->findChild<QTableWidget*>("constructionReferenceTable");
                check(table,"Point reference table missing");
                std::optional<kernel::VertexReference> previous;
                for(int pick=0;pick<2;++pick) {
                    click(table->viewport(),table->visualItemRect(table->item(0,1)).center());
                    std::optional<QPointF> pixel;std::optional<kernel::ViewerPoint> target;
                    for(int sy=20;sy<view->height()-20&&!pixel;sy+=5)
                        for(int sx=20;sx<view->width()-20&&!pixel;sx+=5)
                            for(const auto& candidate:view->selection_candidates_at(QPointF(sx,sy))) {
                                if(candidate.kind!=viewer::CandidateKind::Vertex||candidate.instance_path.empty())continue;
                                const auto match=std::ranges::find_if(view->mesh().original_references.points,[&](const auto& p) {
                                    return p.reference.owner_id==candidate.owner_id&&p.reference.semantic_key==candidate.semantic_key&&
                                        p.reference.instance_path==candidate.instance_path&&(!previous||p.reference!=*previous);
                                });
                                if(match!=view->mesh().original_references.points.end()){pixel=QPointF(sx,sy);target=*match;break;}
                            }
                    check(pixel&&target,"Assembly Point has no exact component point candidate");
                    QMouseEvent move(QEvent::MouseMove,*pixel,QPointF(view->mapToGlobal(pixel->toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(view,&move);flush();
                    for(std::size_t cycle=0;cycle<view->selection_candidates_at(*pixel).size();++cycle) {
                        const auto offered=view->offered_candidate();
                        if(offered&&offered->kind==viewer::CandidateKind::Vertex&&offered->owner_id==target->reference.owner_id&&
                            offered->semantic_key==target->reference.semantic_key&&offered->instance_path==target->reference.instance_path)break;
                        click(view,*pixel,Qt::RightButton);
                    }
                    click(view,*pixel);flush();
                    const auto pending=point->pending_value();
                    check(!pending.references.empty()&&pending.references.front().owner_id==target->reference.owner_id&&
                        pending.references.front().semantic_key==target->reference.semantic_key&&pending.references.front().instance_path==target->reference.instance_path,
                        "Point picking/replacement lost the selected occurrence reference");
                    auto oracle=point_original;oracle.constructions.push_back(pending);oracle.resolve_constructions();
                    const auto* resolved=oracle.find_construction(id);
                    check(resolved&&resolved->reference_valid&&resolved->origin==target->position&&
                        view->transient_context_mesh().points.front().position==resolved->origin,
                        "Cached Point preview differs from complete exact Assembly resolution");
                    check(view->base_mesh_revision()==publication,"Point reference replacement republished material");
                    previous=target->reference;
                }
            }
            check(view->property("sourceRefreshCount").toULongLong()==source_refreshes,
                "Retained Point preview traversed source dependencies");
            if(pass==1) {
                view->set_mesh(view->mesh(),false); // A real publication invalidates retention.
                x->setValue(31);flush();
                check(view->transient_context_mesh().points.empty(),"Invalidated Point preview left a duplicate overlay");
                const auto actual=std::ranges::find_if(view->mesh().points,[&](const auto& p){return p.reference.owner_id==marker;});
                check(actual!=view->mesh().points.end()&&actual->position==kernel::Vec3{31,-13,7},"Point fallback lost current coordinates");
            }
            auto* buttons=point->findChild<QDialogButtonBox*>();check(buttons,"Point buttons missing");
            buttons->button(pass==2?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
            check(!point_editor(),"Point confirmation did not close Properties");
            check(view->transient_context_mesh().points.empty(),"Closed Point command retained its overlay");
            check(view->camera_state()==camera&&view->mesh().triangles==triangles,"Point command changed material or camera");
            check(kernel::body_calculation_count.load()==calls,"Point command calculated material");
            if(pass==0) {
                check(view->base_mesh_revision()==publication,"Point Cancel republished unchanged material");
                check(view->property("sourceRefreshCount").toULongLong()==source_refreshes,
                    "Retained Point Cancel refreshed dependencies");
            } else check(view->property("sourceRefreshCount").toULongLong()>source_refreshes,
                "Point publication invalidation or commit failed to refresh dependencies");
            if(pass<2)check(state()==point_before,"Point Cancel changed native state");
            else { committed_point=id;committed_marker=marker; }
        }
        const auto present=[&] {
            return std::ranges::any_of(view->mesh().points,[&](const auto& p){return p.reference.owner_id==committed_marker;});
        };
        window.findChild<QAction*>("undoAction")->trigger();flush();check(!present(),"Point Undo left the committed marker");
        window.findChild<QAction*>("redoAction")->trigger();flush();check(present(),"Point Redo lost the committed marker");
        const auto saved_path=path.parent_path()/("point-preview-"+committed_point+".asmz");
        const commands::Json save={{"command","save_as"},{"arguments",{{"path",saved_path.generic_string()}}}};
        check(window.execute_console_command(QString::fromStdString(save.dump())).ok,"Cannot save Point preview result");flush();
        const auto saved=assembly::AssemblyDocument::load(saved_path);
        const auto* saved_point=saved.find_construction(committed_point);
        check(saved_point&&saved_point->origin==kernel::Vec3{24,-13,7},"Saved Point changed its resolved coordinates");
        std::vector<std::string> existing_constructions{committed_point};
        for(const auto* kind:{"axis","plane"}) {
            const commands::Json create={{"command","construction.create"},{"arguments",{{"kind",kind},{"name",std::string("Properties fixture ")+kind}}}};
            const auto result=window.execute_console_command(QString::fromStdString(create.dump()));
            check(result.ok,"Cannot prepare existing construction Properties fixture");flush();
            existing_constructions.push_back(result.data.at("construction").get<std::string>());
        }
        const auto construction_state=[&] {
            commands::Json definitions=commands::Json::array();
            for(const auto& id:existing_constructions) {
                const commands::Json get={{"command","construction.get"},{"arguments",{{"construction",id}}}};
                const auto result=window.execute_console_command(QString::fromStdString(get.dump()));
                check(result.ok,"Cannot inspect existing construction definition");definitions.push_back(result.data);
            }
            return commands::Json{{"documents",state()},{"constructions",std::move(definitions)}};
        };
        const auto existing_state=construction_state();
        const auto existing_camera=view->camera_state();const auto existing_triangles=view->mesh().triangles;
        const auto component_points=view->mesh().original_references.points;
        for(const auto& id:existing_constructions)for(int repeat=0;repeat<2;++repeat)
            for(const auto finish:{QDialogButtonBox::Cancel,QDialogButtonBox::Ok}) {
                QTreeWidgetItem* row=nullptr;
                for(QTreeWidgetItemIterator it(tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole+3)=="assembly-construction"&&
                        (*it)->data(0,Qt::UserRole).toString().toStdString()==id){row=*it;break;}
                check(row,"Existing construction Tree row missing");
                const auto publication=view->base_mesh_revision();
                window.show_tree_item_properties(row);flush();
                auto* dialog=point_editor();check(dialog&&dialog->construction_id()==id,"Wrong construction Properties opened");
                check(view->base_mesh_revision()==publication+1,"Existing construction published an unused intermediate scene");
                check(view->mesh().triangles==existing_triangles,"Construction Properties changed material geometry");
                for(const auto& point:component_points)if(!point.reference.instance_path.empty()) {
                    const auto found=std::ranges::find_if(view->mesh().original_references.points,
                        [&](const auto& candidate){return candidate.reference==point.reference;});
                    check(found!=view->mesh().original_references.points.end()&&found->position==point.position,
                        "Construction Properties lost an exact component point reference");
                }
                dialog->findChild<QDialogButtonBox*>()->button(finish)->click();flush();
                check(!point_editor(),"Existing construction Properties did not close");
                check(construction_state()==existing_state,"Construction Cancel/unchanged OK changed native state");
                check(view->camera_state()==existing_camera&&view->mesh().triangles==existing_triangles,
                    "Construction Cancel/unchanged OK changed the camera or material geometry");
                check(kernel::body_calculation_count.load()==calls,"Construction Properties calculated material");
            }
        std::cout<<"Existing Assembly Point/Axis/Plane: 12 opens publish exactly one scene; component references, Cancel and unchanged OK preserved\n";
        std::cout<<"Assembly curves GUI: creation, material guards, actual face picking, inspection, preview, Cancel and no-op OK passed\n";
        std::cout<<"Assembly Point GUI: repeated coordinates, retained base, publication invalidation, Cancel, OK, Undo/Redo and native save passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<"Assembly curves GUI: "<<error.what()<<'\n';return 1;}
}
