static int verify_component_reference_flow(QApplication& application,AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    try {
        const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        const auto click=[&](QWidget* widget,QPointF point,Qt::MouseButton button=Qt::LeftButton) {
            for(const auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,point,QPointF(widget->mapToGlobal(point.toPoint())),button,
                    type==QEvent::MouseButtonPress?Qt::MouseButtons(button):Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(widget,&event);
            }
            flush();
        };
        const bool edges=qEnvironmentVariableIsSet("ZIMA_VERIFY_EDGE_MATES");
        auto part=document::PartDocument::create_default();
        const auto feature=edges?test::rectangular_feature(part,{16,12,20}):test::circular_feature(part,5,20);
        part.insert_history_entry(document::PartHistoryKind::Feature,feature.id);part.history.push_back(feature);
        kernel::OcctKernel kernel;const auto calculated=kernel.evaluate_history(part.kernel_operations());
        const auto source=directory/"reference-flow.prtz";part.save(source,calculated);
        auto group=assembly::AssemblyDocument::create_default();
        auto fixed=assembly::AssemblyDocument::create_part_occurrence("Fixed",part.document_id,source,calculated.back());fixed.grounded=true;
        auto moving=fixed;moving.occurrence_id=kernel::make_stable_id();moving.name="Moving";moving.grounded=false;moving.placement.x=35;
        if(edges){moving.placement.z=4.;moving.placement.rotation_x=12.;}
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_COMPONENT_PLACEMENT_CONTROLS")) {
            auto profile=sketcher::Sketch::create_default();
            static_cast<void>(profile.add_segment(-18.,-10.,-18.,12.));
            group.insert_sketch(std::move(profile));
        }
        group.components={fixed,moving};const auto file=directory/"reference-flow.asmz";group.save(file);
        window.showMaximized();check(window.open_document_path(QString::fromStdString(file.string())),"Reference flow fixture did not open");flush();
        auto* tree=window.findChild<QTreeWidget*>("documentTree");auto* view=window.findChild<QOpenGLWidget*>();
        check(tree&&view,"Reference flow Tree/View missing");
        const auto moving_path=assembly::InstancePath{{moving.occurrence_id}}.encoded();
        const auto fixed_path=assembly::InstancePath{{fixed.occurrence_id}}.encoded();
        const auto find=[&](const std::string& path,const char* kind,const std::string& key={}) {
            QTreeWidgetItem* result{};
            for(QTreeWidgetItemIterator it(tree);*it&&!result;++it)
                if((*it)->data(0,Qt::UserRole+1).toString().toStdString()==path &&
                    (*it)->data(0,Qt::UserRole+3).toString()==kind &&
                    (key.empty()||(*it)->data(0,Qt::UserRole+5).toString().toStdString()==key))result=*it;
            check(result,"Reference flow Tree row missing");return result;
        };
        const auto click_tree=[&](QTreeWidgetItem* item) {
            for(auto* parent=item->parent();parent;parent=parent->parent())tree->expandItem(parent);
            tree->scrollToItem(item);flush();click(tree->viewport(),tree->visualItemRect(item).center());
        };
        const auto open=[&] {
            window.show_tree_item_properties(find(moving_path,"part-occurrence"));flush();
            ComponentPropertiesDialog* result{};
            for(auto* candidate:window.findChildren<QDialog*>())if(auto* dialog=dynamic_cast<ComponentPropertiesDialog*>(candidate);dialog&&dialog->isVisible())result=dialog;
            check(result,"Reference flow Properties missing");return result;
        };
        auto* dialog=open();auto* table=dialog->findChild<QTableWidget*>("componentPlacementTable");check(table,"Reference flow table missing");
        int active_check{};
        const auto active=[&](int row,int column) {
            ++active_check;
            int count{};
            for(int r=0;r<table->rowCount();++r)for(int c:{1,2}) {
                auto* item=dynamic_cast<ui::ReferenceCellItem*>(table->item(r,c));
                if(item&&item->is_active_input()){++count;check(r==row&&c==column,"A different component reference cell is armed");}
            }
            if(count!=(row<0?0:1))throw std::runtime_error("Component reference active check "+std::to_string(active_check)+
                " expected row="+std::to_string(row)+" column="+std::to_string(column)+" count="+std::to_string(count));
        };
        const auto arm=[&](int row,int column){click(table->viewport(),table->visualItemRect(table->item(row,column)).center());active(row,column);};
        const auto pick=[&](int row,int column) {
            static constexpr const char* keys[]{"origin:plane:xy","origin:plane:yz","origin:plane:xz"};
            click_tree(find(column==1?moving_path:fixed_path,"origin-reference",keys[row]));
            const auto& refs=dialog->placement_references();
            check(refs.size()>static_cast<std::size_t>(row) &&
                (column==1?refs[row].component_reference:refs[row].target_reference).semantic_key==keys[row],
                "Component reference click did not store the selected plane");
        };
        const auto calls=kernel::body_calculation_count.load();
        const auto before=window.execute_console_command("documents").data;
        if(edges) {
            auto* mesh=dynamic_cast<viewer::MeshView*>(view);check(mesh,"Edge mate View missing");
            mesh->set_projection_mode(viewer::ProjectionMode::Orthographic);
            mesh->fit_points({{-13.,-15.,-15.},{48.,15.,15.}});flush();
            const auto select_edge=[&](const std::string& path) {
                const auto base=mesh->ray_at({0,0})->first;
                const auto right=mesh->ray_at({100,0})->first,down=mesh->ray_at({0,100})->first;
                for(const auto& edge:mesh->mesh().original_references.edges) {
                    const auto line=assembly::edge_axis(edge);
                    if(edge.reference.instance_path!=path||!line||std::abs(line->direction.z)<.9)continue;
                    const auto& ends=edge.exact_spline?edge.exact_spline->poles:edge.points;
                    const auto a=ends.front(),b=ends.back();
                    const auto coordinate=[&](kernel::Vec3 q) {
                        const kernel::Vec3 d{q.x-base.x,q.y-base.y,q.z-base.z};
                        return 100*(((a.x+b.x)/2-base.x)*d.x+((a.y+b.y)/2-base.y)*d.y+
                            ((a.z+b.z)/2-base.z)*d.z)/(d.x*d.x+d.y*d.y+d.z*d.z);
                    };
                    const QPointF pos(coordinate(right),coordinate(down));
                    const auto candidates=mesh->selection_candidates_at(pos);
                    if(candidates.empty()||candidates.front().kind!=viewer::CandidateKind::Edge||
                        candidates.front().semantic_key!=edge.reference.semantic_key||candidates.front().instance_path!=path)continue;
                    const auto key=edge.reference.semantic_key;
                    click(view,pos);return key;
                }
                throw std::runtime_error("No pickable straight component edge in View for "+path);
            };
            const auto verify=[&](const assembly::AssemblyDocument& doc,const char* stage) {
                std::cout<<"Verifying "<<stage<<std::endl;
                const auto& component=doc.components.at(1);
                const auto& row=component.placement_references.at(0);
                const auto a=doc.resolve_axis(row.component_reference),b=doc.resolve_axis(row.target_reference);
                check(component.placement_valid&&a.status==assembly::MateStatus::Valid&&b.status==assembly::MateStatus::Valid,
                    "Edge axis did not resolve");
                const auto u=a.axis.direction,v=b.axis.direction;
                const auto p=a.axis.point,q=b.axis.point;
                const kernel::Vec3 d{p.x-q.x,p.y-q.y,p.z-q.z};
                check(std::abs(u.x*v.x+u.y*v.y+u.z*v.z-(row.flip?-1.:1.))<1e-8&&
                    std::hypot(d.y*v.z-d.z*v.y,d.z*v.x-d.x*v.z,d.x*v.y-d.y*v.x)<1e-6,
                    "The two supporting lines do not coincide");
            };
            for(const bool target_first:{false,true}) {
                arm(0,target_first?2:1);
                if(target_first)select_edge(fixed_path);
                click_tree(find(moving_path,"origin-reference","origin:point"));
                if(!target_first)select_edge(fixed_path);
                active(1,1);
                const auto& contact=dialog->placement_references().front();
                check(contact.mate_type==assembly::MateKind::PointCoincident&&
                    contact.component_reference.kind==assembly::MateReferenceKind::Point&&
                    contact.target_reference.kind==assembly::MateReferenceKind::Axis,
                    "Origin on edge was not accepted in both pick orders");
                dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
                dialog=open();table=dialog->findChild<QTableWidget*>("componentPlacementTable");
            }
            for(const bool target_first:{false,true}) {
                arm(0,target_first?2:1);
                const auto first=select_edge(target_first?fixed_path:moving_path);
                active(0,target_first?1:2);
                const auto second=select_edge(target_first?moving_path:fixed_path);
                const auto refs=dialog->placement_references();
                check(refs.size()==1&&refs.front().mate_type==assembly::MateKind::AxisCoincident&&
                    refs.front().component_reference.instance_path.encoded()==moving_path&&
                    refs.front().target_reference.instance_path.encoded()==fixed_path&&
                    refs.front().component_reference.semantic_key==(target_first?second:first)&&
                    refs.front().target_reference.semantic_key==(target_first?first:second),"Incorrect edge mate identity");
                auto probe=group;probe.components[1]=dialog->pending_value();
                // Combine the reopened moving occurrence with a freshly calculated
                // target. A cache without preview metadata must keep the same direction.
                verify(probe,"fresh target with reopened component");
                const auto draft=probe.components[1].placement;
                probe.calculate_placement_references();verify(probe,"regeneration");
                const auto solved=probe.components[1].placement;
                check(std::hypot(draft.x-solved.x,draft.y-solved.y,draft.z-solved.z)<1.e-6&&
                    std::hypot(draft.rotation_x-solved.rotation_x,draft.rotation_y-solved.rotation_y,
                        draft.rotation_z-solved.rotation_z)<1.e-6,"Regeneration changed an aligned pose");
                check(kernel::body_calculation_count.load()==calls,"Edge selection recalculated material");
                dialog->buttons()->button(target_first?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();flush();
                if(!target_first) {
                    check(window.execute_console_command("documents").data==before,"Edge mate Cancel modified the document");
                    dialog=open();table=dialog->findChild<QTableWidget*>("componentPlacementTable");continue;
                }
                check(window.execute_console_command("save").ok,"Edge mate save failed");
                auto restored=assembly::AssemblyDocument::load(file);
                check(restored.components[1].placement_references==refs,"Edge mate did not persist");verify(restored,"save");
                check(window.execute_console_command("undo").ok&&window.execute_console_command("save").ok&&
                    assembly::AssemblyDocument::load(file).components[1].placement_references.empty(),"Edge mate Undo failed");
                check(window.execute_console_command("redo").ok&&window.execute_console_command("save").ok,"Edge mate Redo failed");
                verify(assembly::AssemblyDocument::load(file),"redo");
                auto& row=restored.components[1].placement_references.front();
                row.flip=!row.flip;restored.calculate_placement_references();verify(restored,"flip");
                test::resize_rectangular_feature(part,part.history.front(),{19,17,26});
                restored.components[1].calculated_source=kernel.evaluate_history(part.kernel_operations()).back();
                restored.calculate_placement_references();verify(restored,"resize");
                row.target_reference.owner_id=part.document_id+":origin";
                row.target_reference.semantic_key="origin:axis:z";
                restored.calculate_placement_references();verify(restored,"mixed");
                const auto retained=restored.components[1].placement;
                row.component_reference.semantic_key="missing-edge";restored.calculate_placement_references();
                check(!restored.components[1].placement_valid&&restored.components[1].placement==retained,
                    "Missing edge changed the last valid pose");
            }
            kernel::ViewerEdge invalid;
            invalid.reference.owner_id="test";invalid.reference.semantic_key="curve";
            invalid.points={{0.,0.,0.},{0.,0.,0.}};
            check(!assembly::edge_axis(invalid),"Zero-length edge became an axis");
            invalid.points.back().x=5.;
            invalid.exact_spline.emplace();invalid.exact_spline->degree=2;
            invalid.exact_spline->poles={{0.,0.,0.},{2.,1.,0.},{5.,0.,0.}};
            check(!assembly::edge_axis(invalid),"A chord of a curved edge became an axis");
            std::cout<<"Straight edge placement: both pick orders, Cancel, save, Undo/Redo, Flip, resize, mixed axis and lost edge passed\n";
            return 0;
        }
        #include "component_placement_controls_ui_verification.inc"
        arm(0,1);
        auto* origin=dialog->findChild<QPushButton*>("containerOriginSelectionButton");check(origin,"Component Origin button missing");
        origin->click();flush();active(-1,-1);
        click_tree(find(fixed_path,"part-occurrence"));
        check(!origin->isChecked(),"Component Origin chooser did not finish");active(0,1);
        check(dialog->placement_references().empty(),"Revealing an Origin assigned a reference without confirmation");
        check(window.execute_console_command("documents").data==before,"Revealing an Origin modified a document");
        for(int row=0;row<3;++row) {
            active(row,1);pick(row,1);active(row,2);pick(row,2);
            if(row==1) {
                const auto pending=dialog->pending_value();
                auto* mesh=dynamic_cast<viewer::MeshView*>(view);check(mesh,"Component View type missing");
                const auto vertices=mesh->mesh().vertices;
                click(origin,origin->rect().center());active(-1,-1);
                check(dialog->pending_value().placement==pending.placement&&dialog->placement_references()==pending.placement_references&&mesh->mesh().vertices==vertices,
                    "Arming Origin after two draft references changed placement or material");
                click(origin,origin->rect().center());active(2,1);
                check(dialog->pending_value().placement==pending.placement&&dialog->placement_references()==pending.placement_references&&mesh->mesh().vertices==vertices,
                    "Disarming Origin changed the uncommitted component placement");
            }
        }
        active(-1,-1);
        check(table->rowCount()==3&&!dialog->accepts_reference_row(3),"Fully constrained placement offered a spare row");
        const auto complete=dialog->placement_references();
        check(complete.size()==3&&std::abs(dialog->pending_value().placement.x)<1e-8,"Sequential planes did not align the component");
        auto under=complete;under[2]=under[0];under[2].id=complete[2].id;
        dialog->set_placement_references(under);flush();
        if(table->rowCount()!=4||!dialog->accepts_reference_row(3))
            throw std::runtime_error("A free component cannot receive a fourth mate: "+
                dialog->findChild<QLabel*>("componentDegreesOfFreedom")->text().toStdString()+" "+
                dialog->findChild<QLabel*>("componentPlacementError")->text().toStdString());
        arm(3,1);click_tree(find(moving_path,"origin-reference","origin:plane:xz"));active(3,2);
        click_tree(find(fixed_path,"origin-reference","origin:plane:xz"));active(-1,-1);
        check(dialog->placement_references().size()==4&&!dialog->accepts_reference_row(4),"Wrong row count at completion");
        auto partial=complete;partial[0].component_reference={};partial[2].component_reference={};
        dialog->set_placement_references(partial);arm(0,1);pick(0,1);active(2,1);pick(2,1);active(-1,-1);
        check(dialog->placement_references()[1]==complete[1],"Automatic entry replaced an already populated row");
        dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
        check(window.execute_console_command("documents").data==before,"Sequential placement Cancel changed the document");
        dialog=open();table=dialog->findChild<QTableWidget*>("componentPlacementTable");
        arm(0,2);pick(0,2);active(0,1);pick(0,1);active(1,1);
        click(view,QPointF(30,30),Qt::MiddleButton);active(-1,-1);
        check(dialog->placement_references().size()==1,"Short middle click discarded entered placement");
        arm(1,1);
        for(int row=1;row<3;++row){pick(row,1);active(row,2);pick(row,2);}
        active(-1,-1);const auto expected=dialog->placement_references();
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(window.execute_console_command("save").ok,"Sequential component placement save failed");
        check(assembly::AssemblyDocument::load(file).components[1].placement_references==expected,"Sequential component references did not persist");
        check(window.execute_console_command("undo").ok&&window.execute_console_command("redo").ok,"Sequential component placement Undo/Redo failed");
        check(window.execute_console_command("save").ok&&assembly::AssemblyDocument::load(file).components[1].placement_references==expected,
            "Sequential component placement Undo/Redo lost reference identities");
        check(kernel::body_calculation_count.load()==calls,"Component reference entry or Origin display calculated a solid");
        dialog=open();auto invalid=dialog->placement_references();invalid[0].target_reference.semantic_key="missing-plane";
        dialog->set_placement_references(invalid);
        const auto valid_documents=window.execute_console_command("documents").data;
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(dialog->isVisible()&&window.execute_console_command("documents").data==valid_documents,
            "First failed component OK closed Properties or changed the document");
        QPointer<ComponentPropertiesDialog> guarded_dialog=dialog;
        dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(!guarded_dialog||!guarded_dialog->isVisible(),"Unchanged second component OK did not close Properties");
        check(window.execute_console_command("save").ok,"Unresolved placement save failed");
        const auto unresolved=assembly::AssemblyDocument::load(file);
        check(!unresolved.components[1].placement_valid&&unresolved.components[1].placement_references==invalid,
            "Second component OK did not persist its unresolved definition");
        check(window.execute_console_command("undo").ok&&window.execute_console_command("save").ok&&
            assembly::AssemblyDocument::load(file).components[1].placement_valid,"Unresolved placement GUI Undo failed");
        check(window.execute_console_command("redo").ok&&window.execute_console_command("save").ok&&
            !assembly::AssemblyDocument::load(file).components[1].placement_valid,"Unresolved placement GUI Redo failed");
        std::cout<<"Component reference flow: Origin reveal, up to four rows, both entry orders, populated rows, middle stop, Cancel, save and Undo/Redo passed\n";return 0;
    }catch(const std::exception& error){std::cerr<<"Component reference flow: "<<error.what()<<'\n';return 1;}
}
