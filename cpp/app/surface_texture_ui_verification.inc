int verify_surface_texture_scene(QApplication& application,zima::app::AssemblyWorkspaceWindow& window,
    const std::filesystem::path& directory) {
    using namespace zima;
    const auto check=[](bool pass,const char* message){if(!pass)throw std::runtime_error(message);};
    const auto flush=[&]{application.processEvents();application.sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
    const auto settle=[&]{QElapsedTimer timer;timer.start();while(timer.elapsed()<1000){flush();QThread::msleep(5);}};
    auto part=document::PartDocument::create_default();
    const auto body=part.body_history.create_body("Texture board");
    auto feature=test::rectangular_default(part,{40,25,5});
    part.insert_history_entry(document::PartHistoryKind::Feature,feature.id);
    part.history.push_back(std::move(feature));
    part.resolve_constructions();
    kernel::OcctKernel kernel;const auto bodies=kernel.evaluate_history(part.kernel_operations());
    kernel::SurfaceStyle style{"#FFFFFF",.8,0};style.texture.emplace();
    style.texture->image=document::make_surface_image(2,2,{230,30,30,30,230,30,30,30,230,230,230,230});
    style.texture->size_mm={40,25};part.appearance.bodies[body]=style;
    const auto part_file=directory/"texture-source.prtz";part.save(part_file,bodies);
    auto nested=assembly::AssemblyDocument::create_default();
    for(int i=0;i<2;++i) {
        auto item=assembly::AssemblyDocument::create_part_occurrence("Board",part.document_id,part_file,kernel::BodySnapshot(bodies.back()));
        item.placement.x=i*65.;item.placement.y=i*10.;item.placement.rotation_z=i*90.;
        nested.components.push_back(std::move(item));
    }
    const auto nested_file=directory/"texture-nested.asmz";nested.save(nested_file);
    auto root=assembly::AssemblyDocument::create_default();
    for(int i=0;i<2;++i) {
        auto item=assembly::AssemblyDocument::create_assembly_occurrence("Repeated nested",nested.document_id,nested_file,nested);
        item.placement.x=i*160.;item.placement.rotation_z=i*90.;root.components.push_back(std::move(item));
    }
    const auto root_file=directory/"texture-root.asmz";root.save(root_file);
    window.resize(1150,850);window.show();
    check(window.open_document_path(QString::fromStdString(root_file.string())),"Cannot open textured Assembly");
    auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));
    check(view,"Texture scene View missing");view->set_display_mode(viewer::DisplayMode::Shaded);
    view->set_standard_view(viewer::StandardView::Top);view->clear_selection();settle();
    const auto actual=view->grabFramebuffer();
    const auto revision=view->base_mesh_revision();
    auto calculations=kernel::body_calculation_count.load();
    const auto uploads=view->property("surfaceTextureUploadCount").toULongLong();
    check(uploads==1,"Repeated occurrences uploaded duplicate texture images");

    // Independent inverse transforms of the authored integer quarter turns.
    // Compare the actual application publication against known local mappings
    // on exactly the same mesh/camera/lighting, including repeated nested paths.
    std::map<std::string,kernel::SurfaceStyle> expected;
    for(int parent=0;parent<2;++parent)for(int child=0;child<2;++child) {
        const auto inverse=[&](kernel::Vec3 p) {
            p.x-=parent*160.;if(parent)p={p.y,-p.x,p.z};
            p.x-=child*65.;p.y-=child*10.;if(child)p={p.y,-p.x,p.z};return p;
        };
        const auto o=inverse({}),x=inverse({1,0,0}),y=inverse({0,1,0}),z=inverse({0,0,1});
        auto mapped=style;mapped.texture->frame={x.x-o.x,y.x-o.x,z.x-o.x,o.x,x.y-o.y,y.y-o.y,z.y-o.y,o.y,x.z-o.z,y.z-o.z,z.z-o.z,o.z};
        const auto path=assembly::InstancePath{}.child(root.components[parent].occurrence_id).child(nested.components[child].occurrence_id).encoded();
        expected[path]=std::move(mapped);
    }
    view->set_body_surface_styles({},expected);flush();
    check(view->grabFramebuffer()==actual,"Application texture mapping disagrees with independently placed repeated/nested Part frames");
    check(view->base_mesh_revision()==revision&&kernel::body_calculation_count.load()==calculations&&
        view->property("surfaceTextureUploadCount").toULongLong()==uploads,"Texture mapping validation rebuilt geometry/images");
    const auto evidence=qEnvironmentVariable("ZIMA_TEXTURE_EVIDENCE");
    if(!evidence.isEmpty()){QDir().mkpath(evidence);actual.save(evidence+"/nested-textures.png");}

    if(const auto context=qEnvironmentVariable("ZIMA_VERIFY_TEXTURE_CONTEXT_FILE");!context.isEmpty()) {
        // Retain the independently checked four texture instances, then exercise
        // their ordinary editor with a real large Assembly as passive context.
        const auto context_file=std::filesystem::u8path(context.toStdString());
        check(context_file.is_absolute(),"Texture performance context must be absolute");
        // The wrapper needs native references, not a second hydrated copy of
        // every source. The actual GUI open below owns the measured loading.
        const auto background=assembly::AssemblyDocument::load(context_file,{},false);
        auto large=assembly::AssemblyDocument::create_default();large.components=root.components;
        large.components.push_back(assembly::AssemblyDocument::create_assembly_occurrence(
            "Performance context",background.document_id,context_file,background));
        const auto large_file=directory/"texture-large-root.asmz";large.save(large_file);
        check(window.execute_console_command("close").ok,"Cannot close the texture mapping oracle");flush();
        root=std::move(large);QElapsedTimer timer;timer.start();
        check(window.open_document_path(QString::fromStdString(large_file.string())),"Cannot open large texture context");
        view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>("modelWorkspace"));
        check(view,"Large texture context View missing");settle();
        check(view->mesh().triangles.size()/3>1000000,"Texture context is not the representative large Assembly");
        std::cout<<"Large texture context open ms="<<timer.elapsed()<<" triangles="<<view->mesh().triangles.size()/3<<'\n';
        calculations=kernel::body_calculation_count.load();
    }

    const auto path=assembly::InstancePath{}.child(root.components[0].occurrence_id).child(nested.components[0].occurrence_id).encoded();
    check(window.activate_occurrence_for_test(path),"Cannot activate textured nested Part");settle();
    const auto query=[&]{const auto result=window.execute_console_command("appearance.get");check(result.ok,"Cannot query texture appearance");return result.data;};
    const auto original=query();
    auto* action=window.findChild<QAction*>("customBodyColorAction");check(action&&action->isEnabled(),"Colors action unavailable on active Part");
    const auto open=[&] {
        QElapsedTimer timer;timer.start();action->trigger();flush();
        auto* dialog=dynamic_cast<app::AppearanceDialog*>(window.findChild<QDialog*>("bodyColorPropertiesDialog"));
        check(dialog&&dialog->isVisible(),"Texture Appearance dialog unavailable");
        std::cout<<"Texture Appearance open ms="<<timer.elapsed()<<'\n';return dialog;
    };
    const auto before_geometry=view->base_mesh_revision();
    const auto before_uploads=view->property("gpuMeshUploadCount").toULongLong();
    QElapsedTimer action_timer;action_timer.start();
    const auto unchanged_mesh=[&](const char* phase) {
        std::cout<<"Texture "<<phase<<" ms="<<action_timer.elapsed()
            <<" mesh publications="<<view->base_mesh_revision()-before_geometry
            <<" GPU mesh uploads="<<view->property("gpuMeshUploadCount").toULongLong()-before_uploads<<std::endl;
        check(view->base_mesh_revision()==before_geometry&&
            view->property("gpuMeshUploadCount").toULongLong()==before_uploads,
            "Texture action rebuilt or uploaded the material mesh");
        action_timer.restart();
    };
    auto* dialog=open();dialog->findChild<QDoubleSpinBox*>("textureRotation")->setValue(37);flush();
    dialog->reject();flush();check(query()==original,"Texture Cancel changed the document");
    unchanged_mesh("open/change/Cancel");
    dialog=open();dialog->findChild<QDoubleSpinBox*>("textureWidth")->setValue(19);flush();
    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
    const auto changed=query();check(changed!=original,"Texture OK did not commit");
    unchanged_mesh("open/change/OK");
    dialog=open();dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();flush();
    check(query()==changed,"Unchanged texture OK created another revision");
    unchanged_mesh("open/unchanged OK");
    check(window.findChild<QAction*>("undoAction")->isEnabled(),"Appearance commit did not enable Undo without a scene rebuild");
    for(int repeat=0;repeat<3;++repeat) {
        window.findChild<QAction*>("undoAction")->trigger();flush();
        check(query().at("style")==original.at("style"),"Texture Undo did not restore the authored mapping");
        unchanged_mesh("Undo");
        window.findChild<QAction*>("redoAction")->trigger();flush();
        check(query().at("style")==changed.at("style"),"Texture Redo did not restore the edited mapping");
        unchanged_mesh("Redo");
    }
    const auto after_redo=query();
    for(const auto* theme:{"light","dark","light"}) {
        auto settings=app::ApplicationSettings::load(QString::fromStdString(directory.string()));
        settings.theme=theme;app::apply_application_appearance(application,settings);flush();
        dialog=open();dialog->resize(760,690);flush();
        auto* texture_width=dialog->findChild<QDoubleSpinBox*>("textureWidth");
        check(texture_width&&texture_width->isVisible()&&dialog->rect().contains(texture_width->mapTo(dialog,QPoint{0,0})),
            "Texture editor escaped the resized internal window");
        auto* buttons=dialog->findChild<QDialogButtonBox*>();
        check(buttons&&buttons->isVisible()&&dialog->rect().contains(buttons->mapTo(dialog,QPoint{0,0})),
            "Texture confirmation escaped the resized internal window");
        if(!evidence.isEmpty())dialog->grab().save(evidence+"/texture-dialog-"+theme+".png");
        auto* categories=dialog->findChild<QComboBox*>("appearanceCategory");
        check(categories,"Texture categories missing in the application");
        categories->setCurrentIndex(categories->findData("Textury"));flush();
        auto* tiles=dialog->findChild<QListWidget*>("appearancePalette");
        check(tiles&&tiles->count()>=6,"Industrial texture presets missing in the application");
        const auto initial_style=dialog->pending().bodies.at(body);
        const auto pick=[&](const char* name) {
            const auto items=tiles->findItems(QObject::tr(name),Qt::MatchExactly);
            check(!items.empty(),"Industrial texture swatch missing");
            tiles->scrollToItem(items.front());flush();
            const auto position=tiles->visualItemRect(items.front()).center();
            QMouseEvent press(QEvent::MouseButtonPress,position,tiles->viewport()->mapToGlobal(position),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            QMouseEvent release(QEvent::MouseButtonRelease,position,tiles->viewport()->mapToGlobal(position),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(tiles->viewport(),&press);QApplication::sendEvent(tiles->viewport(),&release);flush();
        };
        pick("Teardrop tread");
        const auto& tread=dialog->pending().bodies.at(body);
        check(tread.color==initial_style.color&&tread.roughness==initial_style.roughness&&tread.metallic==initial_style.metallic&&
            tread.texture&&tread.texture->size_mm==std::array<double,2>{60,60},"Tread selection changed the active Part's base finish");
        if(!evidence.isEmpty()) {
            dialog->grab().save(evidence+"/tread-dialog-"+theme+".png");
            view->grabFramebuffer().save(evidence+"/tread-nested-"+theme+".png");
        }
        pick("Carbon weave");
        check(dialog->pending().bodies.at(body).texture&&dialog->pending().bodies.at(body).texture->size_mm==std::array<double,2>{40,40},
            "Carbon selection missing its physical repeat");
        dialog->reject();flush();check(query()==after_redo,"Theme/resize changed the texture definition");
    }
    check(kernel::body_calculation_count.load()==calculations,"Texture interactions calculated geometry");
    check(view->base_mesh_revision()==before_geometry&&view->property("gpuMeshUploadCount").toULongLong()==before_uploads,
        "Texture interactions rebuilt or uploaded the material mesh");
    std::cout<<"Texture scene: repeated/nested inverse frames, one image upload, active Part Cancel/OK/unchanged OK/Undo/Redo passed; mesh publications="
        <<view->base_mesh_revision()-before_geometry<<" GPU mesh uploads="<<view->property("gpuMeshUploadCount").toULongLong()-before_uploads<<'\n';
    if(qEnvironmentVariableIsEmpty("ZIMA_VERIFY_TEXTURE_CONTEXT_FILE")) {
        // A metadata transaction can change geometry presentation without
        // changing its calculated allocation. Visibility must invalidate the
        // appearance-only history proof, including all repeated occurrences.
        const auto triangles=view->mesh().triangles.size();
        const auto hidden=window.execute_console_command(QString::fromStdString(commands::Json{
            {"command","body.set"},{"arguments",{{"body",body},{"visible",false}}}}.dump()));
        check(hidden.ok,"Cannot hide the textured Body");flush();
        check(view->mesh().triangles.size()<triangles,"Body visibility retained stale textured material");
        window.findChild<QAction*>("undoAction")->trigger();flush();
        check(view->mesh().triangles.size()==triangles,"Visibility Undo failed to restore repeated textured Bodies");
        window.findChild<QAction*>("undoAction")->trigger();flush();
        check(query().at("style")==original.at("style"),"Appearance Undo after a different transaction failed");
        window.findChild<QAction*>("redoAction")->trigger();flush();
        check(query().at("style")==changed.at("style"),"Appearance Redo after a different transaction failed");
    }
    check(window.execute_console_command("save").ok,"Cannot save the edited texture source");flush();
    const auto saved=document::PartDocument::load(part_file);
    check(saved.appearance.bodies.at(body).texture&&saved.appearance.bodies.at(body).texture->size_mm[0]==19,
        "Native reopen lost the edited texture mapping");
    check(kernel::body_calculation_count.load()==calculations,"Texture history/save calculated geometry");
    return 0;
}
