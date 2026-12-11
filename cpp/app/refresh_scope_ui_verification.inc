int verify_refresh_scope(QApplication& application, zima::app::AssemblyWorkspaceWindow& window,
    const std::filesystem::path& directory) {
    using namespace zima;
    auto part=document::PartDocument::create_default();
    part.history.push_back(test::rectangular_default(part,{10,10,10}));
    kernel::OcctKernel kernel;
    const auto bodies=kernel.evaluate_history(part.kernel_operations());
    const auto part_path=directory/"refresh-scope.prtz";
    part.save(part_path,bodies);
    const kernel::BodySnapshot source=bodies.back();
    auto assembly=assembly::AssemblyDocument::create_default();
    for(int i=0;i<256;++i) {
        auto item=assembly::AssemblyDocument::create_part_occurrence("Part",part.document_id,part_path,source);
        item.placement.x=(i%32)*15.;item.placement.y=(i/32)*15.;
        assembly.components.push_back(std::move(item));
    }
    auto second_part=document::PartDocument::create_default();
    second_part.history.push_back(test::rectangular_default(second_part,{10,10,7}));
    const auto second_bodies=kernel.evaluate_history(second_part.kernel_operations());
    const auto second_path=directory/"refresh-scope-second.prtz";
    second_part.save(second_path,second_bodies);
    auto second=assembly::AssemblyDocument::create_part_occurrence("Second Part",second_part.document_id,second_path,second_bodies.back());
    second.placement.x=500;second.placement.z=5;
    const auto second_occurrence=assembly::InstancePath{}.child(second.occurrence_id);
    second.placement_references.push_back({assembly::MateKind::PlaneCoincident,
        {assembly::MateReferenceKind::Face,second_occurrence,second_part.document_id+":origin","origin:plane:xy"},
        {assembly::MateReferenceKind::Face,assembly::InstancePath{}.child(assembly.components.front().occurrence_id),part.document_id+":origin","origin:plane:xy"},0});
    assembly.components.push_back(std::move(second));
    auto& first=assembly.components.front();
    first.placement.z=5;
    first.placement_references.push_back({assembly::MateKind::PlaneCoincident,
        {assembly::MateReferenceKind::Face,assembly::InstancePath{}.child(first.occurrence_id),part.document_id+":origin","origin:plane:xy"},
        {assembly::MateReferenceKind::Face,{},assembly.document_id+":origin","origin:plane:xy"},5});
    const auto path=directory/"refresh-scope.asmz";
    assembly.save(path);
    window.resize(1100,850);window.show();application.processEvents();
    if(!verify(window.open_document_path(QString::fromStdString(path.string())),"Cannot open refresh-scope Assembly"))return 1;
    auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));
    auto* tree=window.findChild<QTreeWidget*>("documentTree");
    auto* filter=window.findChild<QComboBox*>("selectionFilterCombo");
    auto* selection=window.findChild<QAction*>("viewSelectionAction");
    if(!verify(view&&tree&&filter&&selection,"Refresh-scope controls missing"))return 1;
    if(!verify(view->mesh().triangles.size()>=256*12*3,"Refresh fixture lost source geometry"))return 1;
    auto camera=view->camera_state();camera[4]*=1.2F;camera[5]=17;camera[6]=-23;
    view->set_camera_state(camera);
    int resets=0;
    QObject observer;
    QObject::connect(tree->model(),&QAbstractItemModel::modelReset,&observer,[&]{++resets;});
    const auto measure=[&](const char* name,const auto& action,bool lightweight=true) {
        const auto revision=view->base_mesh_revision();const auto before=resets;
        const auto calculations=kernel::body_calculation_count.load();
        const auto camera_before=view->camera_state();
        const QPersistentModelIndex root(tree->model()->index(0,0));
        const auto scroll=tree->verticalScrollBar()->value();
        const auto start=std::chrono::steady_clock::now();
        action();
        application.processEvents();
        const double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        std::cout<<"REFRESH_SCOPE "<<name<<" ms="<<elapsed<<" mesh="<<view->base_mesh_revision()-revision<<" tree="<<resets-before<<'\n'<<std::flush;
        if(lightweight && (view->base_mesh_revision()!=revision || resets!=before || !root.isValid() ||
            kernel::body_calculation_count.load()!=calculations ||
            view->camera_state()!=camera_before || tree->verticalScrollBar()->value()!=scroll))
            throw std::runtime_error(std::string("Presentation action rebuilt geometry/Tree or changed camera/scroll: ")+name);
        application.processEvents();
    };
    const auto item=[&] {
        for(QTreeWidgetItemIterator i(tree);*i;++i)
            if((*i)->data(0,Qt::UserRole+3)=="part-occurrence")return *i;
        return static_cast<QTreeWidgetItem*>(nullptr);
    };
    measure("tree-selection",[&]{tree->setCurrentItem(item());},false);
    const auto color_preview=[&](const char* label) {
        tree->setCurrentItem(item());
        auto* action=window.findChild<QAction*>("customBodyColorAction");
        if(!action||!action->isEnabled())throw std::runtime_error("Appearance action unavailable");
        action->trigger();application.processEvents();
        auto* dialog=window.findChild<QDialog*>("bodyColorPropertiesDialog");
        auto* color=dialog?dialog->findChild<QLineEdit*>("appearanceColor"):nullptr;
        if(!color)throw std::runtime_error("Appearance editor unavailable");
        const auto initial=color->text();
        const auto original=view->grabFramebuffer();
        const auto set=[&](const QString& value) {
            color->setText(value);
            QMetaObject::invokeMethod(color,"textEdited",Qt::DirectConnection,Q_ARG(QString,value));
        };
        for(int i=0;i<6;++i)measure((std::string(label)+"-"+std::to_string(i)).c_str(),[&]{set(i%2?"#2277CC":"#CC4422");});
        const auto colored=view->grabFramebuffer();
        if(!verify(colored!=original,"Appearance preview did not change the rendered frame"))throw std::runtime_error("No color preview");
        set(initial);application.processEvents();
        const auto restored=view->grabFramebuffer();
        if(!verify(restored==original,"Restoring appearance changed geometry or unrelated pixels"))throw std::runtime_error("Appearance restoration mismatch");
        const auto capture=qEnvironmentVariable("ZIMA_VERIFY_APPEARANCE_CAPTURE");
        if(!capture.isEmpty()) {original.save(capture+"-"+label+"-original.png");colored.save(capture+"-"+label+"-colored.png");}
        measure((std::string(label)+"-cancel").c_str(),[&] {
            dialog->reject();application.sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();
        });
    };
    color_preview("appearance-preview");

    for(int i=1;i<7;++i)measure(("filter-"+std::to_string(i)).c_str(),[&]{filter->setCurrentIndex(i);});
    measure("filter-all",[&]{filter->setCurrentIndex(0);});
    const auto selection_contract=view->selection_contract();
    measure("selection-off",[&]{selection->trigger();});
    if(!verify(view->selection_contract().empty(),"Selection off retained candidates"))return 1;
    measure("selection-on",[&]{selection->trigger();});
    if(!verify(view->selection_contract()==selection_contract,"Selection on lost its candidate contract"))return 1;
    const auto occurrence_path=assembly::InstancePath{}.child(assembly.components.front().occurrence_id).encoded();
    view->confirm_occurrence(occurrence_path);
    const QPointF point{view->width()/2.,view->height()/2.};
    QMouseEvent event(QEvent::MouseButtonDblClick,point,QPointF(view->mapToGlobal(point.toPoint())),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
    measure("show-assembly-dimensions",[&]{QApplication::sendEvent(view,&event);});
    const std::string key="placement-reference:"+first.occurrence_id+":0";
    const auto dimension=std::ranges::find_if(view->mesh().dimensions,[&](const auto& d){return d.reference.semantic_key==key;});
    if(!verify(dimension!=view->mesh().dimensions.end(),"Assembly dimension is missing"))return 1;
    const viewer::ViewerCandidate annotation{viewer::CandidateKind::Dimension,0,
        static_cast<std::size_t>(dimension-view->mesh().dimensions.begin()),assembly.document_id,key,{}};
    const auto label=view->candidate_dimension_label_position(annotation);
    const auto dimension_offered=[&] {
        if(!label)return false;
        return std::ranges::any_of(view->selection_candidates_at(*label),[&](const auto& c){return c.kind==viewer::CandidateKind::Dimension&&c.semantic_key==key;});
    };
    if(!verify(dimension_offered(),"Shown Assembly dimension is not selectable"))return 1;
    measure("finish-assembly-dimensions",[&]{if(!window.finish_parameter_dimensions())throw std::runtime_error("No Assembly dimensions to finish");});
    if(!verify(!dimension_offered(),"Finished Assembly dimension remains selectable"))return 1;
    if(!verify(!view->confirmed_candidate()&&tree->selectedItems().empty(),"Finishing dimensions left a stale selection"))return 1;
    if(!verify(window.activate_occurrence_for_test(occurrence_path),"Cannot activate Part occurrence"))return 1;
    for(int i=1;i<7;++i)measure(("active-part-filter-"+std::to_string(i)).c_str(),[&]{filter->setCurrentIndex(i);});
    measure("active-part-filter-all",[&]{filter->setCurrentIndex(0);});
    const auto predicate=view->candidate_filter();
    viewer::ViewerCandidate own{viewer::CandidateKind::Container,0,0,part.history.front().id,{},occurrence_path};
    auto other=own;other.instance_path=assembly::InstancePath{}.child(assembly.components[1].occurrence_id).encoded();
    if(!verify(predicate&&predicate(own)&&!predicate(other),"Filter changes lost the exact active occurrence restriction"))return 1;
    measure("active-part-selection-off",[&]{selection->trigger();});
    measure("active-part-selection-on",[&]{selection->trigger();});
    const auto restored_predicate=view->candidate_filter();
    if(!verify(restored_predicate&&restored_predicate(own)&&!restored_predicate(other),
        "Selection toggle lost the exact active occurrence restriction"))return 1;
    const auto source_height=[&] {
        const auto& mesh=view->mesh();double high=-1e100;
        for(std::size_t i=0;i<mesh.triangle_references.size();++i)
            if(mesh.triangle_references[i].instance_path==other.instance_path)
                for(int j=0;j<3;++j)high=std::max(high,mesh.vertices[mesh.triangles[i*3+j]].z);
        return high;
    };
    const commands::Json resize{{"command","feature.set"},{"arguments",{
        {"container",part.history.front().id},{"parameters",test::feature_profile_parameters(15,true)}}}};
    measure("selection-off-before-source-edit",[&]{selection->trigger();});
    if(!verify(window.execute_console_command(QString::fromStdString(resize.dump())).ok&&std::abs(source_height()-15)<1e-7,
        "Source edit was not immediately displayed in repeated occurrences"))return 1;
    if(!verify(view->selection_contract().empty(),"Source publication re-enabled suspended selection"))return 1;
    measure("selection-on-after-source-edit",[&]{selection->trigger();});
    const auto edited_predicate=view->candidate_filter();
    if(!verify(edited_predicate&&edited_predicate(own)&&!edited_predicate(other),
        "Resuming selection after a source edit lost its active occurrence restriction"))return 1;
    window.deactivate_active_occurrence_for_test();
    const auto visible=[&] {return std::ranges::any_of(view->mesh().triangle_references,[&](const auto& ref){return ref.instance_path==occurrence_path;});};
    for(int i=0;i<6;++i) {
        const bool shown=i%2!=0;
        const commands::Json toggle{{"command","component.set"},{"arguments",{{"instance_path",occurrence_path},{"visible",shown}}}};
        measure(("visibility-"+std::to_string(i)).c_str(),[&] {
            if(!window.execute_console_command(QString::fromStdString(toggle.dump())).ok)
                throw std::runtime_error("Visibility command failed");
        },false);
        if(!verify(visible()==shown,"Visibility did not update occurrence geometry"))return 1;
        const auto capture=qEnvironmentVariable("ZIMA_VERIFY_VISIBILITY_CAPTURE");
        if(!capture.isEmpty())view->grabFramebuffer().save(capture+"-"+QString::number(i)+".png");
    }
    const commands::Json hide{{"command","component.set"},{"arguments",{{"instance_path",occurrence_path},{"visible",false}}}};
    if(!verify(window.execute_console_command(QString::fromStdString(hide.dump())).ok&&!visible(),"Hide did not rebuild scene"))return 1;
    window.findChild<QAction*>("undoAction")->trigger();application.processEvents();
    if(!verify(visible(),"Undo did not restore the occurrence"))return 1;
    window.findChild<QAction*>("redoAction")->trigger();application.processEvents();
    if(!verify(!visible(),"Redo did not hide the occurrence"))return 1;
    window.findChild<QAction*>("undoAction")->trigger();application.processEvents();
    window.findChild<QAction*>("regenerateDocumentAction")->trigger();application.processEvents();
    if(!verify(std::abs(source_height()-15)<1e-7,"Regenerate lost the unsaved source Part edit"))return 1;
    color_preview("appearance-after-source-edit");
    // A standalone source edit defers inactive Assembly display preparation.
    // Tab navigation retains the published Assembly until explicit Regenerate.
    if(!verify(window.open_component_source(occurrence_path),"Cannot open standalone source Part"))return 1;
    auto* tabs=window.findChild<QTabBar*>("documentTabs");
    if(!verify(tabs,"Document tabs unavailable"))return 1;
    const auto select_tab=[&](const std::string& id) {
        for(int i=0;i<tabs->count();++i)if(tabs->tabData(i).toString().toStdString()==id) {
            tabs->setCurrentIndex(i);application.processEvents();return;
        }
        throw std::runtime_error("Refresh-scope source tab missing");
    };
    const auto source_refreshes=view->property("sourceRefreshCount").toULongLong();
    const auto unchanged_source=window.execute_console_command("documents").data;
    const auto dialog=[&]() -> QDialog* {
        for(auto* candidate:window.findChildren<QDialog*>())
            if(candidate->isVisible()&&candidate->findChild<QDialogButtonBox*>())return candidate;
        return nullptr;
    };
    const auto flush=[&] {
        application.processEvents();application.sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();
    };
    const auto isolated=[&](auto operation) {
        const auto calculations=kernel::body_calculation_count.load();
        operation();flush();
        if(view->property("sourceRefreshCount").toULongLong()!=source_refreshes||
                kernel::body_calculation_count.load()!=calculations)
            throw std::runtime_error("Standalone Part command refreshed inactive Assemblies or calculated material");
    };
    // A source Part must keep the same command cost whether its Assembly tab
    // is open or closed. Exercise creation, rollback and owned Sketcher entry.
    for(int repeat=0;repeat<2;++repeat) {
        isolated([&]{window.findChild<QAction*>("sketchAction")->trigger();});
        if(!verify(dialog(),"Standalone Sketch creation dialog missing"))return 1;
        isolated([&]{dialog()->reject();});
        for(const auto finish:{QDialogButtonBox::Cancel,QDialogButtonBox::Ok}) {
            QTreeWidgetItem* row=nullptr;
            for(QTreeWidgetItemIterator it(tree);*it;++it)
                if((*it)->data(0,Qt::UserRole).toString().toStdString()==part.history.front().id) {row=*it;break;}
            if(!verify(row,"Standalone Feature row missing"))return 1;
            isolated([&]{window.show_tree_item_properties(row);});
            auto* owner=dialog();
            if(!verify(owner,"Standalone Feature Properties missing"))return 1;
            if(repeat==1) {
                auto* edit=owner->findChild<QPushButton*>("featureSketchButton");
                if(!edit)edit=owner->findChild<QPushButton*>("primitiveOwnSketchButton");
                if(!verify(edit,"Standalone Feature Sketch button missing"))return 1;
                isolated([&]{edit->click();});
                const auto* draft=window.active_sketch_for_test();
                if(!verify(draft&&draft->owner_container_id==part.history.front().id,
                        "Standalone Sketcher entered a different owner"))return 1;
                isolated([&]{window.findChild<QAction*>("finishSketchAction")->trigger();});
                // Primitive Properties intentionally recreates its window on
                // owned Sketch return. Verify the definition, not the QWidget address.
                owner=dialog();
                auto* returned=dynamic_cast<app::PrimitivePropertiesDialog*>(owner);
                if(!verify(returned&&returned->pending_value().id==part.history.front().id,
                        "Standalone Sketcher lost its owning feature"))return 1;
            }
            isolated([&]{owner->findChild<QDialogButtonBox*>()->button(finish)->click();});
            if(!verify(!dialog()&&window.execute_console_command("documents").data==unchanged_source,
                    "Standalone Properties changed source definitions/revisions"))return 1;
        }
    }
    const commands::Json standalone_resize{{"command","feature.set"},{"arguments",{
        {"container",part.history.front().id},{"parameters",test::feature_profile_parameters(18,true)}}}};
    if(!verify(window.execute_console_command(QString::fromStdString(standalone_resize.dump())).ok,
        "Standalone source resize failed"))return 1;
    for(const auto& [command,height]:std::vector<std::pair<QString,double>>{{"",18},{"undo",15},{"redo",18}}) {
        if(!command.isEmpty()&&!verify(window.execute_console_command(command).ok,"Standalone source history step failed"))return 1;
        if(!verify(view->property("sourceRefreshCount").toULongLong()==source_refreshes,
            "Standalone Part rebuilt inactive Assembly sources"))return 1;
        double high=-1e100;for(const auto& vertex:view->mesh().vertices)high=std::max(high,vertex.z);
        if(!verify(std::abs(high-height)<1e-7,"Standalone source edit or Undo/Redo displayed stale geometry"))return 1;
    }
    select_tab(assembly.document_id);
    if(!verify(window.open_component_source(second_occurrence.encoded()),"Cannot open second related source Part"))return 1;
    const commands::Json second_resize{{"command","feature.set"},{"arguments",{
        {"container",second_part.history.front().id},{"parameters",test::feature_profile_parameters(5.5,true)}}}};
    if(!verify(window.execute_console_command(QString::fromStdString(second_resize.dump())).ok,
        "Second source resize failed"))return 1;
    const auto second_height=[&] {
        double low=1e100,high=-1e100;const auto& mesh=view->mesh();
        for(std::size_t i=0;i<mesh.triangle_references.size();++i)
            if(mesh.triangle_references[i].instance_path==second_occurrence.encoded())for(int j=0;j<3;++j) {
                const double z=mesh.vertices[mesh.triangles[i*3+j]].z;low=std::min(low,z);high=std::max(high,z);
            }
        return high-low;
    };
    const auto calculations=kernel::body_calculation_count.load();
    for(int repeat=0;repeat<3;++repeat) {
        select_tab(assembly.document_id);
        if(!verify(std::abs(source_height()-15)<1e-7&&std::abs(second_height()-7)<1e-7&&kernel::body_calculation_count.load()==calculations&&
                view->property("sourceRefreshCount").toULongLong()==source_refreshes,
            "Tab navigation propagated an intermediate Part edit or calculated material"))return 1;
        select_tab(part.document_id);
        double high=-1e100;for(const auto& vertex:view->mesh().vertices)high=std::max(high,vertex.z);
        if(!verify(std::abs(high-18)<1e-7,"Returning to Part lost its own calculated edit"))return 1;
    }
    select_tab(assembly.document_id);
    window.findChild<QAction*>("regenerateDocumentAction")->trigger();application.processEvents();
    std::cout<<"EXPLICIT_REGENERATE heights first="<<source_height()<<" second="<<second_height()<<'\n'<<std::flush;
    if(!verify(std::abs(source_height()-18)<1e-7&&std::abs(second_height()-11)<1e-7,
        "Explicit Regenerate did not consume both unsaved current Parts"))return 1;
    auto drawing=drawing::DrawingDocument::create_default();
    drawing.add_data_source({part.document_id,part_path,"Source Part"});
    drawing.sheets.front().views.push_back(drawing::DrawingDocument::create_view(part.document_id,part_path,source->mesh));
    const auto drawing_path=directory/"refresh-scope.drwz";drawing.save(drawing_path);
    if(!verify(window.open_document_path(QString::fromStdString(drawing_path.string())),"Cannot open retained Drawing fixture"))return 1;
    app::DrawingWindow* drawing_window=nullptr;
    for(auto* candidate:window.findChildren<QMainWindow*>())if(auto* found=dynamic_cast<app::DrawingWindow*>(candidate)){drawing_window=found;break;}
    if(!verify(drawing_window,"Drawing workspace unavailable"))return 1;
    const auto drawing_height=[&] {
        double low=1e100,high=-1e100;
        for(const auto& edge:drawing_window->document_for_test().sheets.front().views.front().projected_edges)
            for(const auto& point:edge.points){low=std::min(low,point.y);high=std::max(high,point.y);}
        return high-low;
    };
    const auto retained=drawing_window->document_for_test().sheets.front().views.front().projected_edges;
    drawing_window->fit_sheet();drawing_window->navigate_view({.1,.05},.2);flush();
    const auto drawing_camera=drawing_window->sheet_rectangle_for_test();
    const auto drawing_refreshes=view->property("sourceRefreshCount").toULongLong();
    const auto drawing_calculations=kernel::body_calculation_count.load();
    for(int repeat=0;repeat<3;++repeat) {
        select_tab(part.document_id);select_tab(assembly.document_id);select_tab(drawing.document_id);
        if(!verify(std::abs(drawing_height()-10)<1e-7&&drawing_window->document_for_test().sheets.front().views.front().projected_edges.shares_with(retained)&&
                drawing_window->sheet_rectangle_for_test()==drawing_camera&&
                view->property("sourceRefreshCount").toULongLong()==drawing_refreshes&&kernel::body_calculation_count.load()==drawing_calculations,
                "Drawing tab refreshed its source, projection or navigation state"))return 1;
    }
    drawing_window->findChild<QAction*>("regenerateDrawingViewAction")->trigger();flush();
    if(!verify(std::abs(drawing_height()-36)<1e-7,"Explicit Drawing Regenerate did not consume the unsaved Part"))return 1;
    if(!verify(window.execute_console_command("undo").ok&&std::abs(drawing_height()-10)<1e-7,
        "Drawing navigation reuse hid Undo"))return 1;
    if(!verify(window.execute_console_command("redo").ok&&std::abs(drawing_height()-36)<1e-7,
        "Drawing navigation reuse hid Redo"))return 1;
    std::cout<<"Refresh scope verification passed\n";
    return 0;
}
