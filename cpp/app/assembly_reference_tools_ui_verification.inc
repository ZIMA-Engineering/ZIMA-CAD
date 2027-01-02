int verify_assembly_reference_tools(QApplication& application,
        zima::app::AssemblyWorkspaceWindow& window,const std::filesystem::path& directory) {
    using namespace zima;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto run=[&](const char* command,commands::Json args=commands::Json::object()) {
        const auto result=window.execute_console_command(QString::fromStdString(commands::Json{
            {"command",command},{"arguments",std::move(args)}}.dump()));
        if(!result.ok)throw std::runtime_error(std::string(command)+": "+result.message);
        flush();return result.data;
    };
    window.resize(1280,900);window.show();flush();
    run("new",{{"type","assembly"},{"name","reference-tools"}});
    {
        const auto point=run("construction.create",{{"kind","point"},{"name","Retained Point"},
            {"values",{{"x",12},{"y",-7},{"z",3}}}}).at("construction").get<std::string>();
        // A Point Feature owns a native Sketch even though it does not display
        // that Sketch. Exercise the same mixed history as the large fixture.
        window.findChild<QAction*>("featureShortcut0Action")->trigger();flush();
        auto* point_feature=dynamic_cast<app::PrimitivePropertiesDialog*>(
            window.findChild<QWidget*>("featurePropertiesDialog"));
        check(point_feature&&point_feature->isVisible(),"Point Feature context did not open");
        const auto feature=point_feature->pending_value().id;
        point_feature->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
        const auto feature_before=run("feature.get",{{"container",feature}});
        window.finish_parameter_dimensions();flush();
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());
        check(view,"Existing Point View is missing");
        const auto initial=run("construction.get",{{"construction",point}});
        const auto documents=run("documents");const auto camera=view->camera_state();
        const auto calculations=kernel::body_calculation_count.load();
        const auto edit=[&] {
            auto* tree=window.findChild<QTreeWidget*>("documentTree");QTreeWidgetItem* row=nullptr;
            for(QTreeWidgetItemIterator it(tree);*it;++it)
                if((*it)->data(0,Qt::UserRole).toString().toStdString()==point){row=*it;break;}
            check(row,"Existing Point Tree row is missing");window.show_tree_item_properties(row);flush();
            for(auto* candidate:window.findChildren<QDialog*>())
                if(candidate->isVisible())if(auto* dialog=dynamic_cast<app::ConstructionPropertiesDialog*>(candidate))return dialog;
            throw std::runtime_error("Existing Point Properties did not open");
        };
        for(int repeat=0;repeat<2;++repeat)for(const auto finish:{QDialogButtonBox::Cancel,QDialogButtonBox::Ok}) {
            const auto publication=view->base_mesh_revision();
            auto* dialog=edit();
            check(view->base_mesh_revision()==publication,"Unchanged Point opening republished its input");
            check(dialog->findChild<QDoubleSpinBox*>("constructionX")->value()==12,
                "Existing Point Properties changed its coordinate");
            dialog->findChild<QDialogButtonBox*>()->button(finish)->click();flush();
            check(view->base_mesh_revision()==publication,"Unchanged Point close republished its input");
            check(run("documents")==documents&&run("construction.get",{{"construction",point}})==initial&&
                run("feature.get",{{"container",feature}})==feature_before&&
                view->camera_state()==camera,"Unchanged Point cycle changed document, identity or camera");
        }
        for(const auto finish:{QDialogButtonBox::Cancel,QDialogButtonBox::Ok}) {
            auto* dialog=edit();const auto publication=view->base_mesh_revision();
            auto* x=dialog->findChild<QDoubleSpinBox*>("constructionX");
            check(x&&x->isEnabled(),"Existing Point coordinate is not editable");
            x->setValue(17);flush();
            check(view->base_mesh_revision()>publication,"Changed Point retained the original base preview");
            const auto origin=dialog->pending_value().container_origin.id;
            const auto marker=std::ranges::find_if(view->mesh().points,[&](const auto& value) {
                return value.reference.owner_id==origin&&value.reference.semantic_key=="point";
            });
            check(marker!=view->mesh().points.end()&&marker->position==kernel::Vec3{17,-7,3},
                "Changed Point preview did not display its exact coordinates");
            check(run("construction.get",{{"construction",point}})==initial,"Point preview changed the document before OK");
            dialog->findChild<QDialogButtonBox*>()->button(finish)->click();flush();
            const auto expected=finish==QDialogButtonBox::Ok?17.:12.;
            check(run("construction.get",{{"construction",point}}).at("origin_mm")[0]==expected,
                "Point OK/Cancel did not restore or commit the exact coordinate");
        }
        run("undo");check(run("construction.get",{{"construction",point}}).at("origin_mm")[0]==12.,"Point Undo lost its coordinate");
        run("redo");run("save");
        const auto saved=assembly::AssemblyDocument::load(directory/"reference-tools.asmz",{},false);
        check(saved.find_construction(point)&&saved.find_construction(point)->origin.x==17.,"Native Assembly lost the edited Point");
        check(kernel::body_calculation_count.load()==calculations,"Point Properties calculated material");
        std::cout<<"Existing Assembly Point: four retained open/close cycles, changed preview, Cancel/OK, Undo/Redo and native coordinates passed\n";
    }
    for(const auto* name:{"extrusionAction","featureShortcut4Action"}) {
        auto* action=window.findChild<QAction*>(name);
        check(action&&action->isEnabled(),"Missing Assembly extrusion");
        action->trigger();flush();
        auto* dialog=dynamic_cast<app::PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));
        check(dialog,"Assembly extrusion dialog did not open");
        dialog->reject();flush();
    }
    for(const auto* name:{"revolutionAction","featureShortcut5Action"}) {
        auto* action=window.findChild<QAction*>(name);check(action&&!action->isEnabled(),"Assembly material action remains enabled");
        for(auto* button:window.findChildren<QToolButton*>())
            check(button->defaultAction()!=action||!button->isVisible(),"Assembly material shortcut remains visible");
    }
    for(const auto* name:{"featurePrototypeAction","curve3DAction","mirrorAction","patternAction"}) {
        auto* action=window.findChild<QAction*>(name);check(action&&action->isEnabled(),"Assembly reference command was removed");
    }
    const auto count=kernel::body_calculation_count.load();
    for(int i=0;i<4;++i) {
        auto* action=window.findChild<QAction*>(QStringLiteral("featureShortcut%1Action").arg(i));
        check(action&&action->isEnabled(),"Assembly datum shortcut is disabled");action->trigger();flush();
        auto* dialog=dynamic_cast<app::PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));
        check(dialog&&dialog->isVisible(),"Assembly reference properties did not open");
        auto* type=dialog->findChild<QComboBox*>("featureType");
        check(type&&type->currentIndex()==i&&type->model()->flags(type->model()->index(i,0)).testFlag(Qt::ItemIsEnabled),
            "Assembly reference shortcut selected the wrong type");
        check(!type->model()->flags(type->model()->index(4,0)).testFlag(Qt::ItemIsEnabled),
            "Assembly reference properties offer material conversion");
        if(i<3) {
            auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());
            check(view,"Assembly reference View is missing");
            const auto publication=view->base_mesh_revision();
            const auto owner=dialog->pending_value().container_origin.id;
            auto* placement=dialog->findChild<QTableWidget*>("primitiveReferenceTable");
            check(placement,"Assembly reference placement table is missing");
            for(int row=2;row>=0;--row) {
                const auto pending=dialog->pending_value().placement.references;
                if(static_cast<std::size_t>(row)>=pending.size()||pending[row].owner_id.empty())continue;
                auto* cell=placement->cellWidget(row,0);
                auto* clear=cell?cell->findChild<QPushButton*>():nullptr;
                check(clear&&clear->isEnabled(),"Assembly reference clear control is missing");
                clear->click();flush();
            }
            const std::array fields{"containerPlacementX","containerPlacementY","containerPlacementZ",
                "containerRotationX","containerRotationY","containerRotationZ"};
            const auto translation=dialog->findChildren<QDoubleSpinBox*>("primitiveTranslation");
            check(translation.size()==3,"Assembly reference translation fields are missing");
            const std::array inputs{translation[0],translation[1],translation[2],
                dialog->findChild<QDoubleSpinBox*>(fields[3]),dialog->findChild<QDoubleSpinBox*>(fields[4]),
                dialog->findChild<QDoubleSpinBox*>(fields[5])};
            const std::array values{12.,-7.,3.,17.,33.,-21.};
            for(std::size_t n=0;n<fields.size();++n) {
                auto* field=inputs[n];
                if(!field||!field->isEnabled())throw std::runtime_error(
                    std::string("Assembly reference numeric field is unavailable: ")+fields[n]+" kind="+std::to_string(i));
                field->setValue(values[n]);flush();
            }
            check(view->base_mesh_revision()==publication,"New reference Feature republished unchanged material");
            const auto frame=[&] {
                std::map<std::string,std::pair<kernel::Vec3,kernel::Vec3>> result;
                for(const auto* mesh:{&view->mesh(),&view->transient_context_mesh()})
                    for(const auto& axis:mesh->axes)if(axis.reference.owner_id==owner)
                        result[axis.reference.semantic_key]={axis.point,axis.direction};
                return result;
            };
            const auto expected=frame();
            check(expected.size()>=3,"Reference preview has no complete Origin frame");
            // A real base publication invalidates command retention and sends
            // the next updates through complete reference preparation/resolution.
            view->set_mesh(view->mesh(),false);
            auto* x=inputs[0];
            x->setValue(values[0]+1.);flush();x->setValue(values[0]);flush();
            const auto actual=frame();
            check(actual.size()==expected.size(),"Full reference preview lost Origin axes");
            for(const auto& [key,axis]:expected) {
                const auto found=actual.find(key);check(found!=actual.end(),"Reference preview changed axis identity");
                for(const auto& pair:{std::pair{axis.first,found->second.first},std::pair{axis.second,found->second.second}})
                    check(std::hypot(pair.first.x-pair.second.x,pair.first.y-pair.second.y,pair.first.z-pair.second.z)<1e-9,
                        "Prepared reference preview frame differs from full resolution");
            }
            const auto pending=dialog->pending_value();
            dialog->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            const auto file=directory/"reference-tools.asmz";
            const auto saved=[&] {
                run("save");
                return assembly::AssemblyDocument::load(file,{},false);
            };
            auto native=saved();
            const auto* created=native.find_cut(pending.id);
            check(created&&created->definition.feature.type==pending.feature.type,
                "Assembly datum confirmation lost its feature identity/type");
            const auto saved_placement=created->definition.placement;
            const std::array stored{saved_placement.x,saved_placement.y,saved_placement.z,
                saved_placement.rotation_x,saved_placement.rotation_y,saved_placement.rotation_z};
            for(std::size_t n=0;n<values.size();++n)
                check(std::abs(stored[n]-values[n])<1e-9,"Assembly datum confirmation changed the authored frame");
            const auto definition=created->definition;
            run("undo");check(!saved().find_cut(pending.id),"Assembly datum Undo retained the feature");
            run("redo");check(saved().find_cut(pending.id)->definition==definition,"Assembly datum Redo changed its definition");
            const auto before=run("documents");
            for(const auto finish:{QDialogButtonBox::Cancel,QDialogButtonBox::Ok}) {
                auto* tree=window.findChild<QTreeWidget*>("documentTree");
                QTreeWidgetItem* row=nullptr;
                for(QTreeWidgetItemIterator it(tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole).toString().toStdString()==pending.id){row=*it;break;}
                check(row,"Assembly datum is missing from Tree");window.show_tree_item_properties(row);flush();
                auto* editor=dynamic_cast<app::PrimitivePropertiesDialog*>(window.findChild<QWidget*>("featurePropertiesDialog"));
                check(editor&&editor->isVisible(),"Assembly datum Properties did not reopen");
                if(finish==QDialogButtonBox::Cancel) {
                    const auto edit_fields=editor->findChildren<QDoubleSpinBox*>("primitiveTranslation");
                    check(edit_fields.size()==3&&edit_fields[0]->isEnabled(),"Datum Properties translation is unavailable");
                    edit_fields[0]->setValue(values[0]+5.);flush();
                }
                editor->buttons()->button(finish)->click();flush();
                check(run("documents")==before,"Datum Cancel or unchanged OK modified its document");
            }
            check(saved().find_cut(pending.id)->definition==definition,"Datum Properties changed the saved definition");
            continue;
        }
        dialog->buttons()->button(QDialogButtonBox::Cancel)->click();flush();
    }
    check(kernel::body_calculation_count.load()==count,"Reference command creation/editing calculated material");
    run("new",{{"type","part"},{"name","reference-tools-part"}});
    for(const auto* name:{"extrusionAction","revolutionAction","featureShortcut4Action","featureShortcut5Action"}) {
        auto* action=window.findChild<QAction*>(name);check(action&&action->isEnabled(),"Assembly restriction leaked into Part modeling");
    }
    const auto source=qEnvironmentVariable("ZIMA_VERIFY_FEM_REORDER_SOURCE");
    if(!source.isEmpty()) {
        const auto path=directory/"fem-reorder.prtz";
        std::filesystem::copy_file(std::filesystem::u8path(source.toStdString()),path);
        std::vector<kernel::BodyResult> initial_cache;
        const auto original=document::PartDocument::load(path,&initial_cache);
        const auto fem=std::ranges::find_if(original.body_history.bodies(),[](const auto& b){return b.fem.has_value();})->scope.id;
        const auto mirror=std::ranges::find_if(original.body_history.bodies(),[](const auto& b){return b.derived_copy.has_value();})->scope.id;
        check(window.open_document_path(QString::fromStdString(path.string())),"Cannot open private reorder fixture");flush();
        auto* tree=window.findChild<QTreeWidget*>("documentTree");
        const auto row=[&](const std::string& id)->QTreeWidgetItem* {
            for(QTreeWidgetItemIterator it(tree);*it;++it)
                if((*it)->data(0,Qt::UserRole).toString().toStdString()==id&&(*it)->data(0,Qt::UserRole+3)=="part-body")return *it;
            return nullptr;
        };
        check(row(mirror)&&row(fem),"Body reorder fixture has no Tree rows");tree->expandAll();tree->scrollToItem(row(mirror));flush();
        const auto start=tree->visualItemRect(row(mirror)).center();
        const auto target=QPoint(start.x(),tree->visualItemRect(row(fem)).top()+2);
        const auto mouse=[&](QEvent::Type type,QPoint position,Qt::MouseButton button,Qt::MouseButtons buttons) {
            QMouseEvent event(type,QPointF(position),QPointF(tree->viewport()->mapToGlobal(position)),button,buttons,Qt::NoModifier);
            QApplication::sendEvent(tree->viewport(),&event);flush();
        };
        const auto before=kernel::body_calculation_count.load();QElapsedTimer timer;timer.start();
        mouse(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
        mouse(QEvent::MouseMove,target,Qt::NoButton,Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease,target,Qt::LeftButton,Qt::NoButton);
        check(kernel::body_calculation_count.load()==before,"Tree drag recalculated unchanged material");
        const auto elapsed=timer.elapsed();run("save");
        const auto saved=document::PartDocument::load(path);
        const auto& order=saved.body_history.order();
        check(std::ranges::find(order,mirror)<std::ranges::find(order,fem),"Mouse drag did not move Mirror before FEM");
        run("undo");run("redo");
        check(kernel::body_calculation_count.load()==before,"Reorder Save/Undo/Redo recalculated material");
        std::cout<<"Real copied model Tree mouse drag: "<<elapsed<<" ms, zero CAD calculations, native order and Undo/Redo passed\n";
    }
    std::cout<<"Assembly reference tools retained; subtractive Extrusion enabled, Revolution and datum conversion unavailable; Part tools restored\n";
    return 0;
}
