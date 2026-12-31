        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FEM_SHAFT")) {
            auto shaft=document::PartDocument::create_default();
            auto feature=test::circular_feature(shaft,5,20);shaft.history={feature};
            shaft.physical_parameters={{"YOUNG_MODULUS","210"},{"POISSON_RATIO","0.3"}};
            shaft.physical_parameter_units={{"YOUNG_MODULUS","GPa"},{"POISSON_RATIO","1"}};
            document::BodyHistoryGraph graph;const auto stock=graph.create_body("Shaft");
            graph.insert({document::PartHistoryKind::Feature,feature.id});shaft.set_body_history(graph);
            kernel::OcctKernel kernel;auto boundaries=workspace::calculate_part_with_resolved_references(kernel,shaft);
            const auto material=boundaries.back().body_outputs.at(stock);
            document::FemCondition clamp;clamp.id="shaft-clamp";clamp.name="Clamp";clamp.region=document::FemRegionKind::Surface;
            for(std::size_t t=0;t<material->mesh.triangle_references.size();++t) {
                bool bottom=true;for(unsigned i=0;i<3;++i)bottom&=std::abs(material->mesh.vertices.at(material->mesh.triangles.at(3*t+i)).z)<1e-7;
                if(bottom){const auto& r=material->mesh.triangle_references[t];clamp.references={{r.owner_id,r.semantic_key,r.instance_path}};break;}
            }
            check(!clamp.references.empty(),"Shaft clamp fixture is missing");
            document::BodyHistory analysis;analysis.scope.id="shaft-fem";analysis.name="Shaft FEM";analysis.fem.emplace();
            analysis.fem->source_id=stock;analysis.fem->conditions={clamp};analysis.fem->mesh.maximum_size_mm=2;
            const auto fem=graph.create_fem(analysis);graph.activate(fem);shaft.set_body_history(graph);
            const auto path=directory/"fem-shaft-ui.prtz";
            shaft.save(path,workspace::calculate_part_with_resolved_references(kernel,shaft));
            if(qEnvironmentVariableIsSet("ZIMA_CAPTURE_GUIDE_DIALOGS")) {
                const auto original=ApplicationSettings::load();
                const auto restore=qScopeGuard([&]{apply_application_translations(application,original);});
                for(const auto* language:{"cs","en","de","fr","ru","pl","it","es","pt","zh","ja","ar","fa","he","tr","hi"}) {
                    QTemporaryDir config;
                    check(config.isValid(),"Cannot isolate FEM guide settings");
                    QSettings ini(config.filePath("config.ini"),QSettings::IniFormat);
                    ini.setValue("Application/Language",language);
                    ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));
                    ini.sync();
                    apply_application_translations(application,ApplicationSettings::load(config.path()));
                    AssemblyWorkspaceWindow guide(QString::fromStdWString(directory.wstring()),config.path());
                    guide.setAttribute(Qt::WA_DontShowOnScreen);
                    guide.resize(1500,1100);guide.show();
                    check(guide.open_document_path(QString::fromStdWString(path.wstring())),"Cannot open shaft guide Part");
                    guide.activate_body(fem);flush();
                    QEventLoop capture;QTimer::singleShot(250,&capture,&QEventLoop::quit);capture.exec();
                }
            }
            window.resize(1500,1100);window.show();
            check(window.open_document_path(QString::fromStdString(document::path_to_utf8(path))),"Shaft fixture did not open");
            window.activate_body(fem);flush();
            auto& session=window.workspace_.open_part(shaft.document_id)->session;
            auto* view=window.viewer_;auto* tree=window.tree_;
            const auto current=[&]{return dynamic_cast<FemConditionDialog*>(window.properties_dialog_);};
            const auto saved=[&](const std::string& id){return workspace::find_fem_condition(session.document(),fem,id);};
            const auto row=[&](const std::string& id)->QTreeWidgetItem* {
                for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="fem-condition"&&(*it)->data(0,Qt::UserRole).toString().toStdString()==id)return *it;
                return nullptr;
            };
            const auto mouse=[&](QPointF point,QEvent::Type type,Qt::MouseButton button) {
                QMouseEvent event(type,point,QPointF(view->mapToGlobal(point.toPoint())),button,
                    type==QEvent::MouseButtonPress?Qt::MouseButtons(button):Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(view,&event);flush();
            };
            const auto pick_cylinder=[&](FemConditionDialog* dialog) {
                dialog->arm(0);view->fit_all();flush();std::optional<QPointF> hit;
                for(int y=7;y<view->height();y+=13)for(int x=7;x<view->width();x+=13) {
                    const auto choices=view->selection_candidates_at(QPointF(x,y));
                    for(const auto& candidate:choices) {
                        document::FemCondition probe=dialog->pending_value();probe.references={{candidate.owner_id,candidate.semantic_key,{}}};
                        check(candidate.kind==viewer::CandidateKind::Face&&document::fem_cylindrical_support(probe,material->mesh).has_value(),
                            "Cylindrical region offers a noncylindrical or foreign face");
                        if(!hit)hit=QPointF(x,y);
                    }
                }
                check(hit.has_value(),"Cylindrical region offers no actual shaft face");
                mouse(*hit,QEvent::MouseMove,Qt::NoButton);mouse(*hit,QEvent::MouseButtonPress,Qt::LeftButton);mouse(*hit,QEvent::MouseButtonRelease,Qt::LeftButton);
                check(dialog->pending_value().references.size()==1&&!dialog->active_input(),"Cylinder picking did not retain its exact reference");
            };
            const auto band=[&](const char* action) {
                auto* command=window.findChild<QAction*>(action);check(command&&command->isEnabled(),"Shaft condition shortcut unavailable");
                command->trigger();flush();auto* dialog=current();check(dialog,"Shaft condition did not open");
                dialog->findChild<QPushButton*>("containerDefaultOriginButton")->click();flush();
                dialog->findChild<QComboBox*>("femConditionRegion")->setCurrentIndex(4);flush();
                check(!dialog->findChild<QCheckBox*>("femProjectSketch")->isVisible()&&!dialog->findChild<QPushButton*>("femEditSketch")->isVisible(),
                    "Cylindrical region exposes unrelated Sketch controls");
                pick_cylinder(dialog);
                dialog->findChild<QDoubleSpinBox*>("femCylinderOffset")->setValue(8);
                dialog->findChild<QDoubleSpinBox*>("femCylinderLength")->setValue(4);flush();
                const auto& c=*window.fem_condition_preview_->cylindrical_region;
                check(c.reference_valid&&std::abs(c.radius-5)<1e-10&&std::abs(c.origin.z-8)<1e-10&&c.axis.z>0.999,
                    "Cylinder preview left its exact shaft or authored direction");
                check(dialog->parentWidget()==&window&&dialog->windowType()==Qt::SubWindow&&!dialog->buttons()->button(QDialogButtonBox::Apply),
                    "Shaft condition bypasses shared properties");
                return dialog;
            };
            const auto accept=[&](FemConditionDialog* dialog) {
                dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
                if(current())throw std::runtime_error("Shaft condition OK: "+current()->findChild<QLabel*>("femConditionStatus")->text().toStdString());
            };
            const auto revision=session.revision(),calculations=kernel::body_calculation_count.load();
            auto* dialog=band("femConstraintAction");
            auto* mode=dialog->findChild<QComboBox*>("femSupportMode");
            check(mode->isVisible()&&mode->count()==2,"Cylinder constraint has no XYZ/radial mode switch");
            mode->setCurrentIndex(1);dialog->findChild<QCheckBox*>("femAxialRestraint")->setChecked(true);flush();
            check(dialog->pending_value().radial_support&&dialog->pending_value().axially_restrained,"Radial/axial definition lost");
            check(session.revision()==revision&&kernel::body_calculation_count.load()==calculations,"Cylinder draft calculated material or changed history");
            const auto support_id=dialog->pending_value().id;accept(dialog);
            check(saved(support_id)&&saved(support_id)->radial_support&&saved(support_id)->cylindrical_region->reference_valid,"Cylindrical bearing did not persist");
            window.undo_action_->trigger();flush();check(!saved(support_id),"Bearing creation Undo failed");
            window.redo_action_->trigger();flush();check(saved(support_id),"Bearing creation Redo failed");
            const auto inspect_revision=session.revision();window.show_tree_item_properties(row(support_id));flush();dialog=current();
            accept(dialog);check(session.revision()==inspect_revision,"Unchanged bearing OK created history");
            window.show_tree_item_properties(row(support_id));flush();dialog=current();
            dialog->findChild<QDoubleSpinBox*>("femCylinderLength")->setValue(6);dialog->reject();flush();
            check(saved(support_id)->cylindrical_region->length_mm==4&&session.revision()==inspect_revision,"Bearing Cancel committed its draft");
            dialog=band("femMomentAction");const auto moment_id=dialog->pending_value().id;
            dialog->findChild<QComboBox*>("femMomentFrame")->setCurrentIndex(2);
            dialog->findChild<QDoubleSpinBox*>("femMomentValue")->setValue(1);
            dialog->findChild<QCheckBox*>("femMomentReverse")->setChecked(true);flush();
            const auto* geometry=dialog->findChild<QTableWidget*>("femConditionGeometry");const int top=geometry->mapTo(dialog,QPoint{}).y();
            dialog->resize(dialog->width()+80,dialog->height()+80);flush();
            check(geometry->mapTo(dialog,QPoint{}).y()==top&&geometry->rowHeight(0)==32,"Shaft properties resize displaced its fields");
            accept(dialog);check(saved(moment_id)&&saved(moment_id)->moment_Nm==1&&saved(moment_id)->moment_reversed,"Moment magnitude/direction did not persist");
            check(std::ranges::any_of(view->mesh().constraint_markers,[&](const auto& mark){return mark.reference.owner_id==moment_id&&mark.label.find("N·m")!=std::string::npos;}),
                "Moment has no visible value and units");
            window.show_tree_item_properties(row(moment_id));flush();dialog=current();
            dialog->findChild<QComboBox*>("femMomentFrame")->setCurrentIndex(0);
            dialog->findChild<QDoubleSpinBox*>("femMomentX")->setValue(.25);
            dialog->findChild<QDoubleSpinBox*>("femMomentY")->setValue(-.5);
            dialog->findChild<QDoubleSpinBox*>("femMomentZ")->setValue(1.);
            dialog->findChild<QCheckBox*>("femMomentReverse")->setChecked(false);accept(dialog);
            check(saved(moment_id)->moment_frame==document::FemMomentFrame::Global&&
                saved(moment_id)->moment_components_Nm==kernel::Vec3{.25,-.5,1.},
                "Moment component combination did not commit through Properties");
            session.document().save(path,session.calculated_boundaries());
            check(workspace::find_fem_condition(document::PartDocument::load(path),fem,moment_id)->moment_components_Nm==kernel::Vec3{.25,-.5,1.},
                "Moment component combination did not reopen");
            window.undo_action_->trigger();flush();
            check(saved(moment_id)->moment_frame==document::FemMomentFrame::Cylinder,"Moment frame Undo failed");
            window.redo_action_->trigger();flush();
            check(saved(moment_id)->moment_components_Nm==kernel::Vec3{.25,-.5,1.},"Moment components Redo failed");
            window.undo_action_->trigger();flush();
            session.document().save(path,session.calculated_boundaries());
            const auto reopened=document::PartDocument::load(path);
            check(reopened.body_history.find(fem)->fem->conditions==session.document().body_history.find(fem)->fem->conditions,"Shaft conditions changed through native save/reopen");
            const auto previous=*saved(moment_id);window.show_tree_item_properties(row(moment_id));flush();dialog=current();
            dialog->findChild<QDoubleSpinBox*>("femCylinderOffset")->setValue(100);flush();
            const auto failed_revision=session.revision();dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(current()&&session.revision()==failed_revision&&*saved(moment_id)==previous,"First failed cylindrical OK modified the definition");
            accept(dialog);check(!saved(moment_id)->calculation_error.empty(),"Second failed cylindrical OK did not retain an unresolved definition");
            window.undo_action_->trigger();flush();check(*saved(moment_id)==previous,"Failed cylinder Undo did not restore its valid definition");
            window.redo_action_->trigger();flush();check(!saved(moment_id)->calculation_error.empty(),"Failed cylinder Redo lost its diagnostic");
            window.undo_action_->trigger();flush();
#ifdef ZIMA_ENABLE_FEM_MESHER
            window.generate_fem_mesh();flush();check(window.active_generated_fem_mesh(),"Shaft GUI meshing failed");
            window.solve_fem_statics();flush();check(window.active_fem_deformation(),"Shaft GUI moment/radial solve failed");
            const auto mesh_progress=window.operation_progress_generation_;
            window.show_tree_item_properties(row(moment_id));flush();dialog=current();
            dialog->findChild<QDoubleSpinBox*>("femMomentValue")->setValue(2);accept(dialog);
            check(window.active_generated_fem_mesh()&&!window.active_fem_deformation(),"Moment magnitude failed mesh reuse or retained stale results");
            window.generate_fem_mesh();flush();check(window.operation_progress_generation_==mesh_progress,"Moment magnitude unnecessarily regenerated the mesh");
            window.show_tree_item_properties(row(moment_id));flush();dialog=current();
            dialog->findChild<QDoubleSpinBox*>("femCylinderLength")->setValue(6);accept(dialog);
            check(!window.active_generated_fem_mesh(),"Changed cylinder length reused stale mesh regions");
            window.undo_action_->trigger();flush();check(window.active_generated_fem_mesh(),"Cylinder extent Undo did not restore the matching mesh");
            window.undo_action_->trigger();flush();check(window.active_fem_deformation(),"Moment Undo did not restore the matching result");
#endif
            check(kernel::body_calculation_count.load()==calculations,"Shaft FEM interaction regenerated CAD material");
            window.grab().save(QString::fromStdString(document::path_to_utf8(directory/"fem-shaft-result.png")));
            std::cout<<"Shaft FEM GUI: exact cylinder picking, shared placement, preview, radial/axial mode, Moment, Cancel, no-op, failed OK, native reopen, Undo/Redo and solve passed\n";
            return 0;
        }
