// Runs inside verify_render_body, using its actual mouse/event helpers.
{
    const auto folder=directory/"assembly-render";std::filesystem::create_directories(folder);
    auto material=document::PartDocument::create_default();material.name="Render source";
    auto feature=test::rectangular_feature(material,{20,12,8});material.history={feature};
    document::BodyHistoryGraph graph;const auto body=graph.create_body("Stock");
    graph.insert({document::PartHistoryKind::Feature,feature.id});material.set_body_history(graph);
    kernel::OcctKernel kernel;auto calculated=kernel.evaluate_history(material.kernel_operations());
    const auto material_file=folder/"source.prtz";material.save(material_file,calculated);
    auto child=assembly::AssemblyDocument::create_default();child.name="Render pair";
    auto left=assembly::AssemblyDocument::create_part_occurrence("Red",material.document_id,material_file,calculated.back());
    left.placement.x=-18;left.appearance_override=kernel::Appearance{};left.appearance_override->body.color="#F03020";
    left.appearance_override->body.texture.emplace();
    left.appearance_override->body.texture->image=document::make_surface_image(2,2,{230,25,15,20,220,40,25,30,225,230,230,230});
    left.appearance_override->body.texture->size_mm={7,11};
    auto right=left;right.occurrence_id=kernel::make_stable_id();right.name="Blue";right.placement.x=18;
    right.placement.rotation_z=35;right.appearance_override->body.color="#2050F0";
    child.components={left,right};const auto child_file=folder/"pair.asmz";child.save(child_file);
    for(bool nested:{false,true}) {
        auto assembly_doc=child;auto file=child_file;
        if(nested) {
            assembly_doc=assembly::AssemblyDocument::create_default();assembly_doc.name="Nested render";
            auto first=assembly::AssemblyDocument::create_assembly_occurrence("Pair A",child.document_id,child_file,child);
            first.placement.x=-45;first.placement.rotation_z=25;
            auto second=first;second.occurrence_id=kernel::make_stable_id();second.name="Pair B";second.placement.x=45;second.placement.rotation_y=40;
            assembly_doc.components={first,second};file=folder/"nested.asmz";assembly_doc.save(file);
        }
        check(window.open_document_path(QString::fromStdWString(file.wstring())),"Assembly Render fixture did not open");flush();
        const auto id=assembly_doc.document_id;
        auto* assembly_state=window.workspace_.open_assembly(id);check(assembly_state,"Assembly Render owner missing");
        const auto before=assembly_state->session.revision(),calculations=kernel::body_calculation_count.load();
        auto* action=window.findChild<QAction*>("createRenderAction");check(action&&action->isEnabled(),"Assembly Create Render is unavailable");
        check(render_group()&&model_tree_groups(tree)->indexOfChild(render_group())==0,"Assembly Render group is missing");
        view->set_standard_view(viewer::StandardView::Isometric);view->fit_all();flush();
        window.render_mode_button_->click();flush();
        check(window.render_mode_button_->isChecked()&&!window.active_render_body()&&action->isEnabled()&&
            assembly_state->session.revision()==before,"Empty Render mode created a scene or hid Create");
        action->trigger();flush();check(settings(),"Assembly Render did not reuse the properties dialog");
        settings()->reject();flush();check(assembly_state->session.revision()==before,"Assembly Render Cancel changed the document");
        window.assembly_mode_button_->click();flush();
        create_from_group("assembly-fem-group","createFemFromGroupAction");
        window.properties_dialog_->reject();flush();
        check(window.assembly_mode_button_->isChecked()&&assembly_state->session.revision()==before,"Assembly FEM Cancel left the creation mode active");
        create_from_group("document-renders","createRenderFromGroupAction");
        settings()->reject();flush();
        check(window.assembly_mode_button_->isChecked()&&assembly_state->session.revision()==before,"Assembly Render Cancel left the creation mode active");
        create_from_group("document-renders","createRenderFromGroupAction");
        const auto render=settings()->pending.scope.id;
        settings()->findChild<QSpinBox*>("renderWidth")->setValue(64);
        settings()->findChild<QSpinBox*>("renderHeight")->setValue(48);
        settings()->findChild<QSpinBox*>("renderSamples")->setValue(1);
        auto* mode=settings()->findChild<QComboBox*>("renderSourceMode");mode->setCurrentIndex(1);settings()->arm(0);flush();
        const auto component=assembly_doc.components.front().occurrence_id;
        tree_click(component);check(settings()->pending.render->source_ids==std::vector{component},"Assembly Render Tree source selection failed");
        auto* source_table=settings()->findChild<QTableWidget*>("renderBodySources");
        auto* eye=source_table->cellWidget(0,3)->findChild<QAbstractButton*>();check(eye,"Assembly source inspection eye is missing");eye->click();flush();
        check(settings()->inspected_sources().contains(component)&&!settings()->active_input()&&!view->transient_edges().empty(),"Assembly inspection changed input or omitted its wire");
        const auto top=source_table->mapTo(window.centralWidget(),QPoint{}).y();
        settings()->resize(settings()->width()+60,settings()->height()+60);flush();
        check(source_table->mapTo(window.centralWidget(),QPoint{}).y()==top,"Assembly Render resizing displaced upper fields");
        // Clear retains an editable input row; selecting another source is private.
        auto* table=settings()->findChild<QTableWidget*>("renderBodySources");
        auto* indicator=table->cellWidget(0,1);check(indicator,"Assembly Render clear indicator missing");
        if(auto* button=qobject_cast<QAbstractButton*>(indicator))button->click();
        else if(auto* button=indicator->findChild<QAbstractButton*>())button->click();
        flush();check(settings()->pending.render->source_ids.empty(),"Assembly Render clear did not remove the selected source");
        check(view->transient_edges().empty()&&settings()->active_input(),"Clearing Assembly source retained inspection or failed to reactivate input");
        const auto component_path=assembly::InstancePath{}.child(component).encoded();
        bool picked=false;
        for(int y=16;y<view->height()-16&&!picked;y+=8)for(int x=16;x<view->width()-16&&!picked;x+=8) {
            const auto offered=view->selection_candidates_at({double(x),double(y)});
            if(!offered.empty()&&offered.front().kind==viewer::CandidateKind::Occurrence&&offered.front().instance_path.starts_with(component_path)) {
                click(view,{double(x),double(y)});picked=true;
            }
        }
        check(picked&&settings()->pending.render->source_ids==std::vector{component},"Assembly Render View selection failed");
        settings()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(!settings()&&window.render_mode_button_->isChecked()&&window.active_render_body()&&window.active_render_id()==render,"Assembly Render did not activate after OK");
        for(const auto& object:workspace::render_definition(window.workspace_,id,render)->objects)verify_marker_size(object);
        check(std::ranges::all_of(view->mesh().triangle_references,[&](const auto& face){return face.instance_path.starts_with(component_path);})&&
            view->mesh().triangles.size()==workspace::assembly_render_mesh(window.workspace_,id,*workspace::render_definition(window.workspace_,id,render)).triangles.size(),"Assembly Render View ignored selected sources");
        window.show_render_body_properties(render);flush();settings()->findChild<QComboBox*>("renderSourceMode")->setCurrentIndex(0);
        settings()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        const auto revision=assembly_state->session.revision();
        window.show_render_body_properties(render);flush();settings()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
        check(!settings()&&assembly_state->session.revision()==revision,"Unchanged Assembly Render OK created Undo");
        const auto camera=workspace::render_definition(window.workspace_,id,render)->active_camera_id;
        window.show_render_object_properties(document::RenderObjectKind::Camera,camera);flush();check(object(),"Assembly camera editor failed");
        object()->reject();flush();check(assembly_state->session.revision()==revision,"Assembly camera Cancel created Undo");
        tree_click(camera);check(view->mesh().dimensions.empty(),"Assembly camera single click exposed dimensions");
        click(tree->viewport(),tree->visualItemRect(row(camera)).center(),Qt::LeftButton,true);flush();
        check(!view->mesh().dimensions.empty()&&assembly_state->session.revision()==revision,"Assembly camera inspection changed the model or omitted dimensions");
        click(view,{20,20});
        for(const auto kind:{document::RenderObjectKind::Camera,document::RenderObjectKind::PointLight,document::RenderObjectKind::Sun,document::RenderObjectKind::SpotLight}) {
            window.show_render_object_properties(kind);flush();check(object()&&window.pending_primitive_reference_index_==0,"New Assembly scene object did not arm reference entry");
            verify_edit_origin(object()->pending_value());
            auto* origin=object()->findChild<QPushButton*>("containerDefaultOriginButton");check(origin&&origin->isEnabled(),"Assembly scene object has no default Origin");origin->click();flush();
            const auto created=object()->pending_value();verify_edit_origin(created);
            check(document::placement_references_use_whole_origin(created.placement.references),"Assembly scene whole-Origin input failed");
            object()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!object()&&window.active_render_object(created.id)&&window.active_render_object(created.id)->placement.reference_valid,"Assembly scene object did not persist its valid frame");
            const auto saved=*window.active_render_object(created.id);const auto stable=assembly_state->session.revision();
            window.show_render_object_properties(kind,created.id);flush();object()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(!object()&&assembly_state->session.revision()==stable,"Unchanged Assembly scene object created Undo");
            window.show_render_object_properties(kind,created.id);flush();object()->findChild<QLineEdit*>("renderObjectName")->setText("Discarded");object()->reject();flush();
            check(*window.active_render_object(created.id)==saved,"Assembly scene object Cancel changed its definition");
            window.remove_render_object(created.id);flush();check(!window.active_render_object(created.id),"Assembly scene object removal failed");
            window.undo_action_->trigger();flush();check(window.active_render_object(created.id),"Assembly scene object Undo failed");
            window.redo_action_->trigger();flush();check(!window.active_render_object(created.id),"Assembly scene object Redo failed");
        }
        window.start_render();wait([&]{return !window.render_running();},30000);
        check(window.active_render_page_,"Assembly rendering did not open its gallery");
        // The worker can finish before the UI's publication timer. Wait for the
        // user-visible completion action, not merely the worker's done flag.
        wait([&]{return window.active_render_page_->findChild<QAction*>("renderKeepImage")->isEnabled();},5000);
        check(window.render_result_current()&&window.active_render_page_,"Assembly rendering failed or used stale input");
        window.retain_render_image();flush();
        check(workspace::render_definition(window.workspace_,id,render)->images.size()==1,"Assembly gallery image was not retained");
        check(window.render_inputs_current(),"Saving an Assembly image invalidated render geometry");
        {
            render::SceneInput expected;expected.definition=*workspace::render_definition(window.workspace_,id,render);
            kernel::BodyResult stock;stock.mesh=assembly_doc.build_drawing_scene();
            expected.sources.push_back({id,kernel::BodySnapshot(std::move(stock))});
            for(const auto& outer:assembly_doc.components)for(const auto& leaf:nested?child.components:std::vector{outer}) {
                const auto path=nested?assembly::InstancePath{}.child(outer.occurrence_id).child(leaf.occurrence_id).encoded():assembly::InstancePath{}.child(leaf.occurrence_id).encoded();
                auto appearance=*leaf.appearance_override;
                const auto undo=[](kernel::Vec3 p,const assembly::ComponentPlacement& placement) {
                    p.x-=placement.x;p.y-=placement.y;p.z-=placement.z;
                    const double a=-placement.rotation_z*std::acos(-1.)/180.,b=-placement.rotation_y*std::acos(-1.)/180.;
                    const kernel::Vec3 q{p.x*std::cos(a)-p.y*std::sin(a),p.x*std::sin(a)+p.y*std::cos(a),p.z};
                    return kernel::Vec3{q.x*std::cos(b)+q.z*std::sin(b),q.y,-q.x*std::sin(b)+q.z*std::cos(b)};
                };
                const auto local=[&](kernel::Vec3 p){return undo(nested?undo(p,outer.placement):p,leaf.placement);};
                const auto o=local({}),x=local({1,0,0}),y=local({0,1,0}),z=local({0,0,1});
                appearance.body=kernel::surface_style_in_frame(appearance.body,{x.x-o.x,y.x-o.x,z.x-o.x,o.x,x.y-o.y,y.y-o.y,z.y-o.y,o.y,x.z-o.z,y.z-o.z,z.z-o.z,o.z});
                expected.occurrence_appearances.emplace(path,std::move(appearance));
            }
            const auto pixels=render::Scene(expected).render({}, {},1);
            const QImage oracle(pixels.rgba.data(),int(pixels.width),int(pixels.height),QImage::Format_RGBA8888);
            const auto retained=QImage::fromData(QByteArray::fromBase64(QByteArray::fromStdString(workspace::render_definition(window.workspace_,id,render)->images.back().data->png_base64)),"PNG");
            check(retained.convertToFormat(QImage::Format_RGBA8888)==oracle,"Assembly render pixels lost occurrence colors, textures or transforms");
        }
        check(assembly_state->session.undo()&&workspace::render_definition(window.workspace_,id,render)->images.empty(),"Assembly gallery Undo failed in GUI");
        check(assembly_state->session.redo()&&workspace::render_definition(window.workspace_,id,render)->images.size()==1,"Assembly gallery Redo failed in GUI");
        auto changed_source=assembly_state->session.document();changed_source.components.front().appearance_override=kernel::Appearance{};
        changed_source.components.front().appearance_override->body.color="#00FF00";assembly_state->session.commit(changed_source);
        check(!window.render_inputs_current(),"Changing Assembly appearance left an old image current");
        check(assembly_state->session.undo()&&window.render_inputs_current(),"Undo did not restore Assembly render input identity");
        for(const auto* language:{"cs","en","de","fr","ru","pl","it","es","pt","zh","ja","ar","fa","he","tr","hi"}) {
            QTemporaryDir temporary;QSettings ini(temporary.filePath("config.ini"),QSettings::IniFormat);
            ini.setValue("Application/Language",language);ini.setValue("Paths/Localization",QDir::current().absoluteFilePath("config/localization"));ini.sync();
            const auto localized=ApplicationSettings::load(temporary.path());apply_application_translations(application,localized);window.refresh_tabs();flush();
            check(window.active_render_page_->findChild<QAction*>("renderKeepImage")->text()==localized.qt_translations.value("Save to Assembly"),"Assembly gallery was not translated");
            switch_model(id);window.show_render_body_properties(render);flush();
            check(settings()->windowTitle()==localized.qt_translations.value("Render properties")&&settings()->findChild<QComboBox*>("renderSourceMode")->itemText(0)==localized.qt_translations.value("Visible components"),"Assembly Render properties were not translated");
            check(settings()->grab().save(QString::fromStdWString((folder/((nested?std::string("nested-"):std::string("assembly-"))+language+".png")).wstring())),"Assembly localized screenshot failed");
            settings()->reject();flush();window.show_render_result();flush();
        }
        apply_application_translations(application,window.application_settings_);switch_model(id);
        const auto images=workspace::render_definition(window.workspace_,id,render)->images;
        window.save_active_document();flush();
        window.close_document(window.tabs_->currentIndex());flush();
        check(window.open_document_path(QString::fromStdWString(file.wstring())),"Assembly Render did not reopen");flush();
        check(workspace::render_definition(window.workspace_,id,render)->images==images,"Assembly native save/reopen lost its gallery");
        window.assembly_mode_button_->click();flush();window.assembly_render_ids_.erase(id);
        window.render_mode_button_->click();flush();
        check(window.active_render_body()&&window.active_render_id()==render,"Render mode failed to resume the saved scene");
        window.show_render_result();flush();
        check(window.active_render_page_&&window.active_render_page_->findChild<QListWidget*>("renderGalleryImages")->count()>=1,"Reopened Assembly gallery is missing");
        check(window.grab().save(QString::fromStdWString((folder/(nested?"nested-gallery.png":"assembly-gallery.png")).wstring())),"Assembly Render screenshot failed");
        switch_model(id);window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Assembly);flush();
        check(!window.active_render_body()&&window.findChild<QAction*>("createComponentAction")->isEnabled(),"Leaving Assembly Render did not restore commands");
        check(kernel::body_calculation_count.load()==calculations,"Assembly Render lifecycle recalculated bodies");
        if(nested) {
            const auto prefix=assembly::InstancePath{}.child(assembly_doc.components.front().occurrence_id);
            check(window.activate_occurrence_for_test(prefix.encoded()),"Render nested owner activation failed");flush();
            check(window.workspace_.active_document_id()==child.document_id&&window.workspace_.displayed_document_id()==id,"Render activation replaced the top-level Assembly");
            const auto parent_before=window.workspace_.open_assembly(id)->session.document().serialized();
            const auto child_before=window.workspace_.open_assembly(child.document_id)->session.revision();
            const auto transform=[&](kernel::Vec3 p){return window.workspace_.occurrence_point_to_scene(id,prefix,p);};
            const kernel::Vec3 local_eye{50,-90,75};
            const auto eye=transform(local_eye),target=transform({}),up_point=transform({50,-90,76});
            view->set_camera_frame(eye,{target.x-eye.x,target.y-eye.y,target.z-eye.z},
                {up_point.x-eye.x,up_point.y-eye.y,up_point.z-eye.z},viewer::ProjectionMode::Perspective,80,40);flush();
            window.findChild<QAction*>("createRenderAction")->trigger();flush();check(settings(),"Nested Assembly Render properties did not open");
            const auto nested_render=settings()->pending.scope.id;
            const auto& camera=settings()->pending.render->objects.front().placement;
            check(std::hypot(camera.x-local_eye.x,camera.y-local_eye.y,camera.z-local_eye.z)<.02,"Nested Render camera was not converted to its owner's frame");
            settings()->findChild<QSpinBox*>("renderWidth")->setValue(64);
            settings()->findChild<QSpinBox*>("renderHeight")->setValue(48);
            settings()->findChild<QSpinBox*>("renderSamples")->setValue(1);
            settings()->findChild<QComboBox*>("renderSourceMode")->setCurrentIndex(1);settings()->arm(0);flush();
            const auto source_path=prefix.child(left.occurrence_id).encoded();bool picked_nested=false;
            for(int y=16;y<view->height()-16&&!picked_nested;y+=6)for(int x=16;x<view->width()-16&&!picked_nested;x+=6) {
                const auto offered=view->selection_candidates_at({double(x),double(y)});
                if(!offered.empty()&&offered.front().kind==viewer::CandidateKind::Occurrence&&offered.front().instance_path==source_path) {
                    click(view,{double(x),double(y)});picked_nested=true;
                }
            }
            check(picked_nested&&settings()->pending.render->source_ids==std::vector{left.occurrence_id},"Nested Render selected outside its immediate owner");
            settings()->findChild<QTableWidget*>("renderBodySources")->cellWidget(0,3)->findChild<QAbstractButton*>()->click();flush();
            check(!view->transient_edges().empty()&&std::ranges::all_of(view->transient_edges(),[&](const auto& e){return e.reference.instance_path==source_path;}),"Nested Render inspection lost its full occurrence path");
            settings()->buttons()->button(QDialogButtonBox::Ok)->click();flush();
            check(window.workspace_.open_assembly(child.document_id)->session.revision()==child_before+1&&
                window.workspace_.open_assembly(id)->session.document().serialized()==parent_before,"Nested Render changed the parent Assembly");
            check(window.workspace_.active_occurrence_path()==prefix.encoded()&&window.active_render_id()==nested_render,"Nested Render lost active ownership after OK");
            // Collapsing the presentation group survives a normal scene refresh.
            const auto nested_group=[&]()->QTreeWidgetItem* {
                for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole+3)=="document-renders"&&
                    (*it)->data(0,Qt::UserRole+1).toString().toStdString()==prefix.encoded())return *it;
                return nullptr;
            };
            check(nested_group(),"Nested Render group disappeared");nested_group()->setExpanded(false);flush();window.refresh_scene();flush();
            check(nested_group()&&!nested_group()->isExpanded(),"Render refresh discarded the user's collapsed group");
            window.start_render();wait([&]{return !window.render_running();},30000);
            wait([&]{return window.active_render_page_&&window.active_render_page_->findChild<QAction*>("renderKeepImage")->isEnabled();},5000);
            check(window.workspace_.displayed_document_id()==id&&window.workspace_.active_document_id()==child.document_id&&
                window.workspace_.active_occurrence_path()==prefix.encoded(),"Nested Render gallery replaced the top-level context");
            window.retain_render_image();flush();switch_model(id);
            check(window.workspace_.active_document_id()==child.document_id&&window.workspace_.active_occurrence_path()==prefix.encoded(),"Returning from a gallery lost nested editing ownership");
            window.set_active_application(AssemblyWorkspaceWindow::ApplicationMode::Assembly);flush();
            check(window.findChild<QAction*>("createComponentAction")->isEnabled()&&kernel::body_calculation_count.load()==calculations,"Nested Render did not restore Assembly tools without calculation");
            window.deactivate_active_occurrence_for_test();flush();
        }
    }
    std::cout<<"Assembly Render GUI: repeated/nested components, shared reference entry, Cancel, unchanged OK, camera, rendering, gallery, seven languages and native reopen passed\n";
}
