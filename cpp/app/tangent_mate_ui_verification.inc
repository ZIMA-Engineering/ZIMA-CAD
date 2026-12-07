static int verify_tangent_mate(QApplication& application,AssemblyWorkspaceWindow& window,const std::filesystem::path& root) {
    try {
        const auto directory=root/("tangent-mate-"+QUuid::createUuid().toString(QUuid::Id128).toStdString());
        std::filesystem::create_directories(directory);
        const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        const auto run=[&](const QString& command){const auto result=window.execute_console_command(command);if(!result.ok)throw std::runtime_error(result.message);return result.data;};
        kernel::OcctKernel kernel;kernel::RevolutionRequest sphere;sphere.surface_result=true;
        sphere.axis_direction={0,1,0};sphere.profile_region_id="sphere-region";
        sphere.outer_profile=kernel::ExtrusionRequest::CurvedProfile{{kernel::ExtrusionRequest::ArcCurve{{0,-10,0},{10,0,0},{0,10,0}}}};
        sphere.outer_edge_source_ids={"meridian"};sphere.outer_vertex_source_ids={"south"};sphere.open_profile_end_id="north";
        kernel::ExtrusionRequest slab;
        slab.outer_profile=kernel::ExtrusionRequest::PolygonProfile{{{-15,-20,-6},{15,-20,-6},{15,20,-6},{-15,20,-6}}};
        slab.direction={0,0,6};slab.profile_region_id="slab-region";slab.outer_boundary_id="slab-boundary";
        slab.outer_edge_source_ids={"a","b","c","d"};slab.outer_vertex_source_ids={"pa","pb","pc","pd"};
        const auto make_source=[&](const char* name,const kernel::BodyResult& body) {
            kernel::StepProduct product;product.definition_id=name;product.name=name;product.body=body;
            const auto step=directory/(std::string(name)+".step");kernel.export_step(product,document::path_to_utf8(step));
            auto imported=interchange::import_step_part(document::PartDocument::create_default(),{},step);
            const auto file=directory/(std::string(name)+".prtz");imported.document.save(file,imported.calculated);
            return assembly::AssemblyDocument::create_part_occurrence(name,imported.document.document_id,file,imported.calculated.back());
        };
        auto ball=make_source("Tangent-ball",kernel.evaluate_history({{"sphere",sphere}}).back());
        auto plane=make_source("Tangent-plane",kernel.evaluate_history({{"slab",slab}}).back());
        kernel::ExtrusionRequest cylinder;cylinder.outer_profile=kernel::ExtrusionRequest::CircleProfile{{0,0,0},10};
        cylinder.direction={0,0,30};cylinder.profile_region_id="cylinder-region";cylinder.outer_edge_source_ids={"circle"};
        auto roller=make_source("Tangent-cylinder",kernel.evaluate_history({{"cylinder",cylinder}}).back());
        ball.placement={40,0,25};roller.placement={40,0,25};
        window.showMaximized();flush();
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());
        auto* tree=window.findChild<QTreeWidget*>("documentTree");check(view&&tree,"Tangent viewer or Tree missing");
        const auto mouse=[&](QPointF p,QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons held){QMouseEvent event(type,p,QPointF(view->mapToGlobal(p.toPoint())),button,held,Qt::NoModifier);QApplication::sendEvent(view,&event);flush();};
        const auto editor=[&]()->ComponentPropertiesDialog* {
            for(auto* candidate:window.findChildren<QDialog*>())if(auto* dialog=dynamic_cast<ComponentPropertiesDialog*>(candidate);dialog&&dialog->isVisible())return dialog;
            return nullptr;
        };
        for(bool cylindrical:{false,true})for(bool moving_round:{true,false}) {
            const auto& round=cylindrical?roller:ball;
            const auto stem=std::string(moving_round?"moving-":"fixed-")+(cylindrical?"cylinder":"sphere");
            auto group=assembly::AssemblyDocument::create_default();
            auto moving=moving_round?round:plane,fixed=moving_round?plane:round;fixed.grounded=true;
            group.components={fixed,moving};const auto file=directory/(stem+".asmz");group.save(file);
            check(window.open_document_path(QString::fromStdString(file.string())),"Tangent Assembly could not open");flush();view->fit_all();flush();
            const auto open=[&] {
                QTreeWidgetItem* row{};
                for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString().toStdString()==moving.occurrence_id&&
                    (*it)->data(0,Qt::UserRole+3).toString().endsWith("-occurrence")){row=*it;break;}
                check(row,"Tangent Tree occurrence missing");window.show_tree_item_properties(row);flush();check(editor(),"Tangent Properties missing");
            };
            const auto before_open=run("documents");const auto calls=kernel::body_calculation_count.load();open();
            const auto unchanged=run("documents");
            // Properties lazily opens the read-only source for its Family choices.
            // This may add a clean document, but must not edit any existing one.
            for(const auto& old:before_open) {
                const auto found=std::ranges::find_if(unchanged,[&](const auto& value){return value.at("id")==old.at("id");});
                check(found!=unchanged.end() && *found==old,"Opening tangent Properties changed an existing document");
            }
            for(const auto& value:unchanged)if(std::ranges::none_of(before_open,[&](const auto& old){return old.at("id")==value.at("id");}))
                check(value.at("revision")==0 && value.at("dirty")==false && value.at("needs_save")==false,
                    "Opening tangent Properties modified its newly loaded source");
            auto* dialog=editor();auto* table=dialog->findChild<QTableWidget*>("componentPlacementTable");check(table,"Tangent table missing");
            const auto pick=[&](int column) {
                table->cellClicked(0,column);flush();ComponentReferenceKindIndex kinds;kinds.rebuild(view->mesh().original_references);
                const bool want_round=column==1?moving_round:!moving_round;
                const auto kind=want_round?(cylindrical?assembly::MateReferenceKind::CylinderFace:assembly::MateReferenceKind::SphereFace):assembly::MateReferenceKind::Face;
                const auto path=assembly::InstancePath{{column==1?moving.occurrence_id:fixed.occurrence_id}}.encoded();
                std::optional<QPointF> click;const viewer::PickingIndex picking(view->mesh());
                const auto matches=[&](const auto& candidate){return candidate.kind==viewer::CandidateKind::Face &&
                    candidate.instance_path==path && !candidate.owner_id.ends_with(":origin") && kinds.kind(candidate)==kind;};
                for(int y=15;y<view->height()&&!click;y+=12)for(int x=15;x<view->width()&&!click;x+=12) {
                    const QPointF point(x,y);const auto ray=view->ray_at(point);if(!ray)continue;
                    const auto faces=viewer::ordered_ray_candidates(view->mesh(),ray->first,ray->second,true,&picking);
                    if(std::ranges::none_of(faces,[&](const auto& face){return matches(viewer::ViewerCandidate{viewer::CandidateKind::Face,face.distance,
                        face.triangle,face.reference.owner_id,face.reference.semantic_key,face.reference.instance_path});}))continue;
                    QCursor::setPos(view->mapToGlobal(point.toPoint()));flush();mouse(point,QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
                    if(const auto candidate=view->hovered_candidate();candidate&&matches(*candidate))click=point;
                }
                check(click.has_value(),"Tangent surface not offered by actual picker");
                mouse(*click,QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);mouse(*click,QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
                check(!dialog->placement_references().empty(),"Tangent reference click did not populate row");
                check((column==1?dialog->placement_references()[0].component_reference:dialog->placement_references()[0].target_reference).kind==kind,
                    "Tangent click stored another surface kind");
            };
            pick(moving_round?1:2);pick(moving_round?2:1);
            const auto check_pending=[&] {
                const auto pending=dialog->pending_value();check(pending.placement_references.size()==1,"Tangent row count changed");
                const auto& row=pending.placement_references[0];check(row.mate_type==assembly::MateKind::Tangent,"Round-plane pair did not select tangency");
                auto preview=group;preview.components[1]=pending;
                const auto s=preview.resolve_sphere(moving_round?row.component_reference:row.target_reference);
                const auto p=preview.resolve_plane(moving_round?row.target_reference:row.component_reference);
                const auto cylinder=preview.resolve_cylinder(moving_round?row.component_reference:row.target_reference);
                const auto& c=cylindrical?cylinder.axis.point:s.center;const double radius=cylindrical?cylinder.radius:s.radius;
                const auto& q=p.plane.point;const auto& n=p.plane.normal;
                if(cylindrical) {
                    const auto& axis=cylinder.axis.direction;
                    check(std::abs(axis.x*n.x+axis.y*n.y+axis.z*n.z)<1e-9,"GUI cylinder axis is not parallel to plane");
                }
                check((cylindrical?cylinder.status:s.status)==assembly::MateStatus::Valid&&p.status==assembly::MateStatus::Valid&&
                    std::abs((c.x-q.x)*n.x+(c.y-q.y)*n.y+(c.z-q.z)*n.z-(row.flip?-radius:radius))<1e-7,"GUI tangent preview violates contact equation");
                check(preview.remaining_degrees_of_freedom(moving.occurrence_id)==(cylindrical?4:5),"GUI tangency lost free motion");
                check(dialog->findChild<QLabel*>("componentPlacementError")->text().isEmpty(),"GUI tangent preview reports an error");
            };
            check_pending();auto reference=dialog->placement_references()[0];
            auto* flip=table->cellWidget(0,5)->findChild<QAbstractButton*>();check(flip&&flip->isEnabled(),"Tangent side control disabled");
            for(int i=0;i<4;++i){flip->click();flush();check_pending();}
            check(dialog->placement_references()[0].flip==reference.flip,"Repeated side changes lost initial side");
            pick(2);check_pending();
            check(dialog->placement_references()[0].id==reference.id && dialog->placement_references()[0].flip==reference.flip,
                "Replacing a tangent support changed its row identity or selected side");
            reference=dialog->placement_references()[0];
            for(int column:{7,8}) {
                auto* eye=table->cellWidget(0,column)->findChild<QAbstractButton*>();check(eye&&eye->isEnabled(),"Tangent inspection eye disabled");
                eye->click();flush();check(!dialog->highlighted_references().empty(),"Tangent inspection did not expose exact reference");eye->click();flush();
            }
            dialog->resize(dialog->width()+70,dialog->height()+100);flush();
            check(!table->cellWidget(0,4)->isEnabled()&&!dialog->findChild<QToolButton*>("mateLimitsButton0")->isEnabled(),"Tangency exposes meaningless offset/limits");
            const auto after_draft=run("documents");
            if(after_draft!=unchanged)std::cerr<<"Tangent before "<<unchanged.dump()<<" after "<<after_draft.dump()<<'\n';
            if(kernel::body_calculation_count.load()!=calls)std::cerr<<"Tangent body calculations "<<calls<<" -> "<<kernel::body_calculation_count.load()<<'\n';
            check(after_draft==unchanged && kernel::body_calculation_count.load()==calls,"Tangent draft calculated a body or committed the document");
            dialog->grab().save(QString::fromStdString((directory/(stem+".png")).string()));
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(!editor(),"Tangent OK did not close");run("save");
            const auto saved=assembly::AssemblyDocument::load(file);check(saved.components[1].placement_references[0]==reference,"Tangent native save changed its reference/side");
            run("undo");run("redo");
            const auto settled=run("documents");open();dialog=editor();table=dialog->findChild<QTableWidget*>("componentPlacementTable");check_pending();
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();check(run("documents")==settled,"Unchanged tangent OK created a transaction");
            open();dialog=editor();table=dialog->findChild<QTableWidget*>("componentPlacementTable");
            table->cellWidget(0,5)->findChild<QAbstractButton*>()->click();flush();check_pending();
            dialog->reject();flush();check(run("documents")==settled,"Tangent Cancel committed the pending side");
            open();dialog=editor();table=dialog->findChild<QTableWidget*>("componentPlacementTable");
            table->cellWidget(0,7)->findChild<QAbstractButton*>()->click();flush();
            table->cellWidget(0,0)->findChild<QAbstractButton*>()->click();flush();
            check(dialog->placement_references().empty() && dialog->highlighted_references().empty(),
                "Removing tangency retained its row or inspection");
            pick(moving_round?1:2);pick(moving_round?2:1);check_pending();
            dialog->reject();flush();check(run("documents")==settled,"Cancelled tangent removal/re-entry changed the document");
            check(kernel::body_calculation_count.load()==calls,"Tangent lifecycle invoked body calculation");
        }
        std::cout<<"Tangent GUI: both moving supports and selection orders, exact View input, side switching, replacement, removal/re-entry, inspection, resizing, OK, Cancel, save and Undo/Redo passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<"Tangent GUI: "<<error.what()<<'\n';return 1;}
}
