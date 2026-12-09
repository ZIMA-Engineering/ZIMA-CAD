// Exercise the real insertion menu, filtered picker and private placement draft.
// Repeated source IDs intentionally differ only by their full occurrence paths.
static int verify_subassembly_mate(QApplication& application,AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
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
        const auto run=[&](const char* command) {
            const auto result=window.execute_console_command(command);check(result.ok,result.message.c_str());flush();return result.data;
        };
        const auto source_bytes=[&](const std::filesystem::path& path) {
            QFile file(QString::fromStdString(document::path_to_utf8(path)));check(file.open(QIODevice::ReadOnly),"Cannot read source witness");return file.readAll();
        };
        const auto editor=[&] {
            ComponentPropertiesDialog* result{};
            for(auto* candidate:window.findChildren<QDialog*>())
                if(auto* dialog=dynamic_cast<ComponentPropertiesDialog*>(candidate);dialog&&dialog->isVisible())result=dialog;
            check(result,"Subassembly Properties missing");return result;
        };
        window.showMaximized();flush();
        for(int variant=0;variant<3;++variant) {
            const auto name="nested-mate-"+std::to_string(variant);
            auto part=document::PartDocument::create_default();const auto feature=test::rectangular_feature(part,{24,18,14});
            part.insert_history_entry(document::PartHistoryKind::Feature,feature.id);part.history.push_back(feature);
            kernel::OcctKernel kernel;auto calculated=kernel.evaluate_history(part.kernel_operations());
            if(variant==1) {
                kernel::StepProduct product;product.definition_id=name;product.name=name;product.body=calculated.back();
                const auto step=directory/(name+".step");kernel.export_step(product,document::path_to_utf8(step));
                auto imported=interchange::import_step_part(document::PartDocument::create_default(),{},step);
                part=std::move(imported.document);calculated=std::move(imported.calculated);
            }
            const auto part_file=directory/(name+".prtz");part.save(part_file,calculated);
            auto inner=assembly::AssemblyDocument::create_default();inner.name=name+"-inner";
            auto leaf=assembly::AssemblyDocument::create_part_occurrence("Leaf",part.document_id,part_file,calculated.back());
            leaf.placement={3,4,5,0,0,19};
            auto companion=leaf;companion.occurrence_id=kernel::make_stable_id();companion.placement.y+=30;
            inner.components={leaf,companion};const auto inner_file=directory/(inner.name+".asmz");inner.save(inner_file);
            auto middle=assembly::AssemblyDocument::create_default();middle.name=name+"-middle";
            auto nested=assembly::AssemblyDocument::create_assembly_occurrence("Inner",inner.document_id,inner_file,inner);
            nested.placement={6,9,4,0,11,27};middle.components={nested};
            const auto middle_file=directory/(middle.name+".asmz");middle.save(middle_file);
            auto group=assembly::AssemblyDocument::create_default();group.name=name+"-owner";
            auto fixed=assembly::AssemblyDocument::create_assembly_occurrence("Fixed",middle.document_id,middle_file,middle);
            fixed.grounded=true;fixed.placement={-70,0,0,0,0,13};group.components={fixed};
            const auto file=directory/(group.name+".asmz");group.save(file);
            const auto inner_before=source_bytes(inner_file),middle_before=source_bytes(middle_file),part_before=source_bytes(part_file);
            check(window.open_document_path(QString::fromStdString(middle_file.string())),"Insertion source did not open");flush();
            std::string prefix;
            if(variant==2) {
                auto outer=assembly::AssemblyDocument::create_default();outer.name=name+"-outer";
                auto owner=assembly::AssemblyDocument::create_assembly_occurrence("Owner",group.document_id,file,group);
                owner.placement={21,-9,7,0,0,31};outer.components={owner};
                auto passive=owner;passive.occurrence_id=kernel::make_stable_id();passive.placement.x+=150;outer.components.push_back(passive);
                const auto outer_file=directory/(outer.name+".asmz");outer.save(outer_file);
                check(window.open_document_path(QString::fromStdString(outer_file.string())),"Outer fixture did not open");flush();
                prefix=assembly::InstancePath{{owner.occurrence_id}}.encoded();
                check(window.activate_occurrence_for_test(prefix),"Nested owning Assembly activation failed");flush();
            } else {check(window.open_document_path(QString::fromStdString(file.string())),"Owning Assembly did not open");flush();}
            const auto body_calls=kernel::body_calculation_count.load();
            auto* menu=window.findChild<QMenu*>("insertComponentMenu");check(menu,"Insert component menu missing");
            menu->aboutToShow();QAction* insert{};
            for(auto* action:menu->actions())if(action->objectName()=="insertSourceAction"&&action->text().startsWith(QString::fromStdString(middle.name)))insert=action;
            check(insert&&insert->isEnabled(),"Subassembly source absent from insertion menu");insert->trigger();flush();
            auto* dialog=editor();const auto moving=dialog->pending_value().occurrence_id;
            const auto inserted_snapshot=dialog->pending_value().nested_snapshot;
            check(inserted_snapshot.size()==1&&inserted_snapshot[0].occurrence_id==nested.occurrence_id&&inserted_snapshot[0].placement==nested.placement&&
                inserted_snapshot[0].children.size()==2&&inserted_snapshot[0].children[0].placement==leaf.placement&&
                inserted_snapshot[0].children[1].placement==companion.placement,"Insertion changed authored internal frames");
            dialog->set_pending_placement({35,0,0,0,0,13});flush();
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());
            check(view,"Subassembly View missing");view->fit_all();flush();
            auto* table=dialog->findChild<QTableWidget*>("componentPlacementTable");check(table,"Subassembly reference table missing");
            const auto local=[&](const std::string& id){return assembly::InstancePath{{id,nested.occurrence_id,leaf.occurrence_id}};};
            const auto displayed=[&](const std::string& id) {
                auto path=assembly::InstancePath::decode(prefix);for(const auto& child:local(id).occurrence_ids)path=path.child(child);return path.encoded();
            };
            std::string chosen_key;
            const auto pick=[&](int column) {
                click(table->viewport(),table->visualItemRect(table->item(0,column)).center());
                const auto* active=dynamic_cast<ui::ReferenceCellItem*>(table->item(0,column));
                check(active&&active->is_active_input(),"Subassembly reference field did not arm");
                const auto wanted=displayed(column==1?moving:fixed.occurrence_id);
                ComponentReferenceKindIndex kinds;kinds.rebuild(view->mesh().original_references);
                std::optional<QPointF> pixel;std::optional<viewer::ViewerCandidate> selected;
                for(int y=15;y<view->height()&&!pixel;y+=14)for(int x=15;x<view->width()&&!pixel;x+=14) {
                    const QPointF point(x,y);const auto candidates=view->selection_candidates_at(point);
                    // The armed side must exclude the entire opposite subtree,
                    // and every passive occurrence outside the active owner.
                    for(const auto& item:candidates)if(item.kind==viewer::CandidateKind::Face) {
                        const auto path=assembly::InstancePath::decode(item.instance_path);
                        const auto owner_path=assembly::InstancePath::decode(prefix);
                        if(path==owner_path){check(column==2,"Moving side accepted the owning Assembly");continue;}
                        check(path.occurrence_ids.size()>owner_path.occurrence_ids.size()&&
                            std::equal(owner_path.occurrence_ids.begin(),owner_path.occurrence_ids.end(),path.occurrence_ids.begin()),
                            "Picker escaped the active owning Assembly");
                        check((path.occurrence_ids[owner_path.occurrence_ids.size()]==moving)==(column==1),"Picker accepted self or the wrong moving subtree");
                    }
                    const auto found=std::ranges::find_if(candidates,[&](const auto& candidate) {
                        return candidate.kind==viewer::CandidateKind::Face&&candidate.instance_path==wanted&&kinds.is_plane(placement_reference_source_candidate(candidate))&&
                            (chosen_key.empty()||placement_reference_source_candidate(candidate).semantic_key==chosen_key);
                    });
                    if(found==candidates.end())continue;
                    QMouseEvent hover(QEvent::MouseMove,point,QPointF(view->mapToGlobal(point.toPoint())),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
                    QApplication::sendEvent(view,&hover);flush();
                    for(std::size_t cycle=0;cycle<candidates.size()&&view->hovered_candidate()!=std::optional{*found};++cycle)click(view,point,Qt::RightButton);
                    check(view->hovered_candidate()==std::optional{*found},"Nested face mouse cycle selected a different candidate");
                    pixel=point;selected=*found;
                }
                check(pixel.has_value(),"Nested planar face was not offered by the real View picker");
                if(chosen_key.empty())chosen_key=placement_reference_source_candidate(*selected).semantic_key;
                click(view,*pixel);
                check(!dialog->placement_references().empty(),"Nested face click did not enter the reference");
                const auto& row=dialog->placement_references().front();const auto& ref=column==1?row.component_reference:row.target_reference;
                check(ref.instance_path==local(column==1?moving:fixed.occurrence_id)&&ref.semantic_key==chosen_key,
                    "Nested face reference lost its owner-relative leaf identity");
            };
            if(variant==1){pick(2);pick(1);}else{pick(1);pick(2);}
            auto refs=dialog->placement_references();refs.front().offset=7;dialog->set_placement_references(refs);flush();
            check(dialog->findChild<QLabel*>("componentPlacementError")->text().isEmpty(),"Nested planar mate preview failed");
            const auto snapshot=dialog->pending_value().nested_snapshot;
            check(snapshot==inserted_snapshot,
                "Mate preview changed internal component frames");
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            run("save");
            const auto verify=[&](const assembly::AssemblyDocument& doc) {
                const auto* item=doc.find_occurrence(moving);check(item&&item->placement_valid,"Nested mate is unresolved");
                check(item->placement_references==refs&&item->nested_snapshot==snapshot,"Nested reference identity or internal frames changed");
                check(doc.find_occurrence(fixed.occurrence_id)->placement==fixed.placement,"Mate moved its grounded target");
                const auto a=doc.resolve_plane(refs.front().component_reference),b=doc.resolve_plane(refs.front().target_reference);
                check(a.status==assembly::MateStatus::Valid&&b.status==assembly::MateStatus::Valid,"Nested exact support is unavailable");
                const auto& n=b.plane.normal;const auto& p=a.plane.point;const auto& q=b.plane.point;const auto& m=a.plane.normal;
                check(std::abs((p.x-q.x)*n.x+(p.y-q.y)*n.y+(p.z-q.z)*n.z-7)<1e-6,"Nested plane distance equation failed");
                check(std::abs(m.x*n.x+m.y*n.y+m.z*n.z-(refs.front().flip?-1.:1.))<1e-8,"Nested plane orientation equation failed");
            };
            auto reopened=assembly::AssemblyDocument::load(file);verify(reopened);reopened.calculate_placement_references();verify(reopened);
            // Repeated signed edits and orientation reversal use exact authored
            // plane supports, independently of the visible display triangles.
            for(const bool flip:{false,true,false})for(const double offset:{0.,-4.,19.,7.}) {
                auto trial=reopened;auto* component=trial.find_occurrence(moving);
                component->placement_references[0].offset=offset;component->placement_references[0].flip=flip;
                trial.calculate_placement_references();
                const auto a=trial.resolve_plane(refs[0].component_reference),b=trial.resolve_plane(refs[0].target_reference);
                const auto& p=a.plane.point;const auto& q=b.plane.point;const auto& n=b.plane.normal;const auto& m=a.plane.normal;
                check(component->placement_valid&&a.status==assembly::MateStatus::Valid&&b.status==assembly::MateStatus::Valid&&
                    std::abs((p.x-q.x)*n.x+(p.y-q.y)*n.y+(p.z-q.z)*n.z-offset)<1e-6&&
                    std::abs(m.x*n.x+m.y*n.y+m.z*n.z-(flip?-1.:1.))<1e-8,
                    "Repeated nested distance/Flip equation failed");
                check(component->nested_snapshot==snapshot,"Repeated mate edit moved internal components");
                reopened=std::move(trial);
            }
            auto broken=reopened;const auto retained=broken.find_occurrence(moving)->placement;
            broken.find_occurrence(moving)->placement_references[0].target_reference.semantic_key="missing-nested-plane";
            broken.calculate_placement_references();
            check(!broken.find_occurrence(moving)->placement_valid&&broken.find_occurrence(moving)->placement==retained,
                "Missing nested reference did not retain the last valid frame");
            broken.find_occurrence(moving)->placement_references=refs;broken.calculate_placement_references();verify(broken);
            run("undo");run("save");check(!assembly::AssemblyDocument::load(file).find_occurrence(moving),"Insertion Undo retained the subassembly");
            run("redo");run("save");verify(assembly::AssemblyDocument::load(file));
            auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* item{};
            auto moving_path=assembly::InstancePath::decode(prefix).child(moving).encoded();
            for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+1).toString().toStdString()==moving_path&&
                (*it)->data(0,Qt::UserRole+3).toString().endsWith("-occurrence")){item=*it;break;}
            check(item,"Inserted subassembly Tree row missing");window.show_tree_item_properties(item);flush();dialog=editor();
            check(dialog->placement_references()==refs,"Reopened Properties lost the nested face reference");
            // Tree reference entry shares the same filter. All supported datum
            // kinds must retain the leaf path, not only round or planar faces.
            table=dialog->findChild<QTableWidget*>("componentPlacementTable");
            for(const auto* semantic:{"origin:point","origin:axis:z","origin:plane:xy"}) {
                dialog->set_placement_references({});flush();
                for(int column:{1,2}) {
                    click(table->viewport(),table->visualItemRect(table->item(0,column)).center());
                    const auto path=displayed(column==1?moving:fixed.occurrence_id);QTreeWidgetItem* datum{};
                    for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+1).toString().toStdString()==path&&
                        (*it)->data(0,Qt::UserRole+3).toString()=="origin-reference"&&(*it)->data(0,Qt::UserRole+5).toString()==semantic&&
                        (*it)->data(0,Qt::UserRole).toString().toStdString()==part.document_id+":origin"){datum=*it;break;}
                    check(datum,"Nested source datum Tree row missing");
                    for(auto* parent=datum->parent();parent;parent=parent->parent())tree->expandItem(parent);
                    tree->scrollToItem(datum);flush();click(tree->viewport(),tree->visualItemRect(datum).center());
                    check(!dialog->placement_references().empty(),"Nested datum click did not create a mate row");
                    const auto& row=dialog->placement_references()[0];const auto& reference=column==1?row.component_reference:row.target_reference;
                    check(reference.semantic_key==semantic&&reference.instance_path==local(column==1?moving:fixed.occurrence_id),
                        "Nested point/axis/plane did not retain the selected path");
                }
                check(dialog->findChild<QLabel*>("componentPlacementError")->text().isEmpty()&&dialog->pending_value().nested_snapshot==snapshot,
                    "Nested datum mate failed or moved internal components");
            }
            auto* default_origin=dialog->findChild<QPushButton*>("componentDefaultOriginButton");check(default_origin,"Default Origin action missing");
            default_origin->click();flush();
            const auto origin_placement=dialog->pending_value().placement;
            check(dialog->placement_references().size()==3&&std::abs(origin_placement.x)+std::abs(origin_placement.y)+std::abs(origin_placement.z)<1e-7&&
                dialog->pending_value().nested_snapshot==snapshot,"Default Origin failed to place the complete subassembly");
            auto changed=refs;changed.front().offset=12;dialog->set_placement_references(changed);flush();
            dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();run("save");verify(assembly::AssemblyDocument::load(file));
            check(source_bytes(inner_file)==inner_before&&source_bytes(middle_file)==middle_before,
                "Mating modified an internal source Assembly");
            check(source_bytes(part_file)==part_before,"Mating modified the source Part");
            check(kernel::body_calculation_count.load()==body_calls,"Nested mating recalculated material");
            view->grabFramebuffer().save(QString::fromStdString((directory/(name+".png")).string()));
            std::cout<<"Nested mate case "<<variant<<": insertion, View planes, ownership, equations, regeneration, reopen, Cancel and Undo/Redo passed\n";
        }
        return 0;
    }catch(const std::exception& error){std::cerr<<"Nested mate GUI: "<<error.what()<<'\n';return 1;}
}
